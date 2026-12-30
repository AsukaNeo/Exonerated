/*
 * home_posix.c - where Exonerated keeps its files on Linux (home_posix.h).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "game_import.h"
#include "home_posix.h"

extern unsigned int GetPrivateProfileStringA(const char *section, const char *key, const char *def,
                                             char *out, unsigned int n, const char *path);

/* The toolkit's paths hold 260 characters; the game's own names under a
 * folder need up to 96 of them. */
#define DIR_MAX_LEN 160

static void make_dirs(const char *dir)
{
    char tmp[4096], *p;
    snprintf(tmp, sizeof tmp, "%s", dir);
    for (p = tmp + 1; (p = strchr(p, '/')) != NULL; p++) {
        *p = 0;
        mkdir(tmp, 0755);
        *p = '/';
    }
    mkdir(tmp, 0755);
}

/* Made if missing, and a file can be put in it. */
static int usable(const char *dir)
{
    char probe[4096 + 16];
    int f;
    make_dirs(dir);
    snprintf(probe, sizeof probe, "%s/.write-test", dir);
    f = open(probe, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (f < 0)
        return 0;
    close(f);
    unlink(probe);
    return 1;
}

int dr_program_dir(char *out, size_t n)
{
    ssize_t k = readlink("/proc/self/exe", out, n - 1);
    char *p;
    if (k <= 0)
        return 0;
    out[k] = 0;
    if ((p = strrchr(out, '/')) != NULL)
        *p = 0;
    return *out != 0;
}

void dr_home_dir(char *out, size_t n)
{
    const char *set = getenv("RECOMP_HOME_DIR"), *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    char *p;

    if (set && *set) {
        make_dirs(set);
        p = realpath(set, NULL);
        snprintf(out, n, "%s", p ? p : set);
        free(p);
        return;
    }
    if (dr_program_dir(out, n) && access(out, W_OK) == 0)
        return;
    if (xdg && *xdg == '/')
        snprintf(out, n, "%s/exonerated", xdg);
    else
        snprintf(out, n, "%s/.local/share/exonerated", home && *home ? home : ".");
    make_dirs(out);
}

/* 1 if dir holds anything. */
static int has_files(const char *dir)
{
    struct dirent *e;
    int any = 0;
    DIR *d = opendir(dir);
    while (d && !any && (e = readdir(d)) != NULL)
        any = strcmp(e->d_name, ".") && strcmp(e->d_name, "..");
    if (d)
        closedir(d);
    return any;
}

static int copy_file(const char *from, const char *to)
{
    char buf[65536];
    ssize_t r = -1;
    int in = open(from, O_RDONLY | O_CLOEXEC), out;
    if (in < 0)
        return 0;
    out = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    while (out >= 0 && (r = read(in, buf, sizeof buf)) > 0)
        if (write(out, buf, (size_t)r) != r) {
            r = -1;
            break;
        }
    close(in);
    return out >= 0 && close(out) == 0 && r == 0;
}

/* A folder's files and subfolders. Small trees only: the game's saves. */
static int copy_tree(const char *from, const char *to, int depth)
{
    char src[4096 + 256], dst[4096 + 256];
    struct dirent *e;
    struct stat st;
    int ok = 1;
    DIR *d = opendir(from);
    if (!d || depth > 8)
        ok = 0;
    if (ok && mkdir(to, 0755) != 0 && errno != EEXIST)
        ok = 0;
    while (ok && (e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (snprintf(src, sizeof src, "%s/%s", from, e->d_name) >= (int)sizeof src
            || snprintf(dst, sizeof dst, "%s/%s", to, e->d_name) >= (int)sizeof dst || stat(src, &st) != 0)
            ok = 0;
        else if (S_ISDIR(st.st_mode))
            ok = copy_tree(src, dst, depth + 1);
        else if (S_ISREG(st.st_mode))
            ok = copy_file(src, dst);
    }
    if (d)
        closedir(d);
    return ok;
}

/* Saves in the game's folder (a copy of another version's, or an Xbox's own
 * hard disk) are copied into an empty saves folder once. Under another name
 * until all of it is there, so a copy cut short is started again. */
static void copy_old_saves(const char *game_dir, const char *saves)
{
    static const char *const subs[] = { "UDATA", "TDATA" };
    char from[4096 + 16], to[4096], part[4096];
    size_t i;
    for (i = 0; i < sizeof subs / sizeof subs[0]; i++) {
        snprintf(to, sizeof to, "%s/%s", saves, subs[i]);
        snprintf(part, sizeof part, "%s/%s.partial", saves, subs[i]);
        if (has_files(to) || !dr_find_in(game_dir, subs[i], from, sizeof from) || !has_files(from))
            continue;
        rmdir(to);                               /* an empty one: rename needs it gone */
        if (copy_tree(from, part, 0) && rename(part, to) == 0)
            fprintf(stderr, "[BOOT] saves: copied %s to %s\n", from, to);
        else
            fprintf(stderr, "[BOOT] saves: could not copy %s: %s\n", from, strerror(errno));
    }
}

/* The folder [game] <key> names, from home if it is relative; the one of
 * that name in home if it names none or can't be written. */
static int chosen_dir(const char *home, const char *key, char *dir, size_t n)
{
    char want[2048];
    GetPrivateProfileStringA("game", key, "", want, sizeof want, getenv("RECOMP_INI"));
    if (*want) {
        if (*want == '/')
            snprintf(dir, n, "%s", want);
        else
            snprintf(dir, n, "%s/%s", home, want);
        if (strlen(dir) <= DIR_MAX_LEN && usable(dir))
            return 1;
        fprintf(stderr, "[BOOT] %s: %s can't be used; using %s/%s\n", key, dir, home, key);
    }
    snprintf(dir, n, "%s/%s", home, key);
    return strlen(dir) <= DIR_MAX_LEN && usable(dir);
}

/* Each start keeps the last play's xbox_kernel.log as logs/xbox_kernel.1.log,
 * up to 20 plays back, as main.c does. */
static void keep_logs(void)
{
    char from[64], to[64];
    int i;
    if (access("xbox_kernel.log", F_OK) != 0)
        return;
    mkdir("logs", 0755);
    for (i = 19; i >= 1; i--) {
        snprintf(from, sizeof from, "logs/xbox_kernel.%d.log", i);
        snprintf(to, sizeof to, "logs/xbox_kernel.%d.log", i + 1);
        rename(from, to);                        /* replaces the oldest */
    }
    rename("xbox_kernel.log", "logs/xbox_kernel.1.log");
}

int dr_home_setup(const char *home, const char *game_dir, char *data, size_t n)
{
    const char *set = getenv("RECOMP_SAVE_DIR");
    char saves[4096], mkb[4096 + 16], *abs;

    if (set && *set && *set != '/') {            /* the working folder is about to change */
        make_dirs(set);
        if ((abs = realpath(set, NULL)) != NULL)
            setenv("RECOMP_SAVE_DIR", abs, 1);
        free(abs);
    }
    if (strlen(home) > DIR_MAX_LEN - 8 || !usable(home) || chdir(home) != 0 || !chosen_dir(home, "data", data, n))
        return 0;
    if (!(set && *set)) {
        if (!chosen_dir(home, "saves", saves, sizeof saves))
            return 0;
        copy_old_saves(game_dir, saves);
        setenv("RECOMP_SAVE_DIR", saves, 1);
    }
    setenv("RECOMP_CACHE_DIR", home, 0);         /* shadercache */
    snprintf(mkb, sizeof mkb, "%s/mkb.ini", home);
    if (access(mkb, R_OK) == 0)
        setenv("RECOMP_MKB_INI", mkb, 0);
    keep_logs();
    fprintf(stderr, "[BOOT] files: %s\n[BOOT] saves: %s\n[BOOT] data: %s\n", home, getenv("RECOMP_SAVE_DIR"), data);
    return 1;
}
