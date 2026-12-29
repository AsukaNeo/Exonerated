/**
 * Manual function overrides and ICALL diagnostics
 *
 * This file provides:
 *   - recomp_lookup_manual()  : intercept specific Xbox VAs with hand-written code
 *   - recomp_icall_fail_log() : log when an indirect call target can't be resolved
 *   - ICALL trace ring buffer  : globals used by the RECOMP_ICALL macro
 *
 * The recomp pipeline generates an auto-dispatch table (recomp_lookup) that
 * resolves most function addresses. recomp_lookup_manual() is called FIRST,
 * giving you a chance to override any function with a custom implementation.
 *
 * Common reasons to add manual overrides:
 *   - Trace a function to understand call flow (wrap the generated version)
 *   - Fix a function the lifter translated incorrectly
 *   - Stub out a function that crashes (return early, set eax to a safe value)
 *   - Redirect a function to a native implementation (e.g., skip CRT init)
 *   - Intercept D3D/audio calls for custom rendering or sound
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#if defined(_WIN32)
__declspec(dllimport) unsigned long __stdcall GetCurrentThreadId(void);
__declspec(dllimport) unsigned long long __stdcall GetTickCount64(void);
__declspec(dllimport) int __stdcall SwitchToThread(void);
__declspec(dllimport) int __stdcall GetExitCodeThread(void *h, unsigned long *code);
__declspec(dllimport) unsigned long __stdcall GetTickCount(void);
#else
#include "platform/xbox_winnt.h"
#endif

/* ── ICALL trace ring buffer ───────────────────────────────── */

/*
 * These globals are written by the RECOMP_ICALL macro (defined in
 * recomp_types.h) every time an indirect call is dispatched. When a
 * crash occurs, the VEH handler or recomp_icall_fail_log() can dump
 * the last 16 call targets to help you trace what happened.
 *
 * The runtime owns them: xbox_kernel defines all three in
 * src/kernel/xbox_memory_layout.c, and recomp_types.h declares them extern.
 * Declare, do not define -- a definition here as well is a duplicate symbol,
 * and a project copied from this template failed to link on all three:
 *
 *   xbox_memory_layout.obj : error LNK2005: g_icall_count already defined
 *                            in recomp_manual.obj
 */
extern volatile uint32_t g_icall_trace[16];
extern volatile uint32_t g_icall_trace_idx;
extern volatile uint64_t g_icall_count;

typedef void (*recomp_func_t)(void);

/* ── Register state (defined in xbox_memory_layout.c) ──────── */

#include "gen/recomp_types.h"   /* thread-local register model (replaces a plain extern) */
extern ptrdiff_t g_xbox_mem_offset;


/* ── Manual function overrides ─────────────────────────────── */

/*
 * Return a function pointer to override the given Xbox VA, or NULL
 * to fall through to the auto-generated dispatch table.
 *
 * This is called on every indirect call (RECOMP_ICALL) and every
 * direct call through the dispatch table, so keep it fast. A chain
 * of if-statements on uint32_t compiles to a simple comparison
 * sequence; for large override tables, consider a sorted array
 * with binary search.
 *
 * Examples of common override patterns:
 *
 *   // Trace wrapper: log entry/exit around the generated function
 *   extern void sub_00012345(void);
 *   static void traced_sub_00012345(void) {
 *       fprintf(stderr, "[TRACE] sub_00012345 entered, eax=0x%08X\n", g_eax);
 *       sub_00012345();
 *       fprintf(stderr, "[TRACE] sub_00012345 returned, eax=0x%08X\n", g_eax);
 *   }
 *
 *   // Stub: skip a function entirely (return 0 in eax)
 *   static void stub_00067890(void) {
 *       g_eax = 0;
 *   }
 *
 *   // Fix: replace a broken lifted function with correct C
 *   static void fixed_sub_000ABCDE(void) {
 *       // Read arguments from stack/registers per calling convention
 *       uint32_t arg1 = g_ecx;
 *       uint32_t arg2 = MEM32(g_esp + 4);
 *       // ... correct implementation ...
 *       g_eax = result;
 *   }
 */
recomp_func_t recomp_lookup_manual(uint32_t xbox_va)
{
    /*
     * TODO: Add your overrides here. Examples:
     *
     * if (xbox_va == 0x00012345) return traced_sub_00012345;
     * if (xbox_va == 0x00067890) return stub_00067890;
     * if (xbox_va == 0x000ABCDE) return fixed_sub_000ABCDE;
     */

    (void)xbox_va;
    return (recomp_func_t)0;
}

/* ── ICALL failure logging ─────────────────────────────────── */

/*
 * Called when RECOMP_ICALL cannot resolve a target address.
 * This usually means one of:
 *   - A vtable dispatch to an address not in the dispatch table
 *   - A function pointer loaded from uninitialized or corrupt memory
 *   - A kernel thunk address that the bridge doesn't handle
 *
 * During early bring-up you will see many of these. Most are harmless
 * (the ICALL macro pops the dummy return address and continues).
 * Focus on the ones that cause crashes or incorrect behavior.
 */
void recomp_icall_fail_log(uint32_t va)
{
    fprintf(stderr, "[ICALL] Failed to resolve VA 0x%08X (total calls: %llu)\n",
            va, (unsigned long long)g_icall_count);

    /* Dump last 16 call targets from the ring buffer */
    fprintf(stderr, "  Recent ICALL targets:\n");
    for (int i = 0; i < 16; i++) {
        int idx = (g_icall_trace_idx - 16 + i) & 15;
        if (g_icall_trace[idx])
            fprintf(stderr, "    [%2d] 0x%08X\n", i, g_icall_trace[idx]);
    }
    fflush(stderr);
}

/* An indirect call whose target is not code: a null or wild function pointer.
 *
 * Skipping these is right -- calling a data address is worse -- but skipping
 * them *silently* is not. They almost always arrive inside a loop, so the
 * symptom is a hang with no output rather than a diagnosable null vtable call.
 *
 * Rate-limited per address: a spin can produce millions of these, and the
 * useful information is which addresses occur, not how often.
 */
void recomp_icall_not_code_log(uint32_t va)
{
    enum { SLOTS = 16 };
    static uint32_t seen[SLOTS];
    static uint64_t hits[SLOTS];
    static int count;
    int i;

    for (i = 0; i < count; i++)
        if (seen[i] == va)
            break;
    if (i == count) {
        if (count == SLOTS)
            return;
        seen[count] = va;
        hits[count] = 0;
        count++;
    }
    hits[i]++;
    /* Report at 1, 10, 100, 1000 ... rather than once. A single line says a
     * wild pointer was skipped; the progression says it is being skipped in a
     * loop, which is the difference between a curiosity and the reason the
     * title is hung. */
    {
        uint64_t n = hits[i];
        while (n >= 10 && n % 10 == 0)
            n /= 10;
        if (n != 1)
            return;
    }
    fprintf(stderr, "[NULLCALL] ret=%08X arg0=%08X eax=%08X ecx=%08X edx=%08X esi=%08X edi=%08X ebx=%08X"
                    " esp=%08X\n", (unsigned)MEM32(g_esp), (unsigned)MEM32(g_esp+4), (unsigned)g_eax,
            (unsigned)g_ecx, (unsigned)g_edx, (unsigned)g_esi, (unsigned)g_edi, (unsigned)g_ebx, (unsigned)g_esp);
    { uint32_t o = g_esi - 16; int q; if (o < 0x08000000u) { fprintf(stderr, "[NULLOBJ] esi-16:");
      for (q = 0; q < 80; q++) fprintf(stderr, "%s%02X", (q%16==0)?"\n  ":" ", (unsigned)MEM8(o+q));
      fprintf(stderr, "\n"); } }
    fprintf(stderr, "[ICALL] target 0x%08X is not code -- skipped %llu time(s) "
                    "(null or wild function pointer, at call #%llu)\n",
            va, (unsigned long long)hits[i],
            (unsigned long long)g_icall_count);
    fflush(stderr);
}

/* ── Untranslated instructions ───────────────────────────────────────────
 *
 * The lifter emits RECOMP_UNIMPL(text, va) at every instruction it has no
 * translation for, in place of the bare comment it used to leave. The
 * instruction is still a no-op; this only stops the omission being silent.
 * RECOMP_UNIMPL_TRAP=1 aborts at the first hit, at the guest address of the
 * cause rather than wherever the damage surfaces. */
#include <stdlib.h>

int xbox_gdlock_insn(const char *text, uint32_t va);   /* gd1 */
void recomp_unimpl(const char *text, uint32_t va)
{
    if (xbox_gdlock_insn(text, va)) return;   /* gd1: cli/sti */
    static int printed;
    const char *trap = getenv("RECOMP_UNIMPL_TRAP");
    int stop = trap && *trap && *trap != '0';

    if (printed < 50 || stop) {
        printed++;
        fprintf(stderr,
                "[UNIMPL] untranslated instruction REACHED: `%s` at 0x%08X"
                " (a no-op; set RECOMP_UNIMPL_TRAP=1 to stop here)\n",
                text, va);
        fflush(stderr);
    }
    if (stop) abort();
}

/* Deathrow input bridge (HLE): XPP opens the emulated pad but never accepts
 * its USB reports (packet stays 0), so after the real XInputGetState
 * (sub_002444AC, stdcall (handle, XINPUT_STATE*)) fill the state from the
 * host: keyboard on the game window (RECOMP_KEYBOARD=1) or an XInput pad.
 *
 * The game's pad loop (sub_001500E0) keeps one 0x54-byte record per port at
 * 0x26D2C0, XInputOpen's handle first; the handle passed here is looked up
 * there, and the n-th open port (in port order) reads host pad n, the n-th
 * connected XInput pad (xboxrecomp xinput_device.c):
 *
 *   PC pad (XInput)    Xbox             PC pad (XInput)    Xbox
 *   A B X Y            A B X Y          LT / RT            L / R trigger
 *   LB                 White            Left stick         left stick
 *   RB                 Black            Right stick        right stick
 *   Start / Back       Start / Back     LS / RS click      L / R thumb
 *   D-pad              D-pad
 *
 * Face buttons and Black/White are pressure bytes on the Xbox; an XInput pad
 * gives 0 or 255. Sticks pass through unchanged (+Y is up on both); the game
 * applies its own dead zone, and RECOMP_PAD_DEADZONE adds one on the host.
 * Only as many ports exist as RECOMP_USB_PADS plugs in (play.sh: 1). The
 * emulated pad lands on root port RECOMP_USB_PORT, and XAPI numbers root
 * ports 3 4 1 2 as players 1-4, so RECOMP_USB_NDP=4 RECOMP_USB_PORT=2
 * makes it player 1. Some game code reads only player 1's record.
 * Rumble needs nothing here: the game's XInputSetState (sub_0024451B) goes
 * out as a USB output report, which the OHCI model hands to usb_gamepad.c
 * and on to the host pad.
 *
 * Pad scripts (RECOMP_PAD_SCRIPT, RECOMP_PAD_LIVE, RECOMP_PAD_PRESS) are
 * applied to the USB pad's input report, which XPP ignores. So when one is
 * set, the state comes from that report instead (usb_gamepad_report: the
 * host pad and keyboard with the script on top), which also works with no
 * pad plugged in. Without a script nothing changes. */
extern ptrdiff_t xbox_GetMemoryOffset(void);
extern uint32_t xbox_InputGetState(uint32_t port, void *state);
extern int usb_gamepad_report(int pad, uint8_t *out, int max);
extern void sub_002444AC_gen(void);

/* The 20-byte XID input report as the console's XINPUT_STATE gamepad:
 * digital byte 2 (byte 3 reserved), analog 4..11, sticks 12..19 LE. */
static int dr_scripted_state(uint32_t pad, void *state)
{
    static int scripted = -1;
    uint8_t rep[20], *s = (uint8_t *)state;
    int i;

    if (scripted < 0)
        scripted = getenv("RECOMP_PAD_SCRIPT") || getenv("RECOMP_PAD_LIVE")
                   || getenv("RECOMP_PAD_PRESS");
    if (!scripted || usb_gamepad_report((int)pad, rep, (int)sizeof rep) != 20)
        return 0;
    memset(s, 0, 22);
    s[4] = rep[2];                         /* wButtons, low byte */
    s[5] = rep[3];
    for (i = 0; i < 8; i++)
        s[6 + i] = rep[4 + i];             /* bAnalogButtons */
    memcpy(s + 14, rep + 12, 8);           /* sThumbLX LY RX RY */
    return 1;
}
#pragma pack(push, 2)
typedef struct { uint32_t packet; uint16_t buttons; uint8_t analog[8]; int16_t thumb[4]; } DrInput;
#pragma pack(pop)
#define DR_PAD_RECORDS 0x26D2C0u   /* 4 x 0x54, handle at +0 */

/* What [INPUT] logs a change of: the buttons, which analog bytes are past
 * the console's press threshold, and each stick axis as -1/0/+1 at half
 * throw -- enough to check a mapping without a line per frame. */
static uint32_t dr_input_sig(const DrInput *s, uint32_t *sticks)
{
    uint32_t a = 0, k = 0;
    int i;
    for (i = 0; i < 8; i++)
        if (s->analog[i] > 30)
            a |= 1u << i;
    for (i = 0; i < 4; i++)
        k |= (uint32_t)(s->thumb[i] > 16384 ? 1 : s->thumb[i] < -16384 ? 2 : 0) << (2 * i);
    *sticks = k;
    return (uint32_t)s->buttons | a << 16;
}

void sub_002444AC(void)
{
    static uint32_t packet[4];
    static DrInput last[4];
    static uint32_t last_sig[4], last_sticks[4];
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uint32_t handle = *(uint32_t *)(mem + g_esp + 4);
    uint32_t ps = *(uint32_t *)(mem + g_esp + 8);
    uint32_t port, rank = 0, sig, sticks, rc;
    static uint32_t shown_ports;        /* bit n: port n's mapping logged */
    /* The host fills an XBOX_INPUT_STATE, which is 24 bytes with its tail
     * padding; DrInput is the console's packed 22. */
    union { DrInput s; uint8_t raw[24]; } hs;
    DrInput host;

    sub_002444AC_gen();
    if (g_eax != 0)
        return;                         /* device really gone: leave the error */
    /* port = the game's port for this handle; rank = how many open ports
     * come before it, which picks the host pad. The emulated pad sits on
     * HC0 root port 1, which XAPI numbers port 2, so a lone pad is the
     * game's port 2 and must still read host pad 0. */
    for (port = 0; port < 4; port++) {
        uint32_t h = *(uint32_t *)(mem + DR_PAD_RECORDS + port * 0x54u);
        if (h == handle)
            break;
        if (h)
            rank++;
    }
    if (port == 4)
        port = rank = 0;                /* not from the pad loop: player 1 */
    memset(&hs, 0, sizeof(hs));
    rc = dr_scripted_state(rank, &hs) ? 0 : xbox_InputGetState(rank, &hs);
    host = hs.s;
    if (!(shown_ports & 1u << port)) {
        shown_ports |= 1u << port;
        fprintf(stderr, "[INPUT] game port %u (handle %08X) <- host pad %u, rc %08X\n",
                port, handle, rank, rc);
    }
    if (rc != 0)
        return;
    if (memcmp(&host.buttons, &last[port].buttons, sizeof(host) - 4) != 0)
        packet[port]++;
    sig = dr_input_sig(&host, &sticks);
    if (sig != last_sig[port] || sticks != last_sticks[port]) {
        fprintf(stderr, "[INPUT] port %u -> game: buttons=%04X "
                "A B X Y Bk Wh LT RT=%02X %02X %02X %02X %02X %02X %02X %02X "
                "L=%d,%d R=%d,%d\n", port, host.buttons,
                host.analog[0], host.analog[1], host.analog[2], host.analog[3],
                host.analog[4], host.analog[5], host.analog[6], host.analog[7],
                host.thumb[0], host.thumb[1], host.thumb[2], host.thumb[3]);
        last_sig[port] = sig;
        last_sticks[port] = sticks;
    }
    last[port] = host;
    host.packet = packet[port];
    memcpy(mem + ps, &host, sizeof(host));
}

/* Deathrow bring-up: who hammers sub_001C0BAE (DSOUND, thiscall) and what
 * it returns. Summary every 20M calls. */
extern void sub_001C0BAE(void);
extern void sub_001BF7FE(void);

/* Deathrow probe (HLE hack): sub_001C1478 waits for the APU to confirm a
 * DirectSound voice stopped (busy bit 0x8000 at this+0x12), calling
 * sub_001C0BAE until it does. The confirmation needs the APU frame thread
 * (a frame every 0.67 ms) to process the stop and post its notification,
 * and 1000 back-to-back polls are over in well under a millisecond, so the
 * stop was forced nearly every time. Poll for up to DSWAIT_MS of real time,
 * yielding between polls, so the title's own completion can arrive.
 *
 * Only then complete the stop ourselves, and through what the stop
 * notification's DPC calls (0x1BFC5B -> sub_001BF7FE(voice index), thiscall
 * on the owner, ret 4) rather than sub_001C08EC(1) directly: sub_001BF7FE
 * keeps its guards -- defer while the owner is inside a callback (+0x32C),
 * leave a voice the hardware still runs, check that the slot's voice and
 * handle are this one, and unlink only a node still on the service list.
 * Called directly, au26 raced the DPC into a double unlink and gp5 crashed
 * mid-match on a zeroed child-list link in sub_001C13E6. The index is the
 * handle the DPC compares: word [voice + 0xA + 2 * byte [voice + 0x64]].
 *
 * Clearing only the bit stays the last resort: it left the voice listed in
 * au22/au23 (a self-linked hardware list, then a call on a freed voice). */
#define DSWAIT_MS 20
void sub_001C1478(void)
{
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uint32_t self = g_ecx;
    uint16_t *flags = (uint16_t *)(mem + self + 0x12);
    static unsigned waited, guarded, cleared;
    const char *how = NULL;
    int i;

    if (*flags & 1) {
        unsigned long long t0 = GetTickCount64();
        for (i = 0; *flags & 0x8000; i++) {
            g_ecx = self;
            g_esp -= 4;
            *(uint32_t *)(mem + g_esp) = 0x001C148Au;   /* return address the call pushes */
            sub_001C0BAE();
            if (!(*flags & 0x8000))
                break;
            if (i >= 1000 && GetTickCount64() - t0 >= DSWAIT_MS)
                break;
            if (i >= 1000)
                SwitchToThread();
        }
        if (i >= 1000 && !(*flags & 0x8000)) {
            how = "completed by the title after a wait";
            waited++;
        }
        if (*flags & 0x8000) {
            uint32_t owner = *(uint32_t *)(mem + self + 8);
            uint32_t idx = *(uint16_t *)(mem + self + 0xA + 2u * mem[self + 0x64]);
            if (owner && idx < 0x100 &&
                    *(uint32_t *)(mem + owner + 0x330 + idx * 4) == self) {
                g_ecx = owner;
                g_esp -= 8;
                *(uint32_t *)(mem + g_esp + 4) = idx;        /* arg: voice index */
                *(uint32_t *)(mem + g_esp) = 0x001BFC6Eu;    /* the DPC path's return address */
                sub_001BF7FE();                              /* pops both (ret 4) */
            }
            if (!(*flags & 0x8000)) {
                how = "completed through sub_001BF7FE";
                guarded++;
            } else {
                *flags &= (uint16_t)~0x8000;
                how = "bit cleared (guards refused)";
                cleared++;
            }
        }
        if (how && waited + guarded + cleared <= 20)
            fprintf(stderr, "[DSWAIT] voice %08X: %s (waited %u, guarded %u, cleared %u)\n",
                    self, how, waited, guarded, cleared);
    }
    g_ecx = self;
    g_esp += 4;                                          /* ret */
}

/* Deathrow bring-up: XID completion probe. ctx = XPP device object (edi in
 * sub_00244766): ctx[0]=dev, ctx[4]=int, ctx[8]=packet counter (what
 * XInputGetState reads), ctx[0xA2]=flags (bit0 = early exit, bit3 = resubmit).
 * dev[4] bit1 = early exit. dev[0xE] = vtable; vtable[0x14] = report parser. */
static uint32_t xidp_rd(const uint8_t *mem, uint32_t a)
{
    return a < 0x08000000u ? *(const uint32_t *)(mem + a) : 0xDEADBEEFu;
}
static void xidp(const char *tag, uint32_t urb, uint32_t ctx)
{
    static int n[2];
    int k = (tag[1] == 'o');                 /* "pre" -> 0, "post" -> 1 */
    const uint8_t *mem = (const uint8_t *)xbox_GetMemoryOffset();
    uint32_t dev, vt, fn;

    if (n[k]++ >= 40)
        return;
    dev = xidp_rd(mem, ctx);
    vt  = xidp_rd(mem, dev + 0xE);
    fn  = xidp_rd(mem, vt + 0x14);
    fprintf(stderr,
            "[XIDP] %-4s urb=%08X st=%08X ctx=%08X a2=%02X dev=%08X d4=%02X "
            "vt=%08X fn=%08X pkt=%u\n",
            tag, urb, xidp_rd(mem, urb + 4), ctx,
            ctx < 0x08000000u ? mem[ctx + 0xA2] : 0xFF,
            dev, dev < 0x08000000u ? mem[dev + 4] : 0xFF,
            vt, fn, xidp_rd(mem, ctx + 8));
    fflush(stderr);
}

/* Deathrow bring-up: XID input-report completion (sub_00244766, args: URB,
 * endpoint context). Log each distinct URB status (URB+4; <0 = failure),
 * plus the [XIDP] pre/post probe above. */

/* Deathrow probe: heartbeat + watch quit-combo flags [0x26D0A0]/[0x26D0E0]
 * (sub_00147030 quits when both become nonzero). */
#include <time.h>
extern void sub_001500E0_gen(void);

/* [n60] "60 fps matches" ([game] fps60, off by default): matches at 60
 * frames a second instead of 30.
 *
 * The game has both rates. At the start of a match (0x143CB9) it compares the
 * TV's refresh rate at 0x260CA0 with 60: below it, on a 50 Hz set, it presents
 * every vblank and steps at least 1/rate a frame; at 60 it presents every
 * second one and steps at least 2/60. So the rate reads as NTSC's true 59.94,
 * and the game takes its own full-rate path. The value has no other readers
 * than that choice and the step's floor. Set by sub_0017E750 when the video
 * mode is, hence looked at every frame. A match keeps the rate it began with,
 * so the setting takes effect at the next one. */
static void dr_native60(void)
{
    extern int xbox_FramebufferWant60(void);
    static int was;
    int on = xbox_FramebufferWant60();
    uint32_t *rate = (uint32_t *)((uint8_t *)xbox_GetMemoryOffset() + 0x260CA0);

    if (on != was) {
        was = on;
        fprintf(stderr, "[N60] matches at %d frames a second from the next one\n", on ? 60 : 30);
    }
    if (on && *rate == 0x42700000u)            /* 60.0f */
        *rate = 0x426FC28Fu;                   /* 59.94f */
    else if (!on && *rate == 0x426FC28Fu)
        *rate = 0x42700000u;
}

/* ---- [cq1] Conquest money options (Settings > Gameplay) ------------------
 *
 * After a Conquest match the game (sub_00034440, and sub_000EDF90 for the
 * challenges) makes each message on the Conquest screen with sub_000EE140:
 * ecx is its amount, the stack holds the message's ID, a flag, the prize and
 * two more. The amount is written into the message's text and is what's paid
 * or charged when it is opened, so changing it here keeps both the same.
 *
 *   0x09-0x0D  a sponsor signs           ecx paid
 *   0x0E-0x13  a sponsor's extra bonus   ecx paid
 *   0x28A      a shutout                 ecx shown, but never paid
 *   0x3C-0x3F  a challenge match         ecx the team, third argument the prize
 *   0x65-0x69  an enhancement offer      ecx its price
 *
 * Loading a save makes its messages again through the same function, with
 * the amounts already changed, so only the two callers above count. The bets
 * and the match prize are left alone.
 *
 * The shutout message says "bonus awarded", yet the game adds nothing to the
 * money (0x563980) then or when it is read. DR_OPT_SHUTOUT adds it here,
 * before the caller reads the money to add the match prize. */
#include "game_options.h"       /* the toolkit's Gameplay tab */

enum { DR_OPT_TEAM, DR_OPT_PRIZES, DR_OPT_SHUTOUT, DR_OPT_PRICES, DR_OPT_OFFERS, DR_OPT_TACTICS,
       DR_OPT_COUNT };

static const char *const dr_prize_names[] = { "Half", "Normal", "Double", "Triple", "5x" };
static const int dr_prize_pct[] = { 50, 100, 200, 300, 500 };
static const char *const dr_price_names[] = { "Free", "Half", "Normal", "Double" };
static const int dr_price_pct[] = { 0, 50, 100, 200 };
static const char *const dr_offer_names[] = { "Once each", "Keep coming" };

static const char *const dr_team_names[] = { "Your team", "Angels", "Slashers", "Titans", "Droids",
                                             "First Blitzers" };
static const char *const dr_tactic_names[] = { "Yours to set", "Automatic" };
static const int dr_team_ids[] = { 0, 14, 15, 16, 17, 20 };

static const XboxGameOption dr_options[DR_OPT_COUNT] = {
    { "conquest_team", "Play as", "Conquest",
      "Who takes the arena for you in Conquest: your own team, or one of the special ones. "
      "Counts from the next match. Your team keeps its players, upgrades and place, and gets "
      "the prizes, but its match statistics stand still.",
      dr_team_names, 6, NULL, 0 },
    { "bonus_prizes", "Bonus prizes", "Conquest",
      "What sponsors, shutouts and challenge matches pay in Conquest. Counts for new "
      "messages, not ones you already have. The prize for the match itself stays the same.",
      dr_prize_names, 5, NULL, 1 },
    { "shutout_pay", "Pay shutout bonuses", "Conquest",
      "Win without letting in a goal and the game announces a bonus, but never adds it to "
      "your money. On pays it, after the match.",
      NULL, 0, NULL, 0 },
    { "enhancement_prices", "Enhancement prices", "Conquest",
      "What the performance enhancements you're offered in Conquest cost. Counts for new "
      "offers, not ones you already have.",
      dr_price_names, 4, NULL, 2 },
    { "enhancement_offers", "Enhancement offers", "Conquest",
      "The game offers each of its five enhancements once in a Conquest. Keep coming "
      "starts over when you've had all five.",
      dr_offer_names, 2, NULL, 0 },
    { "team_tactics", "Team tactics", "Teammates",
      "A computer team weighs up the score, the time and the disc every few seconds and "
      "attacks or defends to suit. Yours keeps the tactic you last chose, in every mode. "
      "Automatic has it do the same, so it can change what you set with the tactics button.",
      dr_tactic_names, 2, NULL, 0 },
};

void dr_gameplay_init(void)
{
    xbox_FramebufferSetGameOptions(dr_options, DR_OPT_COUNT, NULL);
}

extern void sub_000EE140_gen(void);
void sub_000EE140(void)
{
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uint32_t from = *(uint32_t *)(mem + g_esp);
    uint32_t id = *(uint32_t *)(mem + g_esp + 4);

    if ((from >= 0x34440u && from < 0x35472u) || (from >= 0xEDF90u && from < 0xEE131u)) {
        int prize = dr_prize_pct[xbox_FramebufferGameOption(DR_OPT_PRIZES)];
        int price = dr_price_pct[xbox_FramebufferGameOption(DR_OPT_PRICES)];
        uint32_t *amount = NULL, was;
        int pct = 100;

        if ((id >= 0x09 && id <= 0x13) || id == 0x28A) {
            amount = &g_ecx;
            pct = prize;
        } else if (id >= 0x3C && id <= 0x3F) {
            amount = (uint32_t *)(mem + g_esp + 0xC);
            pct = prize;
        } else if (id >= 0x65 && id <= 0x69) {
            amount = &g_ecx;
            pct = price;
        }
        if (amount && pct != 100) {
            was = *amount;
            *amount = was * (uint32_t)pct / 100;
            fprintf(stderr, "[CQ1] message 0x%X: %u -> %u\n", id, was, *amount);
        }
        if (id == 0x28A && xbox_FramebufferGameOption(DR_OPT_SHUTOUT)) {
            *(uint32_t *)(mem + 0x563980) += g_ecx;
            fprintf(stderr, "[CQ1] shutout bonus paid: %u\n", g_ecx);
        }
    }
    sub_000EE140_gen();
}

/* Playing Conquest as another team ([cq2]).
 *
 * The Conquest's own team (0x563984) runs through its menus, films and saves,
 * all made for teams 1-13, so it stays. Every way into a match copies the
 * team's number to 0x564538 and 0x564540 and its four players from the
 * Conquest's roster to 0x564550 (0xB8 bytes each), then opens the loading
 * page (sub_00039680), which reads them. The other team goes in there, and
 * sub_00034440 finds everything as it was when it books the result. */
#define DR_TEAM_PLAYERS 0x564550u
#define DR_PLAYER_SIZE  0xB8u
static int dr_team_on;                      /* the team standing in, or 0 */
static uint32_t dr_reviews[2];              /* the sides [cq3] below switched, by number */
static uint32_t dr_team_kept[3];            /* 0x564538, 0x564540, the bench's count */
static uint8_t dr_players_kept[4 * DR_PLAYER_SIZE];

/* Record n (from 1) of a table of pointers, each 4 past its record. */
static uint32_t dr_record(uint8_t *mem, uint32_t table, uint32_t count, uint32_t n)
{
    uint32_t p;
    if (!n || n > *(uint32_t *)(mem + count))
        return 0;
    p = *(uint32_t *)(mem + *(uint32_t *)(mem + table) + 4 * (n - 1));
    return p ? p - 4 : 0;
}

extern void sub_000B6490(void);             /* copy a player: ebx to, one argument from */
extern void sub_00039680_gen(void);
void sub_00039680(void)
{
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uint32_t team = (uint32_t)dr_team_ids[xbox_FramebufferGameOption(DR_OPT_TEAM)];
    uint32_t own = *(uint8_t *)(mem + 0x563984), rec, from[4];
    int i;

    dr_reviews[0] = dr_reviews[1] = 0;
    /* the same match loading again keeps its team; any other start is new */
    if (dr_team_on && *(uint32_t *)(mem + 0x564538) != (uint32_t)dr_team_on)
        dr_team_on = 0;
    if (team && !dr_team_on && *(uint32_t *)(mem + 0x5654FC) == 1 &&
        *(uint32_t *)(mem + 0x564538) == own && *(uint32_t *)(mem + 0x56453C) != team &&
        (rec = dr_record(mem, 0x5630BC, 0x5630C0, team)) != 0) {
        for (i = 0; i < 4; i++)
            if (!(from[i] = dr_record(mem, 0x5630A0, 0x5630A4, *(uint32_t *)(mem + rec + 0x44 + 4 * i))))
                break;
        if (i == 4) {
            uint32_t eax = g_eax, ebx = g_ebx, ecx = g_ecx, edx = g_edx;

            dr_team_kept[0] = *(uint32_t *)(mem + 0x564538);
            dr_team_kept[1] = *(uint32_t *)(mem + 0x564540);
            dr_team_kept[2] = *(uint32_t *)(mem + 0x5653B0);
            memcpy(dr_players_kept, mem + DR_TEAM_PLAYERS, sizeof dr_players_kept);
            for (i = 0; i < 4; i++) {
                g_ebx = DR_TEAM_PLAYERS + (uint32_t)i * DR_PLAYER_SIZE;
                g_esp -= 4; *(uint32_t *)(mem + g_esp) = from[i];
                g_esp -= 4; *(uint32_t *)(mem + g_esp) = 0;   /* return address */
                sub_000B6490();
            }
            *(uint32_t *)(mem + 0x564538) = *(uint32_t *)(mem + 0x564540) = team;
            *(uint32_t *)(mem + 0x5653B0) = 0;                 /* no bench of other teams */
            g_eax = eax; g_ebx = ebx; g_ecx = ecx; g_edx = edx;
            dr_team_on = (int)team;
            fprintf(stderr, "[CQ2] team %u plays for team %u\n", team, own);
        }
    }
    sub_00039680_gen();
}

/* Our own team again, for booking the result. */
static void dr_team_back(uint8_t *mem)
{
    if (dr_team_on && *(uint32_t *)(mem + 0x564538) == (uint32_t)dr_team_on) {
        *(uint32_t *)(mem + 0x564538) = dr_team_kept[0];
        *(uint32_t *)(mem + 0x564540) = dr_team_kept[1];
        *(uint32_t *)(mem + 0x5653B0) = dr_team_kept[2];
        memcpy(mem + DR_TEAM_PLAYERS, dr_players_kept, sizeof dr_players_kept);
        fprintf(stderr, "[CQ2] team %u back for the result\n", dr_team_kept[0]);
    }
    dr_team_on = 0;
}

/* Each side's AI ([cq3]): its tactic at +0x90 (0 all-out defence to 4 all-out
 * attack), and at +0x8C whether it reviews that every 4 s, which the game
 * sets only for a side without a player. The review looks at both sides
 * alike. This is the side's update, ecx the side (0x257F38 its vtable). */
extern void sub_0009A6A0_gen(void);
void sub_0009A6A0(void)
{
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uint32_t n = *(uint32_t *)(mem + g_ecx + 0x84);

    if (*(uint32_t *)(mem + g_ecx) == 0x257F38u && n < 2) {
        uint32_t *review = (uint32_t *)(mem + g_ecx + 0x8C);

        if (xbox_FramebufferGameOption(DR_OPT_TACTICS)) {
            if (!*review) {
                *review = 1;
                dr_reviews[n] = g_ecx;
                fprintf(stderr, "[CQ3] side %u reviews its tactic\n", n);
            }
        } else if (dr_reviews[n]) {
            if (dr_reviews[n] == g_ecx)
                *review = 0;
            dr_reviews[n] = 0;
        }
    }
    sub_0009A6A0_gen();
}

/* After a match: 0x563B34 has a bit for each enhancement offered so far, and
 * with all five set no more come. */
extern void sub_00034440_gen(void);
void sub_00034440(void)
{
    uint32_t *had = (uint32_t *)((uint8_t *)xbox_GetMemoryOffset() + 0x563B34);

    dr_team_back((uint8_t *)xbox_GetMemoryOffset());
    if ((*had & 0x1F) == 0x1F && xbox_FramebufferGameOption(DR_OPT_OFFERS)) {
        *had &= ~0x1Fu;
        fprintf(stderr, "[CQ1] all five enhancements offered: starting over\n");
    }
    sub_00034440_gen();
}

/* [n60] The frame timer (ms in 0x2A7A64), with two corrections while
 * dr_native60 has set the rate: the floor is then 1/59.94 s (16.683 ms), not
 * the game's own 1/60 (16.667, menus) or 2/60.
 * - The step is the measured time, never below the floor, so ordinary jitter
 *   can only lengthen it and the game ran 2-3% fast. Within a quarter of the
 *   floor the frame was on time: the step is the floor.
 * - Slow motion eases back by x = 0.82x + 0.18 a frame (0x1470F0, x at
 *   0x260E00), twice as fast at twice the frames. Such a step is redone with
 *   sqrt(0.82), which gives the same curve in seconds. */
extern void sub_00151560_gen(void);
void sub_00151560(void)
{
    static float was = 1.0f;
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    float *ms = (float *)(mem + 0x2A7A64), *slow = (float *)(mem + 0x260E00);
    float lim = *(float *)(mem + 0x2A7A3C) * 1000.0f, d;

    sub_00151560_gen();
    if (!*(uint32_t *)(mem + 0x2A7A38) || lim < 16.675f || lim > 16.70f) {
        was = *slow;
        return;
    }
    if (*ms < lim * 1.25f)
        *ms = lim;
    d = *slow - (0.82f * was + 0.18f);
    if (was >= 0.0f && was < 0.999f && d > -0.0005f && d < 0.0005f)
        *slow = 0.905539f * was + 0.094461f;
    was = *slow;
}

void sub_001500E0(void)
{
    dr_native60();
    {
    static unsigned n, la = 0xFFFFFFFFu, le = 0xFFFFFFFFu;
    static int pr;
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uint32_t a, e;

    sub_001500E0_gen();
    a = *(uint32_t *)(mem + 0x26D0A0);
    e = *(uint32_t *)(mem + 0x26D0E0);
    if ((a != la || e != le) && pr++ < 40) {
        int i;
        fprintf(stderr, "[QUITFLAG] poll #%u t=%ldms 26D0A0=%08X 26D0E0=%08X |",
                n, (long)(clock() * 1000 / CLOCKS_PER_SEC), a, e);
        for (i = 0; i < 8; i++) fprintf(stderr, " %08X", *(uint32_t *)(mem + 0x26D080 + i * 4));
        fprintf(stderr, " |");
        for (i = 0; i < 8; i++) fprintf(stderr, " %08X", *(uint32_t *)(mem + 0x26D0C0 + i * 4));
        fprintf(stderr, "\n"); fflush(stderr);
    }
    la = a; le = e;
    if (++n % 100 == 0) {
        fprintf(stderr, "[HB] poll #%u t=%ldms tid=%lu\n", n, (long)(clock() * 1000 / CLOCKS_PER_SEC), GetCurrentThreadId());
    }
    }
}

/* Deathrow fix (HLE): sub_00179F10 enters lock 0x296FE0 without leaving when
 * the loader flag [0x2A793C] is set. On hardware the next loader reuses the
 * dead thread's KTHREAD and re-enters; here host thread ids differ, so the
 * dead loader keeps the lock and loader #5 + main deadlock. Count the leaked
 * enters per thread and release them when the loader returns. */
extern void __stdcall xbox_RtlLeaveCriticalSection(void *cs);
static __declspec(thread) unsigned dr_leaked;



/* Deathrow probe: Begin (sub_001808A0 -> lock) / End (sub_001808D0 -> sub_00179F60). */
static void dr_be(const char *t)
{
    static int n;
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    if (n++ < 300)
        fprintf(stderr, "[%s] tid=%lu ra=%08X this=%08X flag=%u\n", t, GetCurrentThreadId(),
                *(uint32_t *)(mem + g_esp), g_ecx, *(uint32_t *)(mem + 0x2A793C));
}

/* Deathrow probe: __chkstk-style helpers (eax = bytes to reserve). Log big requests. */
static void dr_chk(const char *t)
{
    static int n;
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    if (g_eax >= 0x10000u && n++ < 40) {
        fprintf(stderr, "[CHKSTK] %s n=%08X ra=%08X esp=%08X tid=%lu\n", t, g_eax,
                *(uint32_t *)(mem + g_esp), g_esp, GetCurrentThreadId());
        fflush(stderr);
    }
}

/* Deathrow probe: ring of recent heap frees (sub_00190F7F = HeapFree(h, flags, p)),
 * dumped when the guest faults far outside mapped memory (e.g. 0xFFFFFFF8). */
typedef struct { uint32_t code, flags; void *rec, *addr; uint32_t np; uintptr_t info[15]; } DrExcRec;
typedef struct { DrExcRec *rec; void *ctx; } DrExcPtrs;
#if defined(_WIN32)
__declspec(dllimport) void * __stdcall AddVectoredExceptionHandler(unsigned long first, long (__stdcall *h)(DrExcPtrs *));
#else
#define AddVectoredExceptionHandler(first, h) ((void)(h))
#endif
typedef struct { unsigned long tid; uint32_t ra, h, f, p, h8, h4; } DrFree;
static DrFree dr_ring[64];
static volatile long dr_ri;

static long __stdcall dr_veh(DrExcPtrs *e)
{
    static int done;
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uintptr_t a;
    int i;
    if (done || e->rec->code != 0xC0000005u || e->rec->np < 2) return 0;
    a = e->rec->info[1] - (uintptr_t)mem;
    if (a < 0xFF100000u) return 0;              /* ordinary MMIO/aperture faults */
    done = 1;
    fprintf(stderr, "[FREES] last heap frees before fault at guest %08llX (oldest first):\n",
            (unsigned long long)a);
    for (i = 0; i < 64; i++) {
        DrFree *r = &dr_ring[(dr_ri + i) & 63];
        if (!r->ra) continue;
        fprintf(stderr, "[FREES] tid=%lu ra=%08X h=%08X f=%X p=%08X hdr[-8]=%08X hdr[-4]=%08X\n",
                r->tid, r->ra, r->h, r->f, r->p, r->h8, r->h4);
    }
    fflush(stderr);
    return 0;                                   /* continue search: let the toolkit report */
}


/* Deathrow probe: pool setup sub_001553E0 / pool teardown sub_00155580. */
extern void sub_00155580_gen(void);
static void dr_pool(const char *t)
{
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uint32_t a = *(uint32_t *)(mem + 0x2A7A0C), b = *(uint32_t *)(mem + 0x2A7A18);
    uint32_t c = *(uint32_t *)(mem + 0x2A7A14), d = *(uint32_t *)(mem + 0x2A7A10);
    fprintf(stderr, "[POOL] %s tid=%lu 0C=%08X [-4]=%08X | 18=%08X [-8]=%08X [-4]=%08X | 14=%08X [-4]=%08X | 10=%08X\n",
            t, GetCurrentThreadId(),
            a, a > 4 && a < 0x08000000u ? *(uint32_t *)(mem + a - 4) : 0,
            b, b > 8 && b < 0x08000000u ? *(uint32_t *)(mem + b - 8) : 0,
            b > 4 && b < 0x08000000u ? *(uint32_t *)(mem + b - 4) : 0,
            c, c > 4 && c < 0x08000000u ? *(uint32_t *)(mem + c - 4) : 0, d);
    fflush(stderr);
}
/* Deathrow fix (HLE): pool teardown frees the 16-aligned pool-2 data pointer
 * [0x2A7A18] instead of the allocation [0x2A7A14]; the word before the aligned
 * pointer is padding. Hardware survives on garbage padding / a readable flash
 * mirror at 0xFFFFFFF8; here it is zero and HeapFree faults. Free the real block. */
void sub_00155580(void)
{
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uint32_t *al = (uint32_t *)(mem + 0x2A7A18), raw = *(uint32_t *)(mem + 0x2A7A14);
    if (*al && raw && *al != raw && (*al - raw) < 16 &&
        (*(uint32_t *)(mem + raw - 4) >> 28) == 1) {
        fprintf(stderr, "[POOL] teardown: free %08X (real block) instead of aligned %08X\n", raw, *al);
        *al = raw;
    }
    sub_00155580_gen();
}

/* Deathrow probe: stack-switching helpers. Log esp before/after each call. */
static void dr_sw(const char *t, uint32_t ra, uint32_t e0, uint32_t a1)
{
    static int n;
    if (n++ < 40) {
        uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
        fprintf(stderr, "[ESPSW] %s tid=%lu ra=%08X esp %08X -> %08X arg=%08X buf[0..6]=%08X %08X %08X %08X %08X %08X\n",
                t, GetCurrentThreadId(), ra, e0, g_esp, a1,
                a1 && a1 < 0x08000000u ? *(uint32_t *)(mem + a1) : 0,
                a1 && a1 < 0x08000000u ? *(uint32_t *)(mem + a1 + 4) : 0,
                a1 && a1 < 0x08000000u ? *(uint32_t *)(mem + a1 + 8) : 0,
                a1 && a1 < 0x08000000u ? *(uint32_t *)(mem + a1 + 12) : 0,
                a1 && a1 < 0x08000000u ? *(uint32_t *)(mem + a1 + 16) : 0,
                a1 && a1 < 0x08000000u ? *(uint32_t *)(mem + a1 + 20) : 0);
        fflush(stderr);
    }
}

/* Deathrow fix: sub_00146990 starts "push esi; push edi; call [eax+0x18]".
 * The lifter counted the prologue's push edi as an argument of the vtable call
 * and snapshotted esp before it, so the call cleanup dropped the saved edi and
 * the epilogue popped every register one slot off (ebx = return address). That
 * clobbered edi in the main loop, which ended the game. Copy of the generated
 * function with the snapshot moved after the push. */
#include "gen/recomp_funcs.h"
#define eax g_eax
#define ecx g_ecx
#define edx g_edx
#define esp g_esp
#define ebx g_ebx
#define esi g_esi
#define edi g_edi
#undef fp_push
#undef fp_pop
#undef fp_top
#undef fp_st
#undef fp_st1

/* Deathrow fix (HLE): GetExitCodeThread (sub_0018E661, stdcall h, LPDWORD).
 * The toolkit's ObReferenceObjectByHandle returns a NULL object, so the XAPI
 * code always reports STILL_ACTIVE (0x103) and the game waits forever for a
 * finished thread. Ask the host instead. */
extern void sub_0018E661_gen(void);
extern void *xbox_ResolveHandleToken(unsigned int token);
void sub_0018E661(void)
{
    uint8_t *mem = (uint8_t *)xbox_GetMemoryOffset();
    uint32_t h = *(uint32_t *)(mem + g_esp + 4), p = *(uint32_t *)(mem + g_esp + 8);

    sub_0018E661_gen();
    if (g_eax && p && p < 0x08000000u && *(uint32_t *)(mem + p) == 0x103u) {
        static int n;
#if defined(_WIN32)
        unsigned long code = 0x103;
#else
        DWORD code = 0x103;
#endif
        int ok = GetExitCodeThread(xbox_ResolveHandleToken(h), &code);
        if (n < 6 && (n++, 1))
            fprintf(stderr, "[EXITCODE] h=%08X host_ok=%d code=%lX\n", h, ok, code);
        if (ok && code != 0x103)
            *(uint32_t *)(mem + p) = (uint32_t)code;
    }
}

/* DIAG: log Create_X registry lookups (sub_0016C890: eax=registry, [esp+4]=name). */


/* DIAG: log per-frame state machine transitions ([0x2A7B8C], table 0x144430). */


/* DIAG: D3DDevice_Reset? (sub_00232120, edi = D3DPRESENT_PARAMETERS). */


/* DIAG: match setup? (sub_00057DC0 writes [0x2A7950] = its result). */


/* DIAG: who sets the match-end reason [0x5654FC]? */
extern void xbox_DumpGuestStack(const char *);











/* DIAG: active profile? [0x5637E4], only written by sub_0007DD00. */

/* DIAG: profile save/load routines that set profile+0x2C4 ([0x5637E4]). */



/* DIAG: game error/log printer (called after "failed to load" paths). */
static int dr_txt(uint32_t p, char *out)
{
    int i;
    if (p < 0x10000u || p >= 0x08000000u) return 0;
    for (i = 0; i < 160; i++) { unsigned char c = MEM8(p + i); if (!c) break; if (c < 32 || c > 126) return 0; out[i] = (char)c; }
    out[i] = 0; return i >= 3;
}
static void dr_show(uint32_t a)
{
    char t[164]; uint32_t k;
    if (dr_txt(a, t)) { fprintf(stderr, " \"%s\"", t); return; }
    if (a < 0x10000u || a >= 0x08000000u) return;
    for (k = 0; k < 16; k += 4) if (dr_txt(MEM32(a + k), t)) { fprintf(stderr, " [+%u]\"%s\"", (unsigned)k, t); return; }
    if (dr_txt(a + 4, t)) fprintf(stderr, " [in]\"%s\"", t);
}
extern void sub_001197B0_gen(void);
void sub_001197B0(void)
{
    static int n; int i;
    if (n++ < 60) {
        fprintf(stderr, "[GAMEMSG] ecx=%08X", (unsigned)g_ecx);
        dr_show(g_ecx);
        for (i = 1; i <= 8; i++) { uint32_t a = MEM32(g_esp + 4 * i); fprintf(stderr, " a%d=%08X", i, (unsigned)a); dr_show(a); }
        fprintf(stderr, "\n"); fflush(stderr);
    }
    sub_001197B0_gen();
}

/* DIAG: per-item lookup inside the failing anim-map loop (sub_000A64F0). */

/* DIAG: match runner (BDAIngame init + match loop). */

/* DirectSound DSP command doorbell (sub_001BF00C writes 3 to base+0x810 and
 * spins until the DSP clears it). Logs the address for RECOMP_APU_DSP_ACK.
 * Logging only. */
extern void sub_001BF00C_gen(void);
void sub_001BF00C(void)
{
    static uint32_t last;
    uint32_t o = g_ecx, a, b, base;
    if (o && (a = MEM32(o + 8)) != 0 && (b = MEM32(a + 0x10)) != 0
          && (base = MEM32(b)) != 0 && base + 0x810 != last) {
        last = base + 0x810;
        fprintf(stderr, "[DSPDB] DirectSound DSP doorbell at 0x%08X (this=0x%08X)\n", last, o);
        fflush(stderr);
    }
    sub_001BF00C_gen();
}
