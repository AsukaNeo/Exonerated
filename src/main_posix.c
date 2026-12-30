/*
 * main_posix.c - Exonerated's start on Linux (main.c is the Windows one).
 *
 * The same boot, without the first-run import and the crash report: the
 * game's files come from RECOMP_GAME_DIR or a "game" folder. The window and its
 * event loop own the main thread (xbox_HostWindowMain), the game a thread of
 * its own.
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

int main(int argc, char **argv)
{
    struct sigaction sa;
    char path[4200], found[41];
    const char *dir = argc > 1 ? argv[1] : getenv("RECOMP_GAME_DIR");

    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    snprintf(s_game_dir, sizeof s_game_dir, "%s", dir && *dir ? dir : "game");
    snprintf(path, sizeof path, "%s/default.xbe", s_game_dir);
    if (!read_file(path)) {
        fprintf(stderr, "Exonerated needs your own copy of Deathrow (original Xbox, North American"
                        " release).\nPut its files in a folder named 'game', or set RECOMP_GAME_DIR."
                        "\n%s: %s\n", path, strerror(errno));
        return 1;
    }
    if (!dr_game_check(s_xbe, s_xbe_size, found)) {
        fprintf(stderr, "This is not the supported Deathrow release (found %s, expected %s)\n",
                found, DR_XBE_SHA1);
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
