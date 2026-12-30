/*
 * First-run game import (game_import.h).
 *
 * A downloaded Exonerated holds no game files. The first time it starts, or
 * when a disc image or default.xbe is dropped onto it, it asks for the
 * player's own Deathrow and checks it *before* copying anything: a disc
 * image's default.xbe is read straight out of the image and hashed, so a
 * wrong release is refused in seconds rather than after a gigabyte copy.
 *
 * A disc image is unpacked into "game.partial" and renamed to "game" only
 * when it is whole, so an interrupted copy is never mistaken for a game.
 *
 * The questions are message boxes and the file dialog on Windows, and the
 * toolkit's own screens elsewhere (fb_setup.h; stderr without a display).
 */
#ifdef _WIN32
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <dirent.h>
#include <errno.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_check.h"
#include "game_import.h"
#include "xiso.h"

#ifdef _WIN32
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#define SEP "\\"
#else
#include "fb_setup.h"
extern unsigned int GetPrivateProfileStringA(const char *section, const char *key, const char *def,
                                             char *out, unsigned int n, const char *path);
extern int WritePrivateProfileStringA(const char *section, const char *key, const char *value,
                                      const char *path);
#define SEP "/"
#define MAX_PATH 4096
#define _stricmp strcasecmp
#endif

#define TITLE "Exonerated"

static const char RELEASE[] =
    "Deathrow for the original Xbox, North American release (version 3)";

/* An error, in a box for the player and in the log for a report. */
#ifdef _WIN32
static void error_box(const char *msg)
{
    fprintf(stderr, "[IMPORT] %s\n", msg);
    MessageBoxA(NULL, msg, TITLE, MB_ICONERROR);
}
#else
/* Shown with the question that follows it (choose_again), or by itself. */
static char s_error[1024];

static void error_box(const char *msg)
{
    fprintf(stderr, "[IMPORT] %s\n", msg);
    snprintf(s_error, sizeof s_error, "%s", msg);
}
#endif

static void ini_path(const char *exe_dir, char *out, size_t n)
{
#ifndef _WIN32
    const char *set = getenv("RECOMP_INI");         /* the start settled it (main_posix.c) */
    if (set && *set) {
        snprintf(out, n, "%s", set);
        return;
    }
#endif
    snprintf(out, n, "%s" SEP "exonerated.ini", exe_dir);
}

void dr_game_import_remembered(const char *exe_dir, char *dir, size_t n)
{
    char ini[MAX_PATH];
    ini_path(exe_dir, ini, sizeof ini);
    GetPrivateProfileStringA("game", "dir", "", dir, (unsigned)n, ini);
}

static int ends_with(const char *s, const char *tail)
{
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && !_stricmp(s + a - b, tail);
}

#ifndef _WIN32
int dr_find_in(const char *dir, const char *name, char *out, size_t n)
{
    DIR *d;
    struct dirent *e;
    int found;
    snprintf(out, n, "%s/%s", dir, name);
    if (access(out, F_OK) == 0)
        return 1;
    if (!(d = opendir(dir)))
        return 0;
    for (found = 0; !found && (e = readdir(d)) != NULL; )
        if (!strcasecmp(e->d_name, name))
            found = snprintf(out, n, "%s/%s", dir, e->d_name) < (int)n;
    closedir(d);
    return found;
}

static void *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    struct stat st;
    void *buf = NULL;

    *size = 0;
    if (!f)
        return NULL;
    if (fstat(fileno(f), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size < (64LL << 20)
        && (buf = malloc((size_t)st.st_size)) != NULL
        && fread(buf, 1, (size_t)st.st_size, f) == (size_t)st.st_size)
        *size = (size_t)st.st_size;
    else {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    return buf;
}
#else
static void *read_file(const char *path, size_t *size)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER sz;
    void *buf = NULL;
    DWORD got = 0;

    *size = 0;
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    if (GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && sz.QuadPart < (64LL << 20)
        && (buf = malloc((size_t)sz.QuadPart)) != NULL
        && ReadFile(f, buf, (DWORD)sz.QuadPart, &got, NULL) && got == (DWORD)sz.QuadPart)
        *size = (size_t)sz.QuadPart;
    else {
        free(buf);
        buf = NULL;
    }
    CloseHandle(f);
    return buf;
}
#endif

/* The verdict on a default.xbe, as the player should read it. */
static int check_xbe(const void *xbe, size_t size, const char *what)
{
    char found[41], msg[1024];
    if (xbe && dr_game_check(xbe, size, found))
        return 1;
    snprintf(msg, sizeof msg,
             "%s is not the supported version of Deathrow.\n\n"
             "Exonerated works only with %s, because it is built from that "
             "exact program. Other releases and modified copies are refused.\n\n"
             "Found:    %s\nExpected: %s",
             what, RELEASE, xbe && found[0] ? found : "(no readable default.xbe)",
             DR_XBE_SHA1);
    error_box(msg);
    return 0;
}

/* ---- progress window ---------------------------------------------------- */

#ifndef _WIN32
typedef struct {
    int  cancel, last_pct;
    char line[160];
} Progress;

static void progress_open(Progress *p, uint64_t total)
{
    memset(p, 0, sizeof *p);
    p->last_pct = -1;
    snprintf(p->line, sizeof p->line, "Copying the game from your disc image (%.1f GB)...",
             (double)total / (1024.0 * 1024.0 * 1024.0));
    fprintf(stderr, "[IMPORT] %s\n", p->line);
}

static int progress_step(void *ctx, uint64_t done, uint64_t total)
{
    Progress *p = (Progress *)ctx;
    int tenth = total ? (int)(done * 10 / total) * 10 : 100;
    if (tenth != p->last_pct) {
        p->last_pct = tenth;
        fprintf(stderr, "[IMPORT] %d%%\n", tenth);
    }
    p->cancel = xbox_SetupProgress("Setting up your game", p->line,
                                   "Stop copying the game? You can start again later.", done, total);
    return p->cancel;
}

static void progress_close(Progress *p) { (void)p; }
#else
typedef struct {
    HWND  wnd, bar, text;
    int   cancel;
    int   last_pct;
} Progress;

static LRESULT CALLBACK progress_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_CLOSE) {
        Progress *p = (Progress *)GetWindowLongPtrA(h, GWLP_USERDATA);
        if (p && MessageBoxA(h, "Stop copying the game? You can start again later.",
                             TITLE, MB_YESNO | MB_ICONQUESTION) == IDYES)
            p->cancel = 1;
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static void progress_open(Progress *p, uint64_t total)
{
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_PROGRESS_CLASS };
    WNDCLASSA wc;
    RECT r = { 0, 0, 460, 110 };
    char line[160];

    memset(p, 0, sizeof *p);
    p->last_pct = -1;
    InitCommonControlsEx(&icc);
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = progress_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "ExoneratedImport";
    RegisterClassA(&wc);
    AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU, FALSE);
    p->wnd = CreateWindowA(wc.lpszClassName, TITLE " - setting up your game",
                           WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                           CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                           NULL, NULL, wc.hInstance, NULL);
    if (!p->wnd)
        return;
    SetWindowLongPtrA(p->wnd, GWLP_USERDATA, (LONG_PTR)p);
    snprintf(line, sizeof line, "Copying the game from your disc image (%.1f GB)...",
             (double)total / (1024.0 * 1024.0 * 1024.0));
    p->text = CreateWindowA("STATIC", line, WS_CHILD | WS_VISIBLE,
                            20, 18, 420, 20, p->wnd, NULL, wc.hInstance, NULL);
    p->bar = CreateWindowA(PROGRESS_CLASSA, NULL, WS_CHILD | WS_VISIBLE,
                           20, 50, 420, 22, p->wnd, NULL, wc.hInstance, NULL);
    SendMessageA(p->text, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    SendMessageA(p->bar, PBM_SETRANGE32, 0, 100);
}

static void pump(void)
{
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

static int progress_step(void *ctx, uint64_t done, uint64_t total)
{
    Progress *p = (Progress *)ctx;
    int pct = total ? (int)(done * 100 / total) : 100;
    if (p->bar && pct != p->last_pct) {
        p->last_pct = pct;
        SendMessageA(p->bar, PBM_SETPOS, (WPARAM)pct, 0);
    }
    pump();
    return p->cancel;
}

static void progress_close(Progress *p)
{
    if (p->wnd)
        DestroyWindow(p->wnd);
    pump();
}
#endif

/* ---- the two kinds of input --------------------------------------------- */

#ifdef _WIN32
static int free_space(const char *dir, uint64_t *bytes)
{
    ULARGE_INTEGER n;
    if (!GetDiskFreeSpaceExA(dir, &n, NULL, NULL))
        return 0;
    *bytes = n.QuadPart;
    return 1;
}
static unsigned long last_error(void) { return GetLastError(); }
static int rename_dir(const char *from, const char *to)
{
    RemoveDirectoryA(to);             /* an empty "game" made by hand; never a full one */
    return MoveFileA(from, to);
}
static int full_path(const char *path, char *out, size_t n)
{
    return GetFullPathNameA(path, (DWORD)n, out, NULL) != 0;
}
static int has_data_folder(const char *dir)
{
    char data[MAX_PATH];
    snprintf(data, sizeof data, "%s\\data", dir);
    return GetFileAttributesA(data) != INVALID_FILE_ATTRIBUTES;
}
#else
static int free_space(const char *dir, uint64_t *bytes)
{
    struct statvfs v;
    if (statvfs(dir, &v) != 0)
        return 0;
    *bytes = (uint64_t)v.f_bavail * v.f_frsize;
    return 1;
}
static unsigned long last_error(void) { return (unsigned long)errno; }
static int rename_dir(const char *from, const char *to)
{
    return rename(from, to) == 0;     /* takes the place of an empty folder, never a full one */
}
static int full_path(const char *path, char *out, size_t n)
{
    /* Its folder's real path: a default.xbe that is a link counts as where the link is. */
    char dir[MAX_PATH], *slash, *real;
    int ok;
    snprintf(dir, sizeof dir, "%s", path);
    slash = strrchr(dir, '/');
    if (slash)
        *slash = 0;
    real = realpath(!slash ? "." : *dir ? dir : "/", NULL);
    ok = real && snprintf(out, n, "%s/%s", real, slash ? slash + 1 : path) < (int)n;
    free(real);
    return ok;
}
static int has_data_folder(const char *dir)
{
    char data[MAX_PATH];
    return dr_find_in(dir, "data", data, sizeof data);
}
#endif

static int import_iso(const char *exe_dir, const char *iso, char *game_dir, size_t n)
{
    char err[512], msg[1024], dest[MAX_PATH], partial[MAX_PATH], what[MAX_PATH + 16];
    const char *base = strrchr(iso, SEP[0]);
    uint64_t free_bytes;
    Progress p;
    DrXiso *x;
    void *xbe;
    size_t xbe_size;
    uint64_t total;
    int rc;

    snprintf(what, sizeof what, "\"%s\"", base ? base + 1 : iso);
    fprintf(stderr, "[IMPORT] disc image %s\n", iso);
    x = dr_xiso_open(iso, err, sizeof err);
    if (!x) {
        snprintf(msg, sizeof msg, "Could not read %s as an Xbox disc image.\n\n%s", what, err);
        error_box(msg);
        return 0;
    }
    xbe = dr_xiso_read_root_file(x, "default.xbe", &xbe_size);
    if (!check_xbe(xbe, xbe_size, what)) {
        free(xbe);
        dr_xiso_close(x);
        return 0;
    }
    free(xbe);

    total = dr_xiso_total_bytes(x);
    if (free_space(exe_dir, &free_bytes)
        && free_bytes < total + (64ull << 20)) {
        snprintf(msg, sizeof msg,
                 "Not enough free disk space next to Exonerated to unpack the game.\n\n"
                 "Needed: %.1f GB\nFree:   %.1f GB",
                 (double)total / 1073741824.0, (double)free_bytes / 1073741824.0);
        error_box(msg);
        dr_xiso_close(x);
        return 0;
    }

    snprintf(dest, sizeof dest, "%s" SEP "game", exe_dir);
    snprintf(partial, sizeof partial, "%s" SEP "game.partial", exe_dir);
    progress_open(&p, total);
    rc = dr_xiso_extract_all(x, partial, progress_step, &p, err, sizeof err);
    progress_close(&p);
    dr_xiso_close(x);
    if (rc != 0) {
        if (!p.cancel) {
            snprintf(msg, sizeof msg, "Copying the game stopped.\n\n%s", err);
            error_box(msg);
        }
        return 0;
    }
    if (!rename_dir(partial, dest)) {
        snprintf(msg, sizeof msg,
                 "The game was unpacked to\n%s\nbut could not be renamed to \"game\" "
                 "(error %lu). Is there already a \"game\" folder? Rename it, then "
                 "start Exonerated again.", partial, last_error());
        error_box(msg);
        return 0;
    }
    snprintf(game_dir, n, "%s", dest);
    return 1;
}

static int import_xbe(const char *exe_dir, const char *xbe_path, char *game_dir, size_t n)
{
    char dir[MAX_PATH], ini[MAX_PATH], *slash;
    size_t size;
    void *xbe = read_file(xbe_path, &size);
    int ok = check_xbe(xbe, size, "This default.xbe");

    free(xbe);
    if (!ok)
        return 0;
    if (!full_path(xbe_path, dir, sizeof dir))
        snprintf(dir, sizeof dir, "%s", xbe_path);
    if ((slash = strrchr(dir, SEP[0])) != NULL)
        *slash = 0;
    if (!has_data_folder(dir)) {
        error_box("The game's \"data\" folder is missing next to default.xbe.\n\n"
                  "Use the complete files from your disc (default.xbe together with "
                  "its data folder), or choose the disc image (.iso) instead.");
        return 0;
    }
    /* Used where it is, and remembered, rather than copied. */
    ini_path(exe_dir, ini, sizeof ini);
    WritePrivateProfileStringA("game", "dir", dir, ini);
    snprintf(game_dir, n, "%s", dir);
    return 1;
}

static const char WELCOME[] =
    "To play, it needs your own copy of Deathrow for the original Xbox "
    "(North American release). Next, choose its disc image (.iso), or "
    "the default.xbe from its files.\n\n"
    "This is only needed once.";

#ifdef _WIN32
static int ask_for_game(char *path, size_t n)
{
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof ofn);
    path[0] = 0;
    ofn.lStructSize = sizeof ofn;
    ofn.lpstrFilter = "Deathrow disc image or default.xbe\0*.iso;*.xiso;default.xbe\0"
                      "All files\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = (DWORD)n;
    ofn.lpstrTitle = "Choose your Deathrow disc image (.iso) or default.xbe";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    return GetOpenFileNameA(&ofn) != 0;
}

static int welcome(void)
{
    char msg[512];
    snprintf(msg, sizeof msg, "Welcome to Exonerated.\n\n%s", WELCOME);
    return MessageBoxA(NULL, msg, TITLE, MB_OKCANCEL | MB_ICONINFORMATION) == IDOK;
}

static int choose_again(void)
{
    return MessageBoxA(NULL, "Choose another file?", TITLE, MB_YESNO | MB_ICONQUESTION) == IDYES;
}
#else
static int ask_for_game(char *path, size_t n)
{
    static const char *const match[] = { ".iso", ".xiso", "default.xbe", NULL };
    return xbox_SetupPickFile("Choose your Deathrow",
                              "Its disc image (.iso), or the default.xbe from its files.\n\n"
                              "You can also drop the file on this window.",
                              match, path, n);
}

static int welcome(void)
{
    if (!xbox_SetupOpen()) {
        fprintf(stderr, "Exonerated needs your own copy of Deathrow for the original Xbox (North American release).\n"
                        "Start it once with the disc image (.iso) or the game's folder after its name.\n");
        return 0;
    }
    return xbox_SetupMessage("Welcome to Exonerated", WELCOME, "Choose the game", "Exit");
}

static int choose_again(void)
{
    int yes = xbox_SetupMessage(s_error[0] ? "That didn't work" : "Copying stopped",
                                s_error[0] ? s_error : "The game was not set up.",
                                "Choose another file", "Exit");
    s_error[0] = 0;
    return yes;
}
#endif

int dr_game_import(const char *exe_dir, const char *from, char *game_dir, size_t n)
{
    char path[MAX_PATH];

    if (from && *from) {
        int ok;
        snprintf(path, sizeof path, "%s", from);
#ifndef _WIN32
        s_error[0] = 0;
        xbox_SetupOpen();
#endif
        ok = ends_with(path, ".xbe") ? import_xbe(exe_dir, path, game_dir, n)
                                     : import_iso(exe_dir, path, game_dir, n);
#ifndef _WIN32
        if (!ok && s_error[0])
            xbox_SetupMessage("That didn't work", s_error, "OK", NULL);
        s_error[0] = 0;
        xbox_SetupClose();
#endif
        return ok;
    }
    if (!welcome())
        return 0;
    for (;;) {
        int ok;
        if (!ask_for_game(path, sizeof path))
            return 0;
        ok = ends_with(path, ".xbe") ? import_xbe(exe_dir, path, game_dir, n)
                                     : import_iso(exe_dir, path, game_dir, n);
        if (ok)
            return 1;
        if (!choose_again())
            return 0;
    }
}
