// SPDX-License-Identifier: MIT
/* Unit tests for the pure parts of the guest kernel: the timer table and its
 * signal ordering (ktimer_table.h), the vblank hold (vblank_hold.h), the
 * contiguous arena (contig_arena.c), the device bus (xbox_devbus.c) and the
 * launch policy (launch_policy.h).
 * Plain C; exit code 0 = pass. */
#include "kernel.h"
#include "xbox_memory_layout.h"
#include "xbox_phys_tag.h"
#include "ktimer_table.h"
#include "vblank_hold.h"
#include "jmp_slots.h"
#include "contig_arena.h"
#include "guest_vmem.h"
#include "ke_tick.h"
#include "guest_span.h"
#include "launch_policy.h"
#include "video_gamma.h"
#include "nv2a_texel.h"
#include <pthread.h>
#include <sched.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } \
} while (0)

/* ---- timer table ---- */

static void test_timer_table(void)
{
    XboxTimer t[4];
    uint32_t dpc = 0;
    int was;

    memset(t, 0, sizeof t);
    CHECK(ktimer_arm(t, 4, 0x1000, 0, 100, 0, &was) == 0 && !was);
    CHECK(ktimer_arm(t, 4, 0x2000, 0x9000, 50, 20, &was) == 1 && !was);
    CHECK(ktimer_arm(t, 4, 0x1000, 0, 120, 0, &was) == 0 && was);   /* re-set: same slot */
    CHECK(ktimer_find(t, 4, 0x1000)->due_ms == 120);

    /* Only what is due fires; a periodic one is rescheduled from now. */
    CHECK(ktimer_take_due(&t[0], 119, &dpc) == 0);
    CHECK(ktimer_take_due(&t[1], 55, &dpc) == 0x2000 && dpc == 0x9000);
    CHECK(t[1].timer_va == 0x2000 && t[1].due_ms == 75);
    CHECK(ktimer_take_due(&t[0], 120, &dpc) == 0x1000 && dpc == 0);
    CHECK(t[0].timer_va == 0);                                       /* one-shot: gone */
    CHECK(ktimer_take_due(&t[0], 500, &dpc) == 0);

    /* Full table: the arm is refused. */
    CHECK(ktimer_arm(t, 4, 0x3000, 0, 1, 0, &was) == 0);
    CHECK(ktimer_arm(t, 4, 0x4000, 0, 1, 0, &was) == 2);
    CHECK(ktimer_arm(t, 4, 0x5000, 0, 1, 0, &was) == 3);
    CHECK(ktimer_arm(t, 4, 0x6000, 0, 1, 0, &was) == -1);
    CHECK(ktimer_cancel(t, 4, 0x4000) == 1);
    CHECK(ktimer_cancel(t, 4, 0x4000) == 0);
    CHECK(ktimer_find(t, 4, 0x4000) == NULL);
    CHECK(ktimer_arm(t, 4, 0x6000, 0, 1, 0, &was) == 2);
}

/* The kernel's rule: set = reset the signal, then arm; expire = take, then
 * signal; both under the timer lock. A setter that re-arms a one-shot due at
 * once and then waits for its signal must always see it. */
#define SIGNAL_ROUNDS 20000
static XboxTimer        s_tt[8];
static CRITICAL_SECTION s_tlock;
static volatile long    s_signal, s_stop, s_lost;

static DWORD WINAPI timer_expirer(LPVOID p)
{
    (void)p;
    while (!s_stop) {
        long long now = 1000;
        int i;
        for (i = 0; i < 8; i++) {
            uint32_t dpc;
            EnterCriticalSection(&s_tlock);
            if (ktimer_take_due(&s_tt[i], now, &dpc))
                __atomic_store_n(&s_signal, 1, __ATOMIC_SEQ_CST);
            LeaveCriticalSection(&s_tlock);
        }
    }
    return 0;
}

static void test_timer_signal_order(void)
{
    HANDLE th;
    int r, was;

    InitializeCriticalSection(&s_tlock);
    memset(s_tt, 0, sizeof s_tt);
    th = CreateThread(NULL, 0, timer_expirer, NULL, 0, NULL);
    for (r = 0; r < SIGNAL_ROUNDS; r++) {
        int spins = 0;
        EnterCriticalSection(&s_tlock);
        __atomic_store_n(&s_signal, 0, __ATOMIC_SEQ_CST);        /* reset ... */
        ktimer_arm(s_tt, 8, 0x7000, 0, 0, 0, &was);              /* ... then publish */
        LeaveCriticalSection(&s_tlock);
        while (!__atomic_load_n(&s_signal, __ATOMIC_SEQ_CST)) {
            EnterCriticalSection(&s_tlock);
            if (!ktimer_find(s_tt, 8, 0x7000) && !s_signal) {      /* fired, signal gone */
                s_lost++;
                LeaveCriticalSection(&s_tlock);
                break;
            }
            LeaveCriticalSection(&s_tlock);
            if (++spins > 1000000) { s_lost++; break; }
            SwitchToThread();
        }
    }
    s_stop = 1;
    WaitForSingleObject(th, INFINITE);
    CloseHandle(th);
    CHECK(s_lost == 0);
}

/* ---- vblank hold ---- */

static void test_vblank_hold(void)
{
    volatile long long h = 0;

    CHECK(!vblank_hold_active(&h, 0));
    CHECK(!vblank_hold_dpc_started(&h, 10));        /* not armed: no release */
    CHECK(h == 0);

    vblank_hold_arm(&h);
    CHECK(vblank_hold_active(&h, 1000000));         /* held until the DPC starts */
    CHECK(vblank_hold_dpc_started(&h, 5000));
    CHECK(h == 5000 + VBLANK_HOLD_GRACE_US);
    CHECK(!vblank_hold_dpc_started(&h, 6000));      /* only from "held": no extension */
    CHECK(h == 5000 + VBLANK_HOLD_GRACE_US);
    CHECK(vblank_hold_active(&h, 5299));
    CHECK(!vblank_hold_active(&h, 5300));           /* expired ... */
    CHECK(h == 0);                                  /* ... and cleared */

    vblank_hold_arm(&h);
    vblank_hold_cancel(&h);
    CHECK(!vblank_hold_active(&h, 0));
    CHECK(!vblank_hold_dpc_started(&h, 1));         /* a late release after a cancel */
    CHECK(h == 0);

    /* An expiry seen late must not clear a new arm. */
    vblank_hold_arm(&h);
    vblank_hold_dpc_started(&h, 100);
    {
        long long seen = h;                         /* the ack pass read this ... */
        vblank_hold_arm(&h);                        /* ... the next tick re-arms ... */
        __atomic_compare_exchange_n(&h, &seen, 0LL, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
        CHECK(h == -1);                             /* ... and the CAS fails */
    }
    CHECK(vblank_hold_active(&h, 999999));
}

/* ---- contiguous arena ---- */

static void test_arena(void)
{
    static ContigBlock store[64];
    ContigArena a;
    ContigStats st;
    const uint32_t base = 0x80010000u, limit = 0x80010000u + 64 * 4096;
    uint32_t p1, p2, p3, p4, p5;

    contig_arena_init(&a, store, 64, base, limit);
    p1 = contig_arena_alloc(&a, 100, 0);
    CHECK(p1 == base);
    CHECK(contig_arena_block_size(&a, p1) == 4096);
    CHECK(contig_arena_block_size(&a, p1 + 4095) == 4096);
    p2 = contig_arena_alloc(&a, 8192, 4096);
    CHECK(p2 == base + 4096);
    p3 = contig_arena_alloc(&a, 4096, 0x10000);    /* aligned: leaves a free gap */
    CHECK(p3 == 0x80020000u);
    CHECK(a.next == p3 + 4096 && a.high == a.next);
    contig_arena_stats(&a, &st);
    CHECK(st.free_below == 0x80020000u - (base + 3 * 4096));

    /* Freed blocks are reused first fit, and merge with free neighbours. */
    CHECK(contig_arena_free(&a, p1) == 4096);
    CHECK(contig_arena_free(&a, p1) == 0);          /* twice: refused */
    CHECK(contig_arena_free(&a, p2 + 4096) == 0);   /* not a block start */
    CHECK(contig_arena_block_size(&a, p1) == 0);
    p4 = contig_arena_alloc(&a, 4096, 0);
    CHECK(p4 == p1);
    CHECK(contig_arena_free(&a, p2) == 8192);
    CHECK(contig_arena_free(&a, p4) == 4096);       /* p4, p2 and the gap merge */
    contig_arena_stats(&a, &st);
    CHECK(st.blocks == 2);                          /* one free run, p3 */
    CHECK(st.largest_free == p3 - base);
    p5 = contig_arena_alloc(&a, 3 * 4096, 0);
    CHECK(p5 == base);

    /* Freeing the top block gives the space back to the top. */
    CHECK(contig_arena_free(&a, p3) == 4096);
    CHECK(a.next == base + 3 * 4096);
    CHECK(a.high == 0x80021000u);                   /* the high-water mark stays */
    CHECK(contig_arena_free(&a, p5) == 3 * 4096);
    CHECK(a.n == 0 && a.next == base);

    CHECK(contig_arena_alloc(&a, 4096, 0x3000) == 0);   /* not a power of two */
    CHECK(a.n == 0);

    /* Full: refused. */
    CHECK(contig_arena_alloc(&a, 65 * 4096, 0) == 0);
    CHECK(contig_arena_alloc(&a, 64 * 4096, 0) == base);
    CHECK(contig_arena_alloc(&a, 1, 0) == 0);
}

/* ---- device bus ---- */

static void test_devbus(void)
{
    HANDLE wake = xbox_irq_wake_event();

    CHECK(wake != NULL);
    CHECK(xbox_irq_wake_event() == wake);
    CHECK(xbox_irq_pending_mask() == 0);
    xbox_set_irq_line(3, 1);
    xbox_set_irq_line(9, 1);
    CHECK(xbox_irq_pending_mask() == ((1u << 3) | (1u << 9)));
    CHECK(WaitForSingleObject(wake, 0) == WAIT_OBJECT_0);
    CHECK(WaitForSingleObject(wake, 0) == WAIT_TIMEOUT);   /* auto-reset */
    xbox_set_irq_line(3, 0);
    CHECK(xbox_irq_pending_mask() == (1u << 9));
    xbox_set_irq_line(40, 1);                               /* no such line */
    CHECK(xbox_irq_pending_mask() == (1u << 9));
    xbox_set_irq_line(9, 0);

    CHECK(!xbox_ContiguousIsPhysical(0x01000000));
    xbox_contig_publish_range(0x00400000, 0x00500000);
    CHECK(xbox_ContiguousIsPhysical(0x00400000));
    CHECK(xbox_ContiguousIsPhysical(0x004FFFFF));
    CHECK(!xbox_ContiguousIsPhysical(0x00500000));
    CHECK(!xbox_ContiguousIsPhysical(0x003FFFFF));
    xbox_contig_publish_range(0x00200000, 0x00480000);     /* lower: nothing shrinks */
    CHECK(!xbox_ContiguousIsPhysical(0x00300000));
    CHECK(xbox_ContiguousIsPhysical(0x004FFFFF));
    xbox_contig_publish_range(0x00400000, 0x00600000);
    CHECK(xbox_ContiguousIsPhysical(0x005FFFFF));
}

/* ---- physical addresses of ordinary RAM ----
 * FlatOut's FMOD streams music from a heap buffer at VA 0x01497B50; its
 * physical address used to be the VA itself, which the APU read from the
 * contiguous window once the arena had grown past it: noise. */
static void test_lowram_tag(void)
{
    uint32_t p = xbox_phys_tag_lowram(0x01497B50u);
    CHECK(p != 0x01497B50u);
    CHECK(xbox_phys_is_lowram(p));
    CHECK(xbox_phys_lowram_va(p) == 0x01497B50u);
    CHECK(xbox_phys_tag_lowram(0x0000F000u) == 0x0000F000u);   /* page zero, fake TIB */
    CHECK(xbox_phys_tag_lowram(0x04000000u) == 0x04000000u);   /* above the console's RAM */
    CHECK(!xbox_phys_is_lowram(0x01497B50u));                  /* arena offsets stay plain */
    CHECK(!xbox_phys_is_lowram(0x03FFF000u));
    /* the device rule: tagged -> the heap VA, arena -> the window, else as is */
    xbox_contig_publish_range(0x00400000, 0x02000000);
    CHECK(xbox_phys_to_guest(p) == 0x01497B50u);
    CHECK(xbox_phys_to_guest(0x01497B50u) == 0x81497B50u);
    CHECK(xbox_phys_to_guest(0x02100000u) == 0x02100000u);
}

/* ---- extended VMA switch ---- */

static void test_ext_vma_switch(void)
{
    /* 16 MB of guest space below the top, placed at a high host address. */
    const uint64_t top = 0x7F000000u;
    void *probe = VirtualAlloc(NULL, 32u << 20, MEM_RESERVE, PAGE_NOACCESS);   /* a free host range */
    ptrdiff_t offset = (ptrdiff_t)((uintptr_t)probe - top);

    CHECK(probe != NULL);
    VirtualFree(probe, 0, MEM_RELEASE);

    unsetenv("RECOMP_EXT_VMA");
    CHECK(!guest_vmem_init(offset, 0x04000000u, top) && !guest_vmem_active());
    setenv("RECOMP_EXT_VMA", "", 1);
    CHECK(!guest_vmem_init(offset, 0x04000000u, top) && !guest_vmem_active());
    setenv("RECOMP_EXT_VMA", "0", 1);
    CHECK(!guest_vmem_init(offset, 0x04000000u, top) && !guest_vmem_active());
    setenv("RECOMP_EXT_VMA", "1", 1);
    CHECK(guest_vmem_init(offset, 0x04000000u, top) && guest_vmem_active());

    /* A file buffer in committed extended memory is the title's own (FlatOut's save writes, 2026-12-17); reserved,
     * free or partly committed memory is not, and below the tracker is not its business. */
    {
        uint32_t base = 0x7F100000u, size = 0x10000u, st = 0;
        CHECK(guest_vmem_allocate(&base, &size, 0x2000u, 0x04u, &st) && st == 0);       /* reserve 64 KB */
        CHECK(!guest_vmem_committed(0x7F100000u, 0x1000u));
        base = 0x7F100000u; size = 0x2000u;
        CHECK(guest_vmem_allocate(&base, &size, 0x1000u, 0x04u, &st) && st == 0);       /* commit 8 KB */
        CHECK(guest_vmem_committed(0x7F100000u, 0x2000u));
        CHECK(guest_vmem_committed(0x7F100A40u, 0x1000u));
        CHECK(!guest_vmem_committed(0x7F101A40u, 0x1000u));                             /* runs past the commit */
        CHECK(!guest_vmem_committed(0x7F200000u, 0x10u));                               /* free */
        CHECK(!guest_vmem_committed(0x00100000u, 0x10u));                               /* below the tracker */
        CHECK(!guest_vmem_committed(0x7FFDF000u, 0x2000u));                             /* past the top */
    }
    guest_vmem_shutdown();
    CHECK(!guest_vmem_active());
    CHECK(!guest_vmem_committed(0x7F100000u, 0x1000u));
    unsetenv("RECOMP_EXT_VMA");
}

/* ---- setjmp buffers: dead frames' buffers are dropped ---- */

static void test_jmp_prune(void)
{
    /* Buffers by guest address, armed in this order; the stack grows down. */
    uint32_t bufs[5] = { 0x00F7F800u, 0x00F7F400u, 0x00F7F100u, 0x00F7F000u, 0x01200000u };
    int n;

    /* setjmp armed with esp 0x00F7F200: 0xF7F100 and 0xF7F000 are below it, their frames returned.
     * 0x01200000 is far above (not this frame's stack): kept. */
    n = jmp_slots_prune(bufs, 5, 0x00F7F200u);
    CHECK(n == 3);
    CHECK(bufs[0] == 0x00F7F800u && bufs[1] == 0x00F7F400u && bufs[2] == 0x01200000u);

    /* A buffer far below esp (another stack, or the heap) is not judged. */
    bufs[3] = 0x00100000u;
    n = jmp_slots_prune(bufs, 4, 0x00F7F200u);
    CHECK(n == 4);
    CHECK(jmp_slots_prune(bufs, 0, 0x00F7F200u) == 0);
}

/* ---- launch policy: HalReturnToFirmware ---- */

static void test_launch_policy(void)
{
    /* The title quits or fails: the process exits, as before. */
    CHECK(launch_policy(2, 1, 1, 0) == LAUNCH_EXIT);          /* dashboard, main menu */
    CHECK(launch_policy(2, 1, 1, 1) == LAUNCH_EXIT);          /* dashboard, error */
    CHECK(launch_policy(2, 0, 0, 0) == LAUNCH_EXIT);          /* no launch page: plain reboot/quit */
    CHECK(launch_policy(1, 1, 1, 7) == LAUNCH_EXIT);          /* routine 1 (reboot), not a hand-off */
    CHECK(launch_policy(2, 1, 0, 7) == LAUNCH_EXIT);          /* launch another title (type 0), not the dashboard */
    CHECK(launch_policy(2, 1, 3, 7) == LAUNCH_EXIT);
    /* A dashboard page the port cannot show: refused, back to the title. Reason 7: a title's
     * "create a new Xbox Live account" (its YES to "return to the Xbox Dashboard?"). */
    CHECK(launch_policy(2, 1, 1, 7) == LAUNCH_REFUSE);
    CHECK(launch_policy(2, 1, 1, 2) == LAUNCH_REFUSE);         /* memory */
    CHECK(launch_policy(2, 1, 1, 3) == LAUNCH_REFUSE);         /* settings */
    CHECK(launch_policy(2, 1, 1, 0x10000) == LAUNCH_REFUSE);   /* an Xbox Live reason above 0xFFFF */
}

/* ---- the title's scan-out gamma ramp ---- */
static void test_video_gamma(void)
{
    uint8_t in[768], out[768];
    uint32_t g0 = video_gamma_gen();
    CHECK(video_gamma_get(out) == g0);
    for (int i = 0; i < 256; i++)               /* not set yet: identity */
        CHECK(out[i] == i && out[256 + i] == i && out[512 + i] == i);
    CHECK(video_gamma_is_identity(out));
    for (int i = 0; i < 256; i++) {
        in[i] = (uint8_t)i;
        in[256 + i] = (uint8_t)(i > 10 ? i - 10 : 0);
        in[512 + i] = (uint8_t)(i / 2);
    }
    CHECK(!video_gamma_is_identity(in));
    video_gamma_set(in);
    CHECK(video_gamma_gen() == g0 + 1);
    CHECK(video_gamma_get(out) == g0 + 1 && memcmp(in, out, 768) == 0);
    video_gamma_set(NULL);                      /* back to identity */
    CHECK(video_gamma_get(out) == g0 + 2 && video_gamma_is_identity(out));
}

/* KeTickCount has two writers (the executor's ack pass and the 1 ms tick thread), each storing a GetTickCount()
 * it sampled a moment before: the later store must never put the clock back (audit 2026-12-20), at the 2^32 ms wrap
 * and after it, whatever the sample's age, and a published 0 is a value like any other (review 2026-12-21). */
static void test_ke_tick_publish(void)
{
    KeTick k = {0};
    volatile uint32_t t = 0xDEADBEEFu;
    ke_tick_publish(&k, &t, 100);              /* never written: the first sample lands, whatever the slot held */
    CHECK(t == 100);
    ke_tick_publish(&k, &t, 99);
    CHECK(t == 100);                           /* a stale sample does not go back */
    ke_tick_publish(&k, &t, 100);
    CHECK(t == 100);
    ke_tick_publish(&k, &t, 101);
    CHECK(t == 101);
    ke_tick_publish(&k, &t, 1);                /* any age: not back */
    CHECK(t == 101);
    ke_tick_publish(&k, &t, 101 + 0x80000000ull); /* a real gap of 2^31 ms is forward (it read as stale mod 2^32) */
    CHECK(t == 101u + 0x80000000u);

    KeTick w = {0};
    volatile uint32_t s = 0;
    ke_tick_publish(&w, &s, 0xFFFFFFF0ull);
    CHECK(s == 0xFFFFFFF0u);
    ke_tick_publish(&w, &s, 0x100000000ull);   /* the guest's wrap lands exactly on 0 */
    CHECK(s == 0);
    ke_tick_publish(&w, &s, 0xFFFFFFF8ull);    /* a sample from before the wrap: 0 is a value, not "unset" */
    CHECK(s == 0);
    ke_tick_publish(&w, &s, 0xFFFFFFF0ull - 90000u); /* one from 90 s before the wrap: not back either */
    CHECK(s == 0);
    ke_tick_publish(&w, &s, 0x100000005ull);
    CHECK(s == 5 && w.last == 0x100000005ull);

    KeTick z = {0};
    volatile uint32_t u = 7;
    ke_tick_publish(&z, &u, 0);                /* the first sample is 0 */
    CHECK(u == 0 && z.written);
    ke_tick_publish(&z, &u, 0);
    CHECK(u == 0);
    ke_tick_publish(&z, &u, 1);
    CHECK(u == 1);
}

/* Two writers at once, each publishing a sample of a shared clock it took a moment before (and then yields), across
 * the wrap: a reader never sees the slot go back. */
static volatile uint64_t s_tk_clock = 0xFFFF0000ull;
static volatile uint32_t s_tk_slot;
static volatile int s_tk_stop;
static KeTick s_tk;

static void *tk_writer(void *arg)
{
    (void)arg;
    for (int i = 0; i < 200000; i++) {
        uint64_t now = __atomic_add_fetch(&s_tk_clock, 1, __ATOMIC_SEQ_CST);
        if (i % 7 == 0)
            sched_yield();                     /* preempted between the sample and the publish */
        ke_tick_publish(&s_tk, &s_tk_slot, now);
    }
    return NULL;
}

static void test_ke_tick_threads(void)
{
    pthread_t a, b;
    ke_tick_publish(&s_tk, &s_tk_slot, s_tk_clock);
    pthread_create(&a, NULL, tk_writer, NULL);
    pthread_create(&b, NULL, tk_writer, NULL);
    uint32_t prev = __atomic_load_n(&s_tk_slot, __ATOMIC_ACQUIRE);
    int back = 0;
    for (int i = 0; i < 2000000; i++) {
        uint32_t v = __atomic_load_n(&s_tk_slot, __ATOMIC_ACQUIRE);
        if ((int32_t)(v - prev) < 0)
            back++;
        prev = v;
    }
    pthread_join(a, NULL);
    pthread_join(b, NULL);
    CHECK(back == 0);
    CHECK(s_tk_slot == (uint32_t)s_tk_clock);  /* the newest sample is the last word */
    CHECK(s_tk.last == 0xFFFF0000ull + 400000ull);
}

/* A span counts as memory only in a window that is mapped (audit review 2026-12-20). */
static void test_guest_span(void)
{
    const GuestWindow w[] = {
        { 0xF0000000u, 0xF4000000u, 1 },     /* tiled aperture, first */
        { 0x00010000u, 0x04000000u, 1 },     /* RAM */
        { 0x04000000u, 0x08000000u, 0 },     /* a mirror whose map failed */
        { 0x08000000u, 0x0C000000u, 1 },
    };
    CHECK(guest_span_in(w, 4, 0x00010000u, 4) == 1);
    CHECK(guest_span_in(w, 4, 0x03FFFFFCu, 4) == 1);
    CHECK(guest_span_in(w, 4, 0x03FFFFFEu, 4) == -1);          /* straddles RAM and the failed mirror */
    CHECK(guest_span_in(w, 4, 0x04001000u, 4) == 0);           /* nominally mirrored, not mapped */
    CHECK(guest_span_in(w, 4, 0x08001000u, 4) == 1);
    CHECK(guest_span_in(w, 4, 0xF3FFFFFCu, 4) == 1);
    CHECK(guest_span_in(w, 4, 0xF3FFFFFDu, 4) == -1);          /* runs past the aperture */
    CHECK(guest_span_in(w, 4, 0x00000034u, 4) == -1);          /* page zero */
    CHECK(guest_span_in(w, 4, 0x00010000u, 0) == 0);
    CHECK(guest_span_in(w, 4, 0xFFFFFFFFFFFFFFFEull, 4) == 0); /* wraps */
}

/* The layout's windows (xbox_GuestSpanMapped) start RAM at a fixed page, whatever thread asks: the GPU semaphore check
 * used the calling thread's TIB (g_fs_base) as RAM's first byte, so on a thread whose TIB is high in the heap every word
 * below it looked unmapped (review 2026-12-21). */
static void test_guest_layout_windows(void)
{
    GuestWindow w[3 + 4];
    const int mirrors[4] = { 1, 0, 1, 1 };
    const uint64_t ram = 0x04000000u;
    int n = guest_layout_windows(w, 0xF0000000u, 0x02000000u, 1, 0x80000000u, 0x04000000u, 1, ram, mirrors, 4);
    CHECK(n == 7);
    CHECK(guest_span_in(w, n, 0x00010000u, 4) == 1);           /* below any guest thread's TIB: RAM */
    CHECK(guest_span_in(w, n, GUEST_RAM_FIRST, 4) == 1);
    CHECK(guest_span_in(w, n, GUEST_RAM_FIRST - 4, 4) == -1);  /* page zero: in no window */
    CHECK(guest_span_in(w, n, 0x03FFFFFCu, 4) == 1);
    CHECK(guest_span_in(w, n, 0x04000010u, 4) == 1);           /* the first mirror, mapped */
    CHECK(guest_span_in(w, n, 0x08000010u, 4) == 0);           /* the second, not mapped */
    CHECK(guest_span_in(w, n, 0x80000000u, 4) == 1);           /* the contiguous window */
    CHECK(guest_span_in(w, n, 0xF1FFFFFCu, 4) == 1);           /* the aperture, up to its mapped size */
    CHECK(guest_span_in(w, n, 0xF2000000u, 4) == -1);
}

/* NV2A texel decoders (nv2a_texel.h). 0x3A is SZ_A8B8G8R8, which Xbox D3D uses for Q8W8V8U8 (HP1's lake ripple map):
 * U in byte 0 (red), V byte 1 (green), W byte 2 (blue), Q byte 3 (alpha); it had no decoder and uploaded magenta.
 * The pattern is placed by a Morton index written out here (x0 | y0 << 1 | x1 << 2 | y1 << 3 for a 4x4), not by the
 * runtime's swizzle code, and read back through it. */
static void test_nv2a_texel(void)
{
    uint32_t img[16], argb = 0;
    for (uint32_t y = 0; y < 4; y++)
        for (uint32_t x = 0; x < 4; x++) {
            uint32_t m = (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2;
            uint8_t uu = (uint8_t)(x * 0x20 - 0x30), vv = (uint8_t)(0x90 + y), ww = (uint8_t)(x + 4 * y), qq = 0xC0;
            img[m] = (uint32_t)uu | (uint32_t)vv << 8 | (uint32_t)ww << 16 | (uint32_t)qq << 24;
        }
    CHECK(nv2a_linear_twin(0x3A) == 0x3F);
    for (uint32_t y = 0; y < 4; y++)
        for (uint32_t x = 0; x < 4; x++) {
            uint32_t uu = (uint8_t)(x * 0x20 - 0x30), vv = 0x90 + y, ww = x + 4 * y;
            CHECK(nv2a_texel_linear(nv2a_linear_twin(0x3A), (const uint8_t *)img, swizzle_offset(x, y, 4, 4), &argb));
            CHECK(argb == (0xC0000000u | uu << 16 | vv << 8 | ww));   /* A = Q, R = U, G = V, B = W */
        }
    /* the other two channel-swapped formats: bytes 0..3 = 11 22 33 44 */
    {
        const uint8_t px[4] = { 0x11, 0x22, 0x33, 0x44 };
        CHECK(nv2a_linear_twin(0x3B) == 0x40 && nv2a_linear_twin(0x3C) == 0x41);
        CHECK(nv2a_texel_linear(0x40, px, 0, &argb) && argb == 0x11223344u);   /* B8G8R8A8: A byte 0, R byte 1 */
        CHECK(nv2a_texel_linear(0x41, px, 0, &argb) && argb == 0x11443322u);   /* R8G8B8A8: A byte 0, R byte 3 */
    }
    /* G8B8 (V8U8): byte 0 to blue and red, byte 1 to green and alpha */
    {
        const uint8_t gb[4] = { 0x81, 0x7F, 0x01, 0xFE };
        CHECK(nv2a_linear_twin(0x28) == 0x17);
        CHECK(nv2a_texel_linear(0x17, gb, 0, &argb) && argb == 0x7F817F81u);
        CHECK(nv2a_texel_linear(0x17, gb, 1, &argb) && argb == 0xFE01FE01u);
    }
    /* R6G5B5 (L6V5U5): R6 bits 10..15, G5 5..9, B5 0..4; a negative 5-bit V (0x10) keeps the top bit of its byte */
    {
        const uint16_t rgb[2] = { (uint16_t)(63u << 10 | 0x10u << 5 | 0x0Fu), 0 };
        CHECK(nv2a_linear_twin(0x27) == 0x37);
        CHECK(nv2a_texel_linear(0x37, (const uint8_t *)rgb, 0, &argb));
        CHECK(argb >> 24 == 0xFF && ((argb >> 16) & 0xFF) == 0xFF && ((argb >> 8) & 0xFF) == 0x84
              && (argb & 0xFF) == 0x7B);   /* top bits repeated: 10000 -> 10000100, 01111 -> 01111011 */
        CHECK(nv2a_texel_linear(0x37, (const uint8_t *)rgb, 1, &argb) && argb == 0xFF000000u);
    }
    CHECK(!nv2a_texel_linear(0x3A, (const uint8_t *)img, 0, &argb));   /* swizzled codes go through the twin */
}

int main(void)
{
    test_nv2a_texel();
    test_timer_table();
    test_timer_signal_order();
    test_vblank_hold();
    test_jmp_prune();
    test_arena();
    test_devbus();
    test_lowram_tag();
    test_ext_vma_switch();
    test_launch_policy();
    test_video_gamma();
    test_ke_tick_publish();
    test_ke_tick_threads();
    test_guest_span();
    test_guest_layout_windows();
    if (failures) {
        fprintf(stderr, "kernel_parts: %d failure(s)\n", failures);
        return 1;
    }
    printf("kernel_parts: all passed\n");
    return 0;
}
