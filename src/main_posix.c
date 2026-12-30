/*
 * main_posix.c - Exonerated's start on Linux (main.c is the Windows one).
 *
 * The same boot, without the crash report. The game's files come from
 * RECOMP_GAME_DIR, a folder chosen before or a "game" folder; with none of
 * them the player is asked (game_import.c). The window and its event loop own
 * the main thread (xbox_HostWindowMain), the game a thread of its own.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE                       /* REG_RIP */
#endif
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <ucontext.h>
#include <unistd.h>

#include "recomp_types.h"
#include <xbox/xboxrecomp.h>
#include "game_check.h"
#include "game_import.h"
#include "fb_setup.h"

#define DR_ENTRY_POINT 0x0018E88A

extern void xbe_entry_point(void);
extern ptrdiff_t g_xbox_mem_offset;
extern void (*g_xbox_path_hook)(const char *xbox_path);
extern int  xbox_HostWindowMain(int (*guest_main)(void));
extern int  xbox_PosixMmioFault(void *ucv, uintptr_t fault);
extern void xbox_path_init(const char *game_dir, const char *save_dir);
extern void xbox_PathSetIntroMovies(const char *names);
extern void xbox_PathSetSkipIntros(int on);
extern void xbox_OhciInit(void);
extern int  xbox_SwapIrqAvailable(void);
extern void dr_gameplay_init(void);
extern void xbox_FramebufferOffer60(void);
extern void xbox_FramebufferSettingsLoad(void);
extern void xbox_LauncherVersion(const char *version);
extern void xbox_LauncherRun(const char *version);
extern int  xbox_FramebufferWindowGpu(void);

static char s_game_dir[4096];
static void *s_xbe;
static size_t s_xbe_size;
extern struct MCPXAPUState *g_apu_state;

static void default_env(void)
{
    /* main.c's dr_default_env. */
    static const char *const defaults[][2] = {
        { "RECOMP_GDLOCK", "1" },       { "RECOMP_VBLANK", "1" },
        { "RECOMP_AC97_READY", "1" },   { "RECOMP_HEAP_RECLAIM", "1" },
        { "RECOMP_USB", "1" },          { "RECOMP_USB_PADS", "1" },
        { "RECOMP_USB_NDP", "4" },      { "RECOMP_USB_PORT", "2" },
        { "RECOMP_KEYBOARD", "1" },     { "RECOMP_PB_EXEC", "1" },
        { "RECOMP_FB_WINDOW", "1" },    { "RECOMP_PRESENT_ON_CLEAR", "1" },
        /* Holds the whole 4 GB guest window; without it another mapping
         * can take the contiguous window and the start fails. */
        { "RECOMP_EXT_VMA", "1" },
    };
    size_t i;
    for (i = 0; i < sizeof defaults / sizeof defaults[0]; i++)
        setenv(defaults[i][0], defaults[i][1], 0);
}

static void fault(int sig, siginfo_t *si, void *ucv)
{
    static volatile sig_atomic_t dying;
    ucontext_t *uc = (ucontext_t *)ucv;
    uintptr_t at = (uintptr_t)si->si_addr;

    if (xbox_PosixMmioFault(ucv, at))
        return;
    if (!dying) {
        dying = 1;
        fprintf(stderr, "[CRASH] signal %d at RIP=0x%llX, fault addr=0x%llX, Xbox VA 0x%08X\n", sig,
                (unsigned long long)uc->uc_mcontext.gregs[REG_RIP], (unsigned long long)at,
                (uint32_t)(at - (uintptr_t)g_xbox_mem_offset));
        fprintf(stderr, "  image: main at %p\n", (void *)default_env);
        fprintf(stderr, "  Xbox regs: eax=%08X ecx=%08X edx=%08X ebx=%08X esi=%08X edi=%08X esp=%08X\n",
                g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_esp);
    }
    signal(sig, SIG_DFL);                 /* back to the instruction, for the core or a debugger */
}

static int read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    s_xbe = n > 0 ? malloc((size_t)n) : NULL;
    s_xbe_size = s_xbe ? fread(s_xbe, 1, (size_t)n, f) : 0;
    fclose(f);
    return s_xbe_size == (size_t)n && n > 0;
}

/* The title card, then the renderer its settings chose, as in main.c. */
static void launcher(void)
{
    const char *e = getenv("RECOMP_LAUNCHER");
    xbox_LauncherVersion(DR_VERSION);
    if (!(e && *e == '0'))
        xbox_LauncherRun(DR_VERSION);
    /* DR_PB_BACKEND_SET, as in main.c: set here rather than by you, so a copy
     * started by "Restart now" reads the settings again. */
    if (!getenv("RECOMP_PB_BACKEND")) {
        setenv("RECOMP_PB_BACKEND", xbox_FramebufferWindowGpu() ? "vulkan" : "cpu", 1);
        setenv("DR_PB_BACKEND_SET", "1", 1);
    }
}

static int guest_main(void)
{
    launcher();
    printf("Initializing Xbox memory layout...\n");
    if (!xbox_MemoryLayoutInit(s_xbe, s_xbe_size)) {
        fprintf(stderr, "Failed to initialize the Xbox memory layout\n");
        return 1;
    }
    g_xbox_mem_offset = xbox_GetMemoryOffset();
    printf("Xbox memory mapped. Offset: 0x%llX\n", (unsigned long long)g_xbox_mem_offset);
    if (getenv("RECOMP_AC97_READY")) {
        g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
        fprintf(stderr, "[BOOT] emulated APU %s\n", g_apu_state ? "up" : "FAILED to initialise");
    }
    xbox_kernel_init();
    xbox_path_init(s_game_dir, getenv("RECOMP_SAVE_DIR"));
    xbox_kernel_bridge_init();
    xbox_OhciInit();
    g_esp = XBOX_STACK_TOP;
    if (!recomp_dispatch_init())
        fprintf(stderr, "[BOOT] flat dispatch unavailable\n");
    /* D3D's BlockOnFence, as in main.c. */
    xbox_Nv2aMirrorFence(0x0023FFCC, 0x30, 0x34);
    xbox_WatchdogStart();
    printf("Starting game at 0x%08X\n", DR_ENTRY_POINT);
    xbe_entry_point();
    printf("Game returned.\n");
    xbox_kernel_shutdown();
    return 0;
}

/* Where Exonerated keeps the unpacked game and its settings: the program's
 * own folder, as on Windows, or ~/.local/share/exonerated where that is read
 * only (an AppImage, /usr). */
static void home_dir(char *out, size_t n)
{
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    char *p;
    ssize_t k = readlink("/proc/self/exe", out, n - 1);
    if (k > 0) {
        out[k] = 0;
        if ((p = strrchr(out, '/')) != NULL)
            *p = 0;
        if (access(out, W_OK) == 0)
            return;
    }
    if (xdg && *xdg == '/')
        snprintf(out, n, "%s/exonerated", xdg);
    else
        snprintf(out, n, "%s/.local/share/exonerated", home && *home ? home : ".");
    for (p = out + 1; (p = strchr(p, '/')) != NULL; p++) {
        *p = 0;
        mkdir(out, 0755);
        *p = '/';
    }
    mkdir(out, 0755);
}

/* dir, if it holds the game: s_game_dir, and its default.xbe in xbe. */
static int try_game_dir(const char *dir, char *xbe, size_t n)
{
    char *real;
    if (!dir || !*dir || !dr_find_in(dir, "default.xbe", xbe, n))
        return 0;
    real = realpath(dir, NULL);
    snprintf(s_game_dir, sizeof s_game_dir, "%s", real ? real : dir);
    free(real);
    return 1;
}

/* As main.c: a disc image, default.xbe or folder given to the program is set
 * up first; then the places it may be in; then the player is asked. */
static int find_game(const char *home, const char *arg, char *xbe, size_t n)
{
    char dir[4096], file[4096 + 16];
    struct stat st;
    if (arg && *arg) {
        snprintf(file, sizeof file, "%s", arg);
        if (stat(arg, &st) != 0)
            fprintf(stderr, "[BOOT] %s: %s\n", arg, strerror(errno));
        else if ((!S_ISDIR(st.st_mode) || dr_find_in(arg, "default.xbe", file, sizeof file))
                 && dr_game_import(home, file, dir, sizeof dir) && try_game_dir(dir, xbe, n))
            return 1;
    }
    if (try_game_dir(getenv("RECOMP_GAME_DIR"), xbe, n))
        return 1;
    dr_game_import_remembered(home, dir, sizeof dir);
    if (try_game_dir(dir, xbe, n))
        return 1;
    snprintf(dir, sizeof dir, "%s/game", home);
    if (try_game_dir(dir, xbe, n) || try_game_dir("game", xbe, n))
        return 1;
    if (dr_game_import(home, NULL, dir, sizeof dir) && try_game_dir(dir, xbe, n)) {
        xbox_SetupClose();
        return 1;
    }
    xbox_SetupClose();
    return 0;
}

/* A last word before giving up, on screen and in the log. */
static void give_up(const char *msg)
{
    fprintf(stderr, "[BOOT] %s\n", msg);
    if (xbox_SetupOpen())
        xbox_SetupMessage("Exonerated can't start", msg, "Exit", NULL);
    xbox_SetupClose();
}

int main(int argc, char **argv)
{
    struct sigaction sa;
    char path[4200], home[4096], found[41], msg[4096 + 512];

    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    home_dir(home, sizeof home);
    if (!getenv("RECOMP_INI")) {            /* one in the working directory, or home's */
        char *cwd = access("exonerated.ini", F_OK) == 0 ? getcwd(NULL, 0) : NULL;
        snprintf(path, sizeof path, "%s/exonerated.ini", cwd ? cwd : home);
        free(cwd);
        setenv("RECOMP_INI", path, 1);
    }
    if (!find_game(home, argc > 1 ? argv[1] : NULL, path, sizeof path)) {
        fprintf(stderr, "[BOOT] no game was chosen\n");
        return 1;
    }
    fprintf(stderr, "[BOOT] game files: %s\n", s_game_dir);
    if (!read_file(path)) {
        snprintf(msg, sizeof msg, "The game's default.xbe could not be read.\n\n%s\n%s", path, strerror(errno));
        give_up(msg);
        return 1;
    }
    if (!dr_game_check(s_xbe, s_xbe_size, found)) {
        snprintf(msg, sizeof msg,
                 "This is not the supported Deathrow release.\n\n"
                 "Exonerated runs only on your own copy of Deathrow for the original Xbox, North American "
                 "release (version 3). No game files are included with it.\n\n"
                 "Found: %s\nExpected: %s\n\nGame folder: %s",
                 found[0] ? found : "(could not be read)", DR_XBE_SHA1, s_game_dir);
        give_up(msg);
        return 1;
    }
    if (!xbox_SwapIrqAvailable()) {         /* it would stop at the first screens */
        give_up("This system doesn't let Exonerated watch its own memory, which the game's timing needs.\n\n"
                "Linux allows it by default. A container, a sandbox, a debugger or a stricter security "
                "setting can turn it off: kernel.yama.ptrace_scope has to be 0 or 1, or "
                "kernel.perf_event_paranoid 2 or lower.");
        return 1;
    }
    default_env();
    setenv("RECOMP_GAME_DIR", s_game_dir, 1);     /* for a restart */
    if (getenv("DR_PB_BACKEND_SET")) {
        unsetenv("RECOMP_PB_BACKEND");
        unsetenv("DR_PB_BACKEND_SET");
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = fault;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    xbox_PathSetIntroMovies("ubi.wmv;southend.wmv;bdaintro.wmv;bdaintro2.wmv");
    xbox_FramebufferOffer60();
    dr_gameplay_init();
    xbox_FramebufferSettingsLoad();
    return xbox_HostWindowMain(guest_main);
}
