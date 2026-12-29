/**
 * Exonerated: the Windows program that hosts Deathrow's recompiled code.
 *
 * Start-up, in order:
 *
 * 1. Find the player's game (importing it on a release build's first run)
 *    and check it is the supported release
 * 2. Load default.xbe and map its sections at their original addresses
 * 3. Initialize the kernel replacement and its thunk table in Xbox memory
 * 4. Point the Xbox drives at the game, saves and caches
 * 5. Set up the stack and a crash handler for diagnostics
 * 6. Call the game's entry point, recompiled
 *
 * The game: Deathrow, North American release (version 3), title ID 0x55530004.
 */

#include <windows.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

/* xboxrecomp runtime headers */
#include <xbox/xboxrecomp.h>
#include "game_check.h"
#include "game_import.h"

/* On a laptop with two GPUs, the NVIDIA and AMD drivers read these from the
 * exe and run it on the fast one rather than the integrated chip (as MvC2
 * and Counter-Strike's ports do). */
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;

/*
 * If xboxrecomp.h is not an umbrella header in your setup, include
 * the individual headers directly:
 *
 * #include "kernel.h"
 * #include "xbox_memory_layout.h"
 * #include "d3d8_xbox.h"
 * #include "dsound_xbox.h"
 * #include "xinput_xbox.h"
 */

/* ── Global register state (defined in xbox_memory_layout.c) ── */

/* RECOMP_TLS is not optional here. The runtime defines these thread-local, and
 * a plain `extern` referencing a __declspec(thread) variable does not resolve
 * to the calling thread's copy -- it resolves to the image's TLS template. The
 * host side then writes g_esp somewhere the generated code never reads, so the
 * guest starts with every register at zero and faults immediately, having
 * apparently ignored the setup that visibly ran. */
extern RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp;
extern RECOMP_TLS uint32_t g_ebx, g_esi, g_edi;
extern RECOMP_TLS uint32_t g_seh_ebp;
/* x87 and SSE state. Global for the same reason the volatile GPRs are: one
 * guest routine can lift to several C functions, so a value written in one
 * body is read in the next. Defined in xbox_memory_layout.c like the rest of
 * the register file. */
extern RECOMP_TLS double g_fp_stack[8];
extern RECOMP_TLS int g_fp_top;
extern RECOMP_TLS uint16_t g_fp_control_word;
extern RECOMP_TLS uint32_t g_mxcsr;
extern RECOMP_TLS int g_fp_cmp;
extern RECOMP_TLS RecompXmm g_xmm0, g_xmm1, g_xmm2, g_xmm3;
extern RECOMP_TLS RecompXmm g_xmm4, g_xmm5, g_xmm6, g_xmm7;
extern ptrdiff_t g_xbox_mem_offset;

/* ── XBE Constants ─────────────────────────────────────────── */

/* The XBE's entry point, from: py -3 -m tools.xbe_parser game/default.xbe */
#define DR_ENTRY_POINT   0x0018E88A

/* Where the game's files (default.xbe and its data folder) are, found at
 * start-up rather than fixed at build time, so a build runs wherever it is
 * unpacked. The first of these that holds default.xbe wins:
 *   RECOMP_GAME_DIR          set by hand
 *   <exe folder>\game        a packaged build
 *   <exe folder>\..\..\game  build\Release\ in a checkout (build.bat)
 *   DR_FALLBACK_GAME_DIR     the toolkit's game_files, from CMake */
#ifndef DR_FALLBACK_GAME_DIR
#define DR_FALLBACK_GAME_DIR "..\\xboxrecomp\\game_files"
#endif
static char s_game_dir[MAX_PATH];
static char s_game_xbe[MAX_PATH];

static int dr_try_game_dir(const char *dir)
{
    char xbe[MAX_PATH];
    if (!dir || !*dir)
        return 0;
    snprintf(xbe, sizeof xbe, "%s\\default.xbe", dir);
    if (GetFileAttributesA(xbe) == INVALID_FILE_ATTRIBUTES)
        return 0;
    if (!GetFullPathNameA(dir, MAX_PATH, s_game_dir, NULL))
        snprintf(s_game_dir, sizeof s_game_dir, "%s", dir);
    snprintf(s_game_xbe, sizeof s_game_xbe, "%s\\default.xbe", s_game_dir);
    return 1;
}

static int dr_find_game_dir(void)
{
    char exe[MAX_PATH], cand[MAX_PATH], *slash;
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    if ((slash = strrchr(exe, '\\')) != NULL)
        *slash = 0;
    if (dr_try_game_dir(getenv("RECOMP_GAME_DIR")))
        return 1;
    dr_game_import_remembered(exe, cand, sizeof cand);  /* a folder picked before */
    if (dr_try_game_dir(cand))
        return 1;
    snprintf(cand, sizeof cand, "%s\\game", exe);
    if (dr_try_game_dir(cand))
        return 1;
    snprintf(cand, sizeof cand, "%s\\..\\..\\game", exe);
    if (dr_try_game_dir(cand))
        return 1;
#ifdef DR_RELEASE
    return 0;                    /* only where a player keeps it */
#else
    return dr_try_game_dir(DR_FALLBACK_GAME_DIR);
#endif
}

/* The switches a playable run needs, which play.sh used to supply. Set
 * here so the exe works when started any other way; a variable already in
 * the environment wins, so play.sh, run.sh and RECOMP_X=0 still decide. */
static void dr_default_env(void)
{
    static const char *const defaults[][2] = {
        { "RECOMP_GDLOCK",          "1" },   /* ISR/DPC vs raised IRQL */
        { "RECOMP_VBLANK",          "1" },   /* the intro waits on vblank */
        { "RECOMP_VBLANK_SYNC",     "1" },   /* ...locked to the display's at 60/120/240 Hz */
        { "RECOMP_AC97_READY",      "1" },   /* APU: audio, voice stops */
        { "RECOMP_HEAP_RECLAIM",    "1" },
        { "RECOMP_USB",             "1" },
        { "RECOMP_USB_PADS",        "1" },
        { "RECOMP_USB_NDP",         "4" },   /* pad on the player 1 port */
        { "RECOMP_USB_PORT",        "2" },
        { "RECOMP_KEYBOARD",        "1" },
        { "RECOMP_PB_EXEC",         "1" },   /* the NV2A executor draws */
        { "RECOMP_FB_WINDOW",       "1" },
        { "RECOMP_PRESENT_ON_CLEAR","1" },
    };
    size_t i;
    for (i = 0; i < sizeof defaults / sizeof defaults[0]; i++)
        if (!getenv(defaults[i][0]))
            _putenv_s(defaults[i][0], defaults[i][1]);

    /* The renderer: the GPU back end, Vulkan unless [display] renderer=gpu
     * picks Direct3D 11 (the back end falls back to Direct3D 11 itself if
     * Vulkan won't start), or the CPU with renderer=software.
     * Settled here, before anything asks, because the back end is chosen
     * once. The ini is the one the window reads (fb_present.c): RECOMP_INI,
     * then the working directory, then beside the exe. DR_PB_BACKEND_SET
     * marks a value set here rather than by you: a copy started by "Restart
     * now" inherits it and must read the ini again. */
    if (getenv("DR_PB_BACKEND_SET")) {
        _putenv_s("RECOMP_PB_BACKEND", "");
        _putenv_s("DR_PB_BACKEND_SET", "");
    }
    if (!getenv("RECOMP_PB_BACKEND")) {
        char ini[MAX_PATH], val[32], *slash;
        const char *v = getenv("RECOMP_INI");
        DWORD a;
        ini[0] = 0;
        if (v && *v)
            snprintf(ini, sizeof ini, "%s", v);
        else {
            if (GetCurrentDirectoryA(sizeof ini, ini))
                strncat(ini, "\\exonerated.ini", sizeof ini - strlen(ini) - 1);
            a = GetFileAttributesA(ini);
            if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY)) {
                GetModuleFileNameA(NULL, ini, MAX_PATH);
                if ((slash = strrchr(ini, '\\')) != NULL)
                    *slash = 0;
                strncat(ini, "\\exonerated.ini", sizeof ini - strlen(ini) - 1);
            }
        }
        GetPrivateProfileStringA("display", "renderer", "vulkan", val, sizeof val, ini);
        _putenv_s("RECOMP_PB_BACKEND", !_stricmp(val, "software") ? "cpu"
                                       : !_stricmp(val, "gpu") || !_stricmp(val, "d3d11")
                                       ? "d3d11" : "vulkan");
        _putenv_s("DR_PB_BACKEND_SET", "1");
    }
}

/* The launcher: a title card with Play, Settings and Exit to Windows before
 * the game starts (xboxrecomp fb_present.c). Every start opens it, in a
 * developer build too; scripted runs set RECOMP_LAUNCHER=0 to go straight in. The renderer picked there replaces the ini's, unless you
 * set RECOMP_PB_BACKEND yourself. */
#ifndef DR_VERSION
#define DR_VERSION "dev"
#endif

#ifdef DR_RELEASE
/* Copy a folder's files and subfolders into another, leaving files already
 * there alone. Small trees only: the game's saves. */
static void dr_copy_tree(const char *from, const char *to)
{
    char pattern[MAX_PATH], src[MAX_PATH], dst[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;

    CreateDirectoryA(to, NULL);
    snprintf(pattern, sizeof pattern, "%s\\*", from);
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
            continue;
        snprintf(src, sizeof src, "%s\\%s", from, fd.cFileName);
        snprintf(dst, sizeof dst, "%s\\%s", to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            dr_copy_tree(src, dst);
        else
            CopyFileA(src, dst, TRUE);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

static int dr_has_files(const char *dir)
{
    char pattern[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int any = 0;
    snprintf(pattern, sizeof pattern, "%s\\*", dir);
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    do
        any = strcmp(fd.cFileName, ".") && strcmp(fd.cFileName, "..");
    while (!any && FindNextFileA(h, &fd));
    FindClose(h);
    return any;
}

/* The folder [game] <key> in exonerated.ini names (relative to the exe, or
 * absolute), def when it names none -- made if missing. 1 when it can be
 * written to (a file can be dropped in it), else 0: the exe sits somewhere
 * read-only such as Program Files. */
static int dr_portable_dir(const char *key, const char *def, char *dir, size_t n)
{
    char exe_dir[MAX_PATH], ini[MAX_PATH], want[MAX_PATH], probe[MAX_PATH], *slash;
    HANDLE f;

    GetModuleFileNameA(NULL, exe_dir, MAX_PATH);
    if ((slash = strrchr(exe_dir, '\\')) != NULL)
        *slash = 0;
    snprintf(ini, sizeof ini, "%s\\exonerated.ini", exe_dir);
    GetPrivateProfileStringA("game", key, def, want, sizeof want, ini);
    if (want[0] == '\\' || (want[0] && want[1] == ':'))
        snprintf(dir, n, "%s", want);
    else
        snprintf(dir, n, "%s\\%s", exe_dir, want);

    CreateDirectoryA(dir, NULL);
    snprintf(probe, sizeof probe, "%s\\.write-test", dir);
    f = CreateFileA(probe, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                    FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    CloseHandle(f);
    return 1;
}

/* The Xbox's partition images (5 GB, sparse), its cache partition and the
 * T:/U: folders, in a "data" folder beside the exe, so nothing is left in
 * %LOCALAPPDATA% and the whole download moves as one folder. All of it is
 * safe to delete: the game rebuilds it. [game] data in exonerated.ini names
 * another folder. Where the exe's folder can't be written, old_dir as before
 * (returned). T:/U: content an earlier version left in old_dir is copied
 * over once; its cache is not -- the game rebuilds that. */
static const char *dr_portable_data(const char *old_dir)
{
    static char dir[MAX_PATH];
    char from[MAX_PATH], to[MAX_PATH];
    static const char *const subs[] = { "TitleData", "UserData" };
    size_t i;

    if (!dr_portable_dir("data", "data", dir, sizeof dir)) {
        fprintf(stderr, "[BOOT] data: %s is not writable; using %s\n",
                dir, old_dir ? old_dir : "the default folder");
        return old_dir;
    }
    for (i = 0; old_dir && i < sizeof subs / sizeof subs[0]; i++) {
        snprintf(from, sizeof from, "%s\\%s", old_dir, subs[i]);
        snprintf(to, sizeof to, "%s\\%s", dir, subs[i]);
        if (dr_has_files(from) && !dr_has_files(to)) {
            dr_copy_tree(from, to);
            fprintf(stderr, "[BOOT] data: copied %s to %s\n", from, to);
        }
    }
    if (old_dir && GetFileAttributesA(old_dir) != INVALID_FILE_ATTRIBUTES)
        fprintf(stderr, "[BOOT] data: %s is no longer used; it can be deleted "
                "once your saves are in the saves folder\n", old_dir);
    fprintf(stderr, "[BOOT] data: %s\n", dir);
    return dir;
}

/* Saves in the download's own folder, so the folder is portable: the game,
 * the settings and the saves move together. A "saves" folder beside the exe
 * holds the title's E:\UDATA and E:\TDATA (RECOMP_SAVE_DIR, which moves just
 * those). [game] saves in exonerated.ini names another folder (relative to
 * the exe), and a RECOMP_SAVE_DIR you set wins. Where the exe's folder can't
 * be written (Program Files), the saves stay in the data folder. Saves an
 * earlier version left in old_dir are copied over once. */
static void dr_portable_saves(const char *old_dir)
{
    char dir[MAX_PATH], from[MAX_PATH], to[MAX_PATH];
    static const char *const subs[] = { "UDATA", "TDATA" };
    size_t i;

    if (getenv("RECOMP_SAVE_DIR") && *getenv("RECOMP_SAVE_DIR"))
        return;
    if (!dr_portable_dir("saves", "saves", dir, sizeof dir)) {
        fprintf(stderr, "[BOOT] saves: %s is not writable; keeping them in %s\n",
                dir, old_dir ? old_dir : "the default folder");
        return;
    }

    for (i = 0; old_dir && i < sizeof subs / sizeof subs[0]; i++) {
        snprintf(from, sizeof from, "%s\\%s", old_dir, subs[i]);
        snprintf(to, sizeof to, "%s\\%s", dir, subs[i]);
        if (dr_has_files(from) && !dr_has_files(to)) {
            dr_copy_tree(from, to);
            fprintf(stderr, "[BOOT] saves: copied %s to %s\n", from, to);
        }
    }
    _putenv_s("RECOMP_SAVE_DIR", dir);
    fprintf(stderr, "[BOOT] saves: %s\n", dir);
}
#endif
extern void xbox_LauncherRun(const char *version);
extern void xbox_LauncherVersion(const char *version);
extern int xbox_FramebufferWindowGpu(void);

static void dr_launcher(void)
{
    const char *v = getenv("RECOMP_LAUNCHER");
    int on = !(v && !strcmp(v, "0"));
    xbox_LauncherVersion(DR_VERSION);    /* the About page, with or without the title card */
    if (!on)
        return;
    xbox_LauncherRun(DR_VERSION);
    if (getenv("DR_PB_BACKEND_SET")) {
        int gpu = xbox_FramebufferWindowGpu();      /* 0 software, 1 D3D11, 2 Vulkan */
        _putenv_s("RECOMP_PB_BACKEND", gpu == 2 ? "vulkan" : gpu ? "d3d11" : "cpu");
    }
}

/* ── Forward declarations ──────────────────────────────────── */

static BOOL load_xbe(const char *path, void **out_data, size_t *out_size);

/* Recompiled entry point (generated by recomp pipeline) */
extern void xbe_entry_point(void);

/* ── VEH crash handler ─────────────────────────────────────── */

/*
 * Vectored Exception Handler for crash diagnostics.
 *
 * When the recompiled game hits an access violation, this handler prints
 * the faulting address, all Xbox register values, and a native stack trace.
 * This is your primary debugging tool during bring-up.
 *
 * Customize this for your game:
 *   - Add game-specific address checks (GPU register probes, etc.)
 *   - Add dumps of game-specific globals (heap handles, state flags)
 *   - Add SEH simulation if your game uses __try/__except
 */
/* Name the guest function a fault happened in, and recover the call chain.
 *
 * Recompiled code faults as ordinary native code, so the exception record
 * carries a host RIP and nothing else -- there is no guest program counter to
 * report, and the host address changes every build. Two things recover the
 * guest view:
 *
 *   - every generated function is a real symbol in the image (sub_005A03C0
 *     and so on), so the linker's PDB already maps host address back to guest
 *     function. dbghelp turns an anonymous RIP into that name.
 *
 *   - every lifted call pushes its guest return address onto the guest stack
 *     before jumping, so the stack still holds the chain. Scanning up from esp
 *     for values inside the code sections recovers it.
 *
 * ponytail: the stack scan is a scan, not a frame walk -- these are FPO frames
 * with no reliable ebp chain, so there is nothing to walk. It over-reports,
 * since addresses from returned-from calls linger below esp, but naming the
 * guest function is the whole question at a fault.
 *
 * Requires linking dbghelp and keeping the .pdb beside the .exe.
 */
static void print_guest_context(void *rip)
{
    /* SYMBOL_INFO is variable-length: the name is written past the struct, so
     * it must be over-allocated with MaxNameLen set to the slack. */
    char buf[sizeof(SYMBOL_INFO) + 256];
    SYMBOL_INFO *sym = (SYMBOL_INFO *)buf;
    DWORD64 disp = 0;

    memset(buf, 0, sizeof(buf));
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    if (SymFromAddr(GetCurrentProcess(), (DWORD64)(uintptr_t)rip, &disp, sym))
        fprintf(stderr, "  in %s+0x%llX\n",
                sym->Name, (unsigned long long)disp);

    if (g_xbox_mem_offset && g_esp) {
        const uint32_t *sp =
            (const uint32_t *)((uintptr_t)g_xbox_mem_offset + g_esp);
        int shown = 0, i;
        fprintf(stderr, "  guest stack (return addresses, innermost first):\n");
        for (i = 0; i < 256 && shown < 24; i++) {
            uint32_t v = sp[i];
            if (v > g_xbox_code_lo && v < g_xbox_code_hi) {
                fprintf(stderr, "    [esp+%-4d] 0x%08X\n", i * 4, v);
                shown++;
            }
        }
        /* When the frame is gone, say so, and fall back on what is left.
         *
         * A fault inside a block copy leaves no return address in range: the
         * copy is a host memmove and its caller's frame is further up than
         * this reaches. Worse, a copy that ran past its buffer overwrites the
         * stack itself, so the list comes out empty exactly when it is most
         * needed -- and an empty list under a promising heading reads like
         * "nothing to see" rather than "the evidence is destroyed". */
        if (!shown)
            fprintf(stderr, "    (no return addresses in range)\n");

        /* Everything below only pays for itself when the scan came back
         * empty. A crash where the chain was recovered already says what
         * happened, and burying that under another twenty lines makes the
         * common report worse to read. */
        if (!shown) {
            uint32_t k;

            /* The indirect-call history, which the stack cannot overwrite.
             * recomp_manual.c prints this too, but only from
             * recomp_icall_fail_log -- a page fault inside a block copy
             * never reaches that path, and this is the same information by
             * the route the fault actually took.
             *
             * Declared here rather than included: main.c does not pull in
             * recomp_types.h, and recomp_manual.c spells it the same way. */
            extern volatile uint32_t g_icall_trace[16];
            extern volatile uint32_t g_icall_trace_idx;

            fprintf(stderr, "  recent ICALL targets:");
            for (k = 0; k < 16; k++)
                fprintf(stderr, " %08X",
                        g_icall_trace[(g_icall_trace_idx + k) & 15]);
            fprintf(stderr, "\n");

            /* The frame unfiltered. The pointers and lengths handed to
             * whatever faulted live here and look nothing like code, so the
             * filter above drops exactly what is wanted. On the crash this
             * was written for, one of these words was the end of the mapped
             * RAM mirror -- which is what identified the fault as a copy
             * running off its buffer rather than a stray pointer. */
            for (i = 0; i < 20; i++)
                fprintf(stderr, "    raw[esp+%-4d] 0x%08X\n", i * 4, sp[i]);
        }
    }
}

/* The emulated APU.
 *
 * Two entry points that had no callers anywhere in the tree. apu_mmio_hook.c
 * documents apu_hook_handle_mmio as "called from VEH in main.c" and no main.c
 * called it; apu_decode_and_handle's first line is `if (!g_apu_state) return
 * false` and nothing assigned g_apu_state. So with RECOMP_AC97_READY set the
 * APU's registers were unmapped to be trapped, and every trap was then
 * declined and surfaced as an access violation on the first register
 * DirectSound touched.
 *
 * Declared rather than included so this does not depend on src/apu being on
 * the include path. */
typedef struct MCPXAPUState MCPXAPUState;
extern MCPXAPUState *mcpx_apu_init_standalone(uint8_t *ram_ptr);
extern MCPXAPUState *g_apu_state;

static LONG CALLBACK veh_handler(PEXCEPTION_POINTERS ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        uintptr_t fault_addr = ep->ExceptionRecord->ExceptionInformation[1];

        /*
         * GPU register probe at 0xFD000000 range.
         * Some games probe NV2A registers directly. On real hardware this
         * returns GPU state. Deathrow doesn't, so it's left to the next handler.
         */
        if (fault_addr >= 0xFD000000 && fault_addr < 0xFE000000) {
            return EXCEPTION_CONTINUE_SEARCH;
        }

        /* Trapped hardware registers (APU, USB OHCI) -> their models,
         * through the toolkit's dispatcher (v0.14). "Handled" means the
         * access was decoded and the instruction stepped over, so
         * execution resumes instead of unwinding. */
        if (xbox_VehMmioFault(ep))
            return EXCEPTION_CONTINUE_EXECUTION;

        fprintf(stderr, "[CRASH] Access violation at RIP=0x%llX, fault addr=0x%llX (%s)\n",
            (unsigned long long)ep->ContextRecord->Rip,
            (unsigned long long)fault_addr,
            ep->ExceptionRecord->ExceptionInformation[0] ? "write" : "read");
        fprintf(stderr, "  Xbox regs: eax=0x%08X ecx=0x%08X edx=0x%08X esp=0x%08X\n",
            g_eax, g_ecx, g_edx, g_esp);
        fprintf(stderr, "  Xbox regs: ebx=0x%08X esi=0x%08X edi=0x%08X\n",
            g_ebx, g_esi, g_edi);
        fprintf(stderr, "  Xbox VA of fault: 0x%08X\n",
            (uint32_t)(fault_addr - (uintptr_t)g_xbox_mem_offset));
        {                                               /* [cr3] for sym.py */
            uintptr_t base = (uintptr_t)GetModuleHandleA(NULL);
            fprintf(stderr, "  image base 0x%llX, rip rva 0x%llX\n",
                    (unsigned long long)base,
                    (unsigned long long)(ep->ContextRecord->Rip - base));
            fflush(stderr);
        }
        print_guest_context((void *)ep->ContextRecord->Rip);
        { extern void xbox_OhciDumpRing(void); xbox_OhciDumpRing(); }   /* [ud3] */
        {                                               /* [ud5] */
            const uint8_t *m = (const uint8_t *)g_xbox_mem_offset;
            uint32_t a, i;
            for (a = 0x80002000u; a < 0x80004000u; a += 32) {
                fprintf(stderr, "  [XPPMEM] %08X:", a);
                for (i = 0; i < 8; i++)
                    fprintf(stderr, " %08X", *(const uint32_t *)(m + a + i * 4));
                fprintf(stderr, "\n");
            }
            fflush(stderr);
        }

        {                                               /* [cr2] */
            extern RECOMP_TLS uint32_t g_ebp;
            const uint8_t *m = (const uint8_t *)g_xbox_mem_offset;
            uint32_t sp = g_esp, i, ctx = 0x00402BB8u, hcca;
            fprintf(stderr, "  [GSTK] esp=%08X ebp=%08X", sp, g_ebp);
            for (i = 0; i < 64; i++) {
                uint32_t a = sp + i * 4;
                if (a < 0x10000u || a >= 0x04000000u) break;
                if (i % 8 == 0) fprintf(stderr, "\n  [GSTK] +%03X:", i * 4);
                fprintf(stderr, " %08X", *(const uint32_t *)(m + a));
            }
            fprintf(stderr, "\n  [XPP] delta[0x5678C0]=%08X ctx %08X:",
                    *(const uint32_t *)(m + 0x5678C0u), ctx);
            for (i = 0; i < 32; i++) {
                if (i % 8 == 0) fprintf(stderr, "\n  [XPP] +%03X:", i * 4);
                fprintf(stderr, " %08X", *(const uint32_t *)(m + ctx + i * 4));
            }
            hcca = *(const uint32_t *)(m + ctx + 8);
            if (hcca >= 0x10000u && (hcca < 0x04000000u || (hcca >= 0x80000000u && hcca < 0x84000000u)))
                fprintf(stderr, "\n  [XPP] HCCA %08X +80: %08X %08X %08X %08X",
                        hcca, *(const uint32_t *)(m + hcca + 0x80), *(const uint32_t *)(m + hcca + 0x84),
                        *(const uint32_t *)(m + hcca + 0x88), *(const uint32_t *)(m + hcca + 0x8C));
            fprintf(stderr, "\n");
            fflush(stderr);
        }

        /* Print native stack return addresses for debugging. The exe loads
         * wherever ASLR puts it, so test against the real image range and
         * print RVAs ("rip rva" so sym.py < log resolves them too). [cr3] */
        {
            uintptr_t *sp = (uintptr_t *)ep->ContextRecord->Rsp;
            uintptr_t base = (uintptr_t)GetModuleHandleA(NULL);
            IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base +
                                   ((IMAGE_DOS_HEADER *)base)->e_lfanew);
            uintptr_t end = base + nt->OptionalHeader.SizeOfImage;
            int shown = 0;
            fprintf(stderr, "  Native stack (first 8 return addrs):\n");
            for (int i = 0; i < 256 && shown < 8; i++) {
                if (sp[i] >= base && sp[i] < end) {
                    fprintf(stderr, "    [%d] rip rva 0x%llX\n", i,
                            (unsigned long long)(sp[i] - base));
                    shown++;
                }
            }
        }
        fflush(stderr);
    }

    return EXCEPTION_CONTINUE_SEARCH;
}

/* Deathrow plays its movies (Data\movies\*.wmv) on the video overlay, which
 * the game window now shows in place (xboxrecomp pvideo_overlay.c): the
 * intros full screen, the game-mode menu's clip in its strip. The opened
 * file is still logged. DR_FMV_WINDOW=1 brings back the old stand-in, the
 * same file decoded by Media Foundation in a window of its own. */
extern void (*g_xbox_path_hook)(const char *xbox_path);
extern int xbox_VideoPlayFile(const char *host_path);
extern int xbox_VideoIsPlaying(void);

static void deathrow_path_hook(const char *xp)
{
    if (getenv("DR_NO_FMV")) return;
    static char last[260];
    const char *m = NULL, *p;
    char host[MAX_PATH];
    size_t n;

    for (p = xp; *p; p++)
        if (_strnicmp(p, "\\movies\\", 8) == 0) { m = p + 1; break; }
    if (!m) return;
    n = strlen(m);
    if (n < 4 || _stricmp(m + n - 4, ".wmv") != 0) return;
    if (_stricmp(m, last) == 0 || xbox_VideoIsPlaying()) return;
    strncpy(last, m, sizeof(last) - 1);
    snprintf(host, sizeof(host), "%s\\data\\%s", s_game_dir, m);
    fprintf(stderr, "[FMV] playing %s\n", host);
    if (getenv("DR_FMV_WINDOW") && strcmp(getenv("DR_FMV_WINDOW"), "0"))
        xbox_VideoPlayFile(host);
}

/* ── WinMain ───────────────────────────────────────────────── */

/* Each start keeps the last play's xbox_kernel.log as logs\xbox_kernel.1.log,
 * up to 20 plays back, so a log for a bug report isn't lost to the next
 * start. Run before xbox_kernel_init, which opens the log afresh. And while
 * the game runs, Windows mustn't blank the screen or sleep: pad-only play
 * and long movies send no input it counts. (Both ideas from ClydeyEXE's
 * uc2-recomp, MIT; written here.) */
static void port_session_start(void)
{
    char from[64], to[64];
    int i;
    if (GetFileAttributesA("xbox_kernel.log") != INVALID_FILE_ATTRIBUTES) {
        CreateDirectoryA("logs", NULL);
        DeleteFileA("logs\\xbox_kernel.20.log");
        for (i = 19; i >= 1; i--) {
            snprintf(from, sizeof from, "logs\\xbox_kernel.%d.log", i);
            snprintf(to, sizeof to, "logs\\xbox_kernel.%d.log", i + 1);
            MoveFileA(from, to);
        }
        MoveFileA("xbox_kernel.log", "logs\\xbox_kernel.1.log");
    }
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow)
{
    void *xbe_data = NULL;
    size_t xbe_size = 0;

    (void)hInstance;
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    /* Unbuffered output for immediate visibility during debugging */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

#ifdef DR_RELEASE
    /* Work in the exe's own folder whatever a shortcut's "Start in" says, so
     * the files written relative to it (xbox_kernel.log, screenshots\,
     * exonerated.ini) stay in the download's folder. A path the exe was
     * opened with is made absolute first. */
    {
        static char opened[MAX_PATH];
        char exe_dir[MAX_PATH], *slash;
        if (__argc > 1 && GetFullPathNameA(__argv[1], MAX_PATH, opened, NULL))
            __argv[1] = opened;
        GetModuleFileNameA(NULL, exe_dir, MAX_PATH);
        if ((slash = strrchr(exe_dir, '\\')) != NULL) {
            *slash = 0;
            SetCurrentDirectoryA(exe_dir);
        }
    }
    /* The zip ships no exonerated.ini, so unzipping an update over an older
     * copy can't reset anyone's settings. The first start writes one from
     * the defaults linked into the exe (assets/exonerated-defaults.ini); an
     * existing file is never touched. */
    {
        HRSRC res = FindResourceA(NULL, "RECOMP_DEFAULTS", (LPCSTR)RT_RCDATA);
        HGLOBAL mem = res ? LoadResource(NULL, res) : NULL;
        const char *src = mem ? (const char *)LockResource(mem) : NULL;
        DWORD size = src ? SizeofResource(NULL, res) : 0, k, wrote;
        HANDLE f = size ? CreateFileA("exonerated.ini", GENERIC_WRITE, 0, NULL, CREATE_NEW,
                                      FILE_ATTRIBUTE_NORMAL, NULL) : INVALID_HANDLE_VALUE;
        if (f != INVALID_HANDLE_VALUE) {
            for (k = 0; k < size; k++) {
                if (src[k] == '\r')
                    continue;
                WriteFile(f, src[k] == '\n' ? "\r\n" : &src[k], src[k] == '\n' ? 2 : 1, &wrote, NULL);
            }
            CloseHandle(f);
        }
    }
#endif

    printf("=== Exonerated ===\n");
    printf("Loading XBE...\n");

    /* Install VEH handler (first handler in chain) */
    /* Load symbols up front rather than from inside the handler: at fault
     * time the process is already in a bad way, and SymInitialize
     * allocates. Failure is not fatal -- the handler prints no name. */
    SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
    SymInitialize(GetCurrentProcess(), NULL, TRUE);
    AddVectoredExceptionHandler(1, veh_handler);

    /* Step 1: Load XBE */
    dr_default_env();
    {
        /* A downloaded build has no game yet. A disc image, default.xbe or
         * the game's folder dropped onto the exe is set up first; with no
         * game found, the player is asked for one (game_import.c). */
        char exe_dir[MAX_PATH], dir[MAX_PATH], arg[MAX_PATH], *slash;
        DWORD attr = INVALID_FILE_ATTRIBUTES;
        int found = 0;
        arg[0] = 0;
        if (__argc > 1) {
            snprintf(arg, sizeof arg, "%s", __argv[1]);
            attr = GetFileAttributesA(arg);
            fprintf(stderr, "[BOOT] opened with %s%s\n", arg,
                    attr == INVALID_FILE_ATTRIBUTES ? " (not found)" : "");
        }
        /* A folder: its default.xbe, used in place like a chosen one. */
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            strncat(arg, "\\default.xbe", sizeof arg - strlen(arg) - 1);
            attr = GetFileAttributesA(arg);
        }
        GetModuleFileNameA(NULL, exe_dir, MAX_PATH);
        if ((slash = strrchr(exe_dir, '\\')) != NULL)
            *slash = 0;
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)
            && dr_game_import(exe_dir, arg, dir, sizeof dir))
            found = dr_try_game_dir(dir);
        if (!found && !dr_find_game_dir()
            && dr_game_import(exe_dir, NULL, dir, sizeof dir))
            dr_try_game_dir(dir);
    }
    if (!s_game_dir[0]) {
        MessageBoxA(NULL, "Could not find the game files.\n\n"
                    "Exonerated needs your own copy of Deathrow (original Xbox, "
                    "North American release). Put its files (default.xbe and its "
                    "data folder) in a folder named 'game' next to this program, "
                    "or set RECOMP_GAME_DIR.",
                    "Exonerated", MB_ICONERROR);
        return 1;
    }
    fprintf(stderr, "[BOOT] game files: %s\n", s_game_dir);
    if (!load_xbe(s_game_xbe, &xbe_data, &xbe_size)) {
        MessageBoxA(NULL, "Failed to load default.xbe from the game folder.",
                    "Exonerated", MB_ICONERROR);
        return 1;
    }
    printf("XBE loaded: %zu bytes\n", xbe_size);
    {
        char found[41], msg[768];
        if (!dr_game_check(xbe_data, xbe_size, found)) {
            snprintf(msg, sizeof msg,
                     "This is not the supported Deathrow release.\n\n"
                     "Exonerated runs only on your own copy of Deathrow for the "
                     "original Xbox, North American release (title 55530004, "
                     "version 3). No game files are included with it.\n\n"
                     "Found:    %s\nExpected: %s\n\nGame folder: %s",
                     found[0] ? found : "(could not be read)", DR_XBE_SHA1, s_game_dir);
            MessageBoxA(NULL, msg, "Exonerated", MB_ICONERROR);
            free(xbe_data);
            return 1;
        }
    }
    {
        /* The logos and the two-part intro, for "Skip intro movies"
         * ([game] skip_intros). The game goes straight on when one is
         * missing, as it would on a disc that lacked it; the attract loop
         * on the title screen and the Conquest movies still play. */
        extern void xbox_PathSetIntroMovies(const char *names);
        xbox_PathSetIntroMovies("ubi.wmv;southend.wmv;bdaintro.wmv;bdaintro2.wmv");
        {
            /* [game] skip_intros has to be known before the first logo. */
            extern void xbox_FramebufferSettingsLoad(void);
            extern void xbox_FramebufferOffer60(void);
            extern void dr_gameplay_init(void);
            xbox_FramebufferOffer60();      /* "60 fps matches": recomp_manual.c, n60 */
            dr_gameplay_init();             /* the Gameplay tab: recomp_manual.c, cq1 */
            xbox_FramebufferSettingsLoad();
        }
    }
    dr_launcher();

    /* Step 2: Initialize Xbox memory layout */
    printf("Initializing Xbox memory layout...\n");
    if (!xbox_MemoryLayoutInit(xbe_data, xbe_size)) {
        MessageBoxA(NULL, "Failed to initialize Xbox memory layout.\n"
                    "The required virtual address range may be unavailable.",
                    "Recomp", MB_ICONERROR);
        free(xbe_data);
        return 1;
    }

    g_xbox_mem_offset = xbox_GetMemoryOffset();
    printf("Xbox memory mapped. Offset: 0x%llX\n", (unsigned long long)g_xbox_mem_offset);

    /* Bring up the emulated APU.
     *
     * Gated on the same variable that unmaps its registers, because the two
     * halves are useless apart: a trap with no model declines every access,
     * and a model nothing traps into never sees a register. The APU walks
     * Xbox physical RAM to find voice buffers, so it gets the guest RAM
     * base. */
    if (getenv("RECOMP_AC97_READY")) {
        g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
        fprintf(stderr, "[BOOT] emulated APU %s\n",
                g_apu_state ? "up" : "FAILED to initialise");
    }

    /* Step 3: Initialize Xbox kernel */
    printf("Initializing Xbox kernel replacement...\n");
    port_session_start();
    xbox_kernel_init();

    /* Step 4: Set game directory for file I/O path translation */
    {
        extern void xbox_path_init(const char *game_dir, const char *save_dir);
        const char *save_dir = NULL;
#ifdef DR_RELEASE
        /* Everything beside the exe: the partition images and caches in
         * data\ (dr_portable_data), the saves in saves\ (dr_portable_saves).
         * %LOCALAPPDATA%\Exonerated, where earlier versions kept them, is
         * only read to carry saves over -- and used when the exe's folder
         * can't be written. */
        static char old_dir[MAX_PATH];
        const char *local = getenv("LOCALAPPDATA");
        if (local && *local)
            snprintf(old_dir, sizeof old_dir, "%s\\Exonerated", local);
        save_dir = dr_portable_data(old_dir[0] ? old_dir : NULL);
        dr_portable_saves(old_dir[0] ? old_dir : NULL);
#endif
        xbox_path_init(s_game_dir, save_dir);
    }

    /* Step 5: Initialize kernel bridge (thunk table in Xbox memory) */
    printf("Initializing kernel bridge...\n");
    xbox_kernel_bridge_init();
	{
        extern void xbox_OhciInit(void);
        xbox_OhciInit();   /* no-op unless RECOMP_USB is set */
    }

    /* Step 6: Initialize stack */
    g_esp = XBOX_STACK_TOP;

    printf("\n=== Initialization complete ===\n");
    printf("Entry point: 0x%08X\n", DR_ENTRY_POINT);
    printf("ESP: 0x%08X\n", g_esp);

    /* Build the flat dispatch table before the guest runs.
     *
     * Without this recomp_lookup falls back to a binary search over the
     * whole function table -- roughly log2(n) branches on *every*
     * indirect call, which for a 45,000-function C++ title is about 16
     * every time the game goes through a vtable. Half-Life 2 spent most
     * of its static initialisation inside recomp_lookup for exactly this
     * reason, and it read as a hang.
     *
     * Optional by design: if the allocation fails the search still works,
     * so a failure is worth one line and not a fatal error. */
    if (!recomp_dispatch_init())
        fprintf(stderr, "[BOOT] flat dispatch unavailable; "
                        "indirect calls will use the binary search\n");

    /* D3D's BlockOnFence spins on a dword the GPU is meant to write:
     * device = MEM32(0x0023FFCC); mirror MEM32(device+0x30) into *(device+0x34). */
    xbox_Nv2aMirrorFence(0x0023FFCC, 0x30, 0x34);
	g_xbox_path_hook = deathrow_path_hook;

    /* Arm the hang watchdog. Does nothing unless RECOMP_WATCHDOG_SECS is set,
     * and must be called from this thread -- the guest registers it samples are
     * thread-local, so it has to be handed the copies belonging to the thread
     * that runs guest code.
     *
     * Not optional boilerplate: without this call RECOMP_WATCHDOG_SECS is
     * silently inert, and the one diagnostic that tells a hang from slowness
     * does nothing while appearing to be set. */
    xbox_WatchdogStart();

    /* Step 7: Call the recompiled entry point */
    printf("\nStarting game...\n");
    fflush(stdout);

    xbe_entry_point();

    printf("\nGame returned. Cleaning up...\n");

    /* Cleanup */
    xbox_kernel_shutdown();
    xbox_MemoryLayoutShutdown();
    free(xbe_data);

    return 0;
}

/* ── XBE Loading ───────────────────────────────────────────── */

static BOOL load_xbe(const char *path, void **out_data, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "Cannot open XBE: %s\n", path);
        return FALSE;
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (size <= 0) {
        fclose(f);
        return FALSE;
    }

    void *data = malloc((size_t)size);
    if (!data) {
        fclose(f);
        return FALSE;
    }

    if (fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        fclose(f);
        return FALSE;
    }

    fclose(f);
    *out_data = data;
    *out_size = (size_t)size;
    return TRUE;
}

/* Console entry point (for debugging -- lets you see printf output) */
int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return WinMain(GetModuleHandle(NULL), NULL, GetCommandLineA(), SW_SHOW);
}
