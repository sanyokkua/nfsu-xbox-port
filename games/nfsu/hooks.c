/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * Hand-written replacements and wrappers for lifted NFS Underground (Xbox) functions.
 *
 * regen.sh passes THIS file to the lifter (--exclude-manual), which reads it by line shape:
 *   void sub_XXXXXXXX(void)               a function written by hand here
 *   extern void sub_XXXXXXXX_gen(void);   the lifted body is kept, renamed, and wrapped by the function above
 * and keeps the name of every sub_XXXXXXXX that appears anywhere in the file. Keep every override in this one
 * file, and keep those line shapes.
 *
 * Calling convention used here: thiscall has `this` in ecx, arguments on the guest stack, callee pops them;
 * cdecl callers pop. At entry [esp] is the guest return address and [esp+4] the first argument. A wrapper calls
 * the lifted body (sub_X_gen), which returns for the guest; a replacement must pop its own return address.
 * Memory means guest memory: MEM32(va) and friends. */
#define RECOMP_GENERATED_CODE
#include "recomp_funcs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "nfsu.h"
#include "common/game_api.h"
#include "xdk/xdk_hooks.h"
#include "kernel/nv2a_backend.h"
#include "kernel/xbox_memory_layout.h"

/* ---- the lifted functions this file replaces or wraps --------------------------------------------------------- */

extern void sub_001CF6C0_gen(void);   /* D3D Swap */
extern void sub_001D0340_gen(void);   /* D3D wait for a fence */
extern void sub_001D9BB0_gen(void);   /* D3D vblank handler */
extern void sub_001DA120_gen(void);   /* D3D PGRAPH software-method handler */
extern void sub_001D950E_gen(void);   /* D3D: load the video DAC's palette (the scan-out gamma ramp) */
extern void sub_001E4CA1_gen(void);   /* DirectSound: post a command to the DSP */
extern void sub_00018E60_gen(void);   /* projection builder */
extern void sub_00018E40_gen(void);   /* view x projection */
extern void sub_0014B510_gen(void);   /* minimap */
extern void sub_000DC090_gen(void);   /* FEng menus drawn in the race 2D pass */
extern void sub_000F8B80_gen(void);   /* FEng object draw */
extern void sub_000192C0_gen(void);   /* quad draw */
extern void sub_000C2A70_gen(void);   /* Options > Camera setup */
extern void sub_00016050_gen(void);   /* race render */
extern void sub_00016460_gen(void);   /* 2D render of race and front end */
extern void sub_000C1860_gen(void);   /* Menu Size row input */
extern void sub_0011BC20_gen(void);   /* model binding node unlink */
extern void sub_000AB510_gen(void);   /* MU_Main constructor */
extern void sub_0004C0E0_gen(void);   /* scenery: an object's size on a 640x480 screen */
extern void sub_000AAE80_gen(void);   /* MU_Main message handler */
extern void sub_000BD7E0_gen(void);   /* profile list state */
extern void sub_000BCD20_gen(void);   /* "load profile?" state */
extern void sub_001410D0_gen(void);   /* game step from the frame time */
extern void sub_00123280_gen(void);   /* read the time-stamp counter (low 32 bits) */
extern void sub_0004DBA0_gen(void);   /* seed the race's random numbers */
extern void sub_001235A0_gen(void);   /* draw a random number from a state (proof tool probe) */
extern void sub_001ED1F7_gen(void);   /* XInputGetState(handle, state), stdcall */

/* Lifted functions called from here (declared in recomp_funcs.h; named so that regen keeps their plain names):
 *   sub_000DD490 set object text      sub_000C1D30 show option row     sub_000C1E10 add row arrows
 *   sub_000DDDE0 find a sound         sub_000DDD60 play a sound
 *   sub_001E28B0 / sub_001E28D2 DirectSound lock / unlock     sub_001EA3BC DirectSound channel re-arm */

/* ---- guest addresses ------------------------------------------------------------------------------------------ */

#define FLOW_STATE      0x00283434u   /* 3 front end, 4 loading, 6 racing */
#define FLOW_FRONT_END  3u
#define FLOW_RACE       6u
#define MENU_SIZE       0x00295B00u   /* float, the Menu Size slider */
#define DUMMY_RETURN    0x000C0C83u   /* int3 padding: return address for calls made from here, and row-handler keys */

/* ---- small helpers -------------------------------------------------------------------------------------------- */

static float getf(uint32_t va) { float f; uint32_t w = MEM32(va); memcpy(&f, &w, 4); return f; }
static void setf(uint32_t va, float f) { uint32_t w; memcpy(&w, &f, 4); MEM32(va) = w; }
static int env_starts_with(const char *name, char c) { const char *v = getenv(name); return v && *v == c; }

/* Call a lifted function: push the arguments last to first, then a return address; the callee pops them for
 * stdcall/thiscall. Calls with `cdecl_args` > 0 are cdecl and the caller drops the arguments afterwards. */
static void guest_call(void (*fn)(void), uint32_t return_va, int cdecl_args, int nargs, const uint32_t *args)
{
    for (int i = nargs - 1; i >= 0; i--)
        PUSH32(esp, args[i]);
    PUSH32(esp, return_va);
    fn();
    esp += 4u * (uint32_t)cdecl_args;
}

recomp_func_t recomp_lookup_manual(uint32_t va);   /* below, with the option rows */

/* ---- XDK library functions (engine/src/xdk/xdk_hooks.h) ---------------------------------------------------------- */

static const XdkAddrs k_xdk = {
    .d3d_device_ptr = 0x001DE9E8u,
    .ac97_nabm_table = 0x001EB200u,
    .ds_lock = sub_001E28B0, .ds_unlock = sub_001E28D2, .ac97_rearm = sub_001EA3BC,
    .ac97_reset_va = 0x001EA5B2u,
    .ac97_ret_lock = 0x14, .ac97_ret_rearm = 0x67, .ac97_ret_unlock = 0x6F,
};

void sub_001B3640(void) { xdk_memmove_cdecl(); }                                /* CRT memmove */
void sub_001D0340(void) { xdk_d3d_fence(&k_xdk, sub_001D0340_gen); }
void sub_001D9BB0(void) { xdk_d3d_vblank(sub_001D9BB0_gen); }
void sub_001DA120(void) { xdk_d3d_pgraph(sub_001DA120_gen); }
void sub_001D950E(void) { xdk_d3d_dac_palette(sub_001D950E_gen); }
void sub_001E4CA1(void) { xdk_dsound_dsp_post(sub_001E4CA1_gen); }
void sub_001EA5B2(void) { xdk_ac97_reset(&k_xdk); }

/* D3D Swap (stdcall, flags; every present of the title, in races, menus, loads and movies): the frame ends before the
 * Swap writes its fence, and the next one is drawn for the Picture row's shape of this moment. */
void sub_001CF6C0(void)
{
    xdk_d3d_frame_end();
    sub_001CF6C0_gen();
}

/* ---- the game step, the title's clock and pads -------------------------------------------------------------------- */

/* The game step (cdecl, the frame time in seconds at [esp+4]). With NFSU1_STEP_LOCK the title gets a fixed frame
 * time instead of the measured one; without it the argument is left as it is. */
void sub_001410D0(void)
{
    float dt = MEMF(esp + 4), use = nfsu1_steplock_dt(dt);

    if (use != dt)
        MEMF(esp + 4) = use;
    sub_001410D0_gen();
    nfsu1_steplock_after_step();
}

/* The title's clock read. With NFSU1_STEP_CLOCK=1 (a proof tool, needs the lock) a race sees a clock that advances
 * with the steps instead of the wall clock. */
void sub_00123280(void)
{
    uint32_t from = MEM32(esp);
    nfsu1_steplock_probe(2, from, 0);
    sub_00123280_gen();
    eax = nfsu1_steplock_clock(eax, from);
}

/* NFSU1_PAD_STEPS: the script replaces what the title reads, on its own thread. Then the settings menu's pause press
 * (host.c), which the menu's input block does not hold back. */
void sub_001ED1F7(void)
{
    uint32_t state = MEM32(esp + 8);
    sub_001ED1F7_gen();
    if (eax == 0) {
        nfsu1_steplock_pad_state(state);
        nfsu1_r3_pad_state(state);
        nfsu1_pause_pad_state(state);
    }
}

/* NFSU1_PROBE: who draws the race's random numbers, from which thread (a proof tool). */
void sub_001235A0(void)
{
    if (MEM32(esp + 8) == 0x002503E8u) {
        uint32_t from = MEM32(esp + 12);
        if (from == 0x00077335u) {        /* sub_00077310 (framed): name its caller instead */
            static int said;
            uint32_t f = g_seh_ebp;
            from = MEM32(f + 4) | 0x40000000u;
            if (said < 4 && game_steplock_on()) {   /* the frame chain, a few times */
                int i;
                said++;
                fprintf(stderr, "[probe] sub_00077310 frames:");
                for (i = 0; i < 12 && f > 0x10000u && f < 0x84000000u; i++, f = MEM32(f))
                    fprintf(stderr, " %08x", MEM32(f + 4));
                fprintf(stderr, "\n");
            }
        }
        nfsu1_steplock_probe(1, MEM32(esp), from);
    }
    sub_001235A0_gen();
}

/* The race's random numbers (state [0x2503E8], drawn by sub_00123600/sub_00123620) are seeded here from the
 * time-stamp counter (+0x12345678, through sub_00123A70) and the seed goes into EA's record stream, so the grid and
 * the traffic differ in every run. Found by the NFSU1 60 Hz step-lock study. NFSU1_SEED=<hex> (a proof tool) seeds
 * it again with that value. */
void sub_0004DBA0(void)
{
    uint32_t seed, keep;

    sub_0004DBA0_gen();
    if (nfsu1_steplock_seed(&seed)) {
        const uint32_t args[2] = { seed, 0x002503E8u };
        keep = eax;
        guest_call(sub_00123A70, DUMMY_RETURN, 2, 2, args);
        eax = keep;
    }
}

/* ---- model binding node unlink -------------------------------------------------------------------------------- */
/* A node is 24 bytes: next, prev, name hash, solid, tables, count. Once, a race teardown met a node whose links
 * were fill bytes and wrote through them. A node whose links are not in guest RAM is cleared without unlinking;
 * links that are in RAM but disagree are logged and handled as usual. */

static int ram_pointer(uint32_t p)
{
    return !(p & 3) && ((p >= 0x00010000u && p < 0x04000000u) || (p >= 0x80000000u && p < 0x84000000u));
}

void sub_0011BC20(void)
{
    static int logged;
    uint32_t node = ecx, next, prev, from = MEM32(esp);

    if (!ram_pointer(node) || (!MEM32(node + 8) && !MEM32(node + 0xC))) {
        sub_0011BC20_gen();
        return;
    }
    next = MEM32(node);
    prev = MEM32(node + 4);
    if (ram_pointer(next) && ram_pointer(prev)) {
        if ((MEM32(prev) != node || MEM32(next + 4) != node) && logged++ < 32)
            fprintf(stderr, "[node] %08X: next %08X (prev %08X) prev %08X (next %08X), hash %08X solid %08X, "
                            "from %08X, state %u\n", node, next, MEM32(next + 4), prev, MEM32(prev),
                    MEM32(node + 8), MEM32(node + 0xC), from, MEM32(FLOW_STATE));
        ecx = node;
        sub_0011BC20_gen();
        return;
    }
    if (logged++ < 32)
        fprintf(stderr, "[node] %08X: next %08X prev %08X hash %08X solid %08X, from %08X, state %u: links outside "
                        "RAM, cleared without unlink\n", node, next, prev, MEM32(node + 8), MEM32(node + 0xC), from,
                MEM32(FLOW_STATE));
    MEM32(node + 8) = MEM32(node + 0xC) = MEM32(node + 0x10) = MEM32(node + 0x14) = 0;
    esp += 4;
}

/* ---- Hor+ widescreen, wide race HUD, menu size, garage camera ---------------------------------------------------- */
/* Hor+ keeps the vertical field of view and widens the horizontal one to the picture's shape (16:9, or the screen's
 * own with Picture = Screen; xbox_video_frame_aspect, the shape this frame is drawn for); the front end instead crops top and bottom. The race HUD is pushed
 * out to the picture's edges by moving whole objects (one anchor per object, so text moves as a unit); the pause and
 * result menus keep the stretched 4:3 look. "wide" below is the picture's width over the 4:3 width (4/3 at 16:9). Everything here
 * edits floats in matrices and quads only for the duration of a draw. */

static int s_race_2d;         /* inside the race frame's 2D pass, wide HUD on */
static int s_in_menu;         /* > 0 while the FEng menus of that pass are drawn */
static float s_object_shift; /* x shift of the HUD object being drawn, 0 outside */
enum { HUD_MAX_QUADS = 4096 }; /* a longer list is a damaged one */
static uint32_t s_view;     /* the view sub_00018E60 is building a projection for */

static float wide(void)
{
    return (float)(xbox_video_frame_aspect() * 0.75);
}

/* 1 / wide(), worked out in double: exactly 0.75f at 16:9, as before the shape became a choice */
static float narrow(void)
{
    return (float)(1.0 / (xbox_video_frame_aspect() * 0.75));
}

/* The picture's shape can change while the game runs (the Picture row), so only the switches are kept. */
static int hor_plus(void)
{
    static int allowed = -1;
    if (allowed < 0)
        allowed = xbox_video_widescreen() && !env_starts_with("NFSU1_HORPLUS", '0');
    return allowed && wide() > 1.0f;
}

static int wide_hud(void)
{
    static int allowed = -1;
    static double said;
    int on;
    if (allowed < 0)
        allowed = !env_starts_with("NFSU1_HUD_WIDE", '0');
    on = allowed && hor_plus();
    if (xbox_video_frame_aspect() != said) {            /* at start, and each time the Picture row changes the shape */
        said = xbox_video_frame_aspect();
        fprintf(stderr, "[hud] wide racing HUD %s, picture %.3f\n", on ? "on" : "off", said);
    }
    return on;
}

void sub_00018E60(void)
{
    s_view = MEM32(esp + 4);
    sub_00018E60_gen();
    s_view = 0;
}

/* Garage camera turn (degrees, NFSU1_FE_YAW, default 5), about the eye's y axis: rows 0 and 2 of the matrix. */
static void turn_garage_camera(uint32_t m)
{
    static float yaw;
    static int ready;
    if (!ready) {
        const char *v = getenv("NFSU1_FE_YAW");
        yaw = (v ? (float)atof(v) : 5.0f) * 3.14159265f / 180.0f;
        ready = 1;
    }
    if (yaw != 0.0f) {
        float c = cosf(yaw), s = sinf(yaw);
        for (int j = 0; j < 4; j++) {
            float r0 = getf(m + 4 * j), r2 = getf(m + 32 + 4 * j);
            setf(m + 4 * j, c * r0 + s * r2);
            setf(m + 32 + 4 * j, -s * r0 + c * r2);
        }
    }
}

/* thiscall: the view's matrix block, view matrix first, projection at +0x40 (its m00 at +0x40, m11 at +0x54). */
void sub_00018E40(void)
{
    uint32_t m = ecx, from = MEM32(esp);
    int front_end;

    if (from == 0x00016548 && s_race_2d)
        setf(m + 0x40, getf(m + 0x40) * narrow());
    if (!s_view || from != 0x0001902A) {
        sub_00018E40_gen();
        return;
    }
    front_end = MEM32(FLOW_STATE) == FLOW_FRONT_END;
    if (hor_plus()) {
        uint32_t target = MEM32(s_view + 0x58), w = target ? MEM32(target + 0x1C) : 0, h = target ? MEM32(target + 0x20) : 0;
        if (w && w * 3 == h * 4) {     /* 4:3 targets only; the 128x128 environment maps stay as they are */
            if (front_end)
                setf(m + 0x54, getf(m + 0x54) * wide());
            else
                setf(m + 0x40, getf(m + 0x40) * narrow());
        }
    }
    if (front_end && (MEM32(s_view + 4) == 1 || MEM32(s_view + 4) == 4))
        turn_garage_camera(m);
    ecx = m;
    sub_00018E40_gen();
}

/* Minimap: its centre x at +0x68 moves to the nearer screen edge during a race. */
void sub_0014B510(void)
{
    uint32_t obj = ecx, raw = MEM32(obj + 0x68);

    if (s_race_2d && MEM32(FLOW_STATE) == FLOW_RACE) {
        float x = getf(obj + 0x68), shift = nfsu1_hud_shift(x, (float)xbox_video_frame_aspect());
        if (shift != 0.0f)
            setf(obj + 0x68, x + shift);
    }
    ecx = obj;
    sub_0014B510_gen();
    MEM32(obj + 0x68) = raw;
}

/* FEng menus of the 2D pass (pause, rewards, results). They come through the same quad draw as the HUD. */
void sub_000DC090(void)
{
    s_in_menu++;
    sub_000DC090_gen();
    s_in_menu--;
}

/* Number of quads in an object's list (circular, the head word at +0x18); 0 also for a damaged list: a null link, or
 * no end. */
static int hud_quad_count(uint32_t object)
{
    uint32_t head = object + 0x18, node = MEM32(head);
    int count = 0;

    while (node != head) {
        if (!node || ++count > HUD_MAX_QUADS)
            return 0;
        node = MEM32(node);
    }
    return count;
}

/* One shift for the whole object, from the middle of all its quads, so that text moves as a unit. */
static float hud_object_shift(uint32_t object)
{
    int vertices = 4 * hud_quad_count(object);
    uint32_t node = MEM32(object + 0x18);
    float left, right;

    if (!vertices)
        return 0.0f;
    left = right = getf(node + 0x20);
    for (int v = 1; v < vertices; v++) {
        float x;
        if (v % 4 == 0)
            node = MEM32(node);
        x = getf(node + 0x20 + 16 * (uint32_t)(v % 4));
        if (x < left)
            left = x;
        else if (x > right)
            right = x;
    }
    return nfsu1_hud_shift((left + right) / 2.0f, (float)xbox_video_frame_aspect());
}

/* thiscall: one FEng object. Objects nest, each with its own shift. */
void sub_000F8B80(void)
{
    float outer = s_object_shift;
    int hud = s_race_2d && !s_in_menu && MEM32(FLOW_STATE) == FLOW_RACE;

    s_object_shift = hud ? hud_object_shift(ecx) : 0.0f;
    sub_000F8B80_gen();
    s_object_shift = outer;
}

/* Exchange the x words of a quad's four vertices with `words`. Raw words: a float copy could change a NaN. */
static void swap_quad_x(uint32_t quad, uint32_t words[4])
{
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t va = quad + 0x10 + 16 * i, old = MEM32(va);
        MEM32(va) = words[i];
        words[i] = old;
    }
}

/* One quad. Menus are spread from the middle to undo the projection's squeeze, HUD quads move with their object; the
 * quad has its own x again after the draw. */
void sub_000192C0(void)
{
    uint32_t quad = MEM32(esp + 4), words[4];

    if (!s_race_2d || (!s_in_menu && s_object_shift == 0.0f)) {
        sub_000192C0_gen();
        return;
    }
    for (uint32_t i = 0; i < 4; i++) {
        float x = getf(quad + 0x10 + 16 * i);
        x = s_in_menu ? 320.0f + (x - 320.0f) * wide() : x + s_object_shift;
        memcpy(&words[i], &x, 4);
    }
    swap_quad_x(quad, words);
    sub_000192C0_gen();
    swap_quad_x(quad, words);
}

/* 2D pass. The Menu Size slider (0.84 to 1.0) defaults to 0.92 in the game, which shrinks the picture; on a
 * Mac there is no overscan, so an untouched default is shown as 1.0. A value the player moved is left alone. */
static uint32_t s_slider_word;

void sub_00016460(void)
{
    int before = s_race_2d;
    uint32_t raw = MEM32(MENU_SIZE);
    float v = getf(MENU_SIZE);

    if (raw != s_slider_word && v > 0.919f && v < 0.921f)
        MEM32(MENU_SIZE) = 0x3F800000u;
    s_race_2d = wide_hud() && MEM32(FLOW_STATE) == FLOW_RACE;
    sub_00016460_gen();
    s_race_2d = before;
}

void sub_000C1860(void)
{
    sub_000C1860_gen();
    s_slider_word = MEM32(MENU_SIZE);
}

/* ---- Detail distance -------------------------------------------------------------------------------------------
 * The game picks a model by an object's size on a 640x480 screen, so at our resolutions its switches to the coarser
 * models (and, for the smallest scenery, to nothing) show as pops. Scenery: sub_0004C0E0 (cdecl: view, centre,
 * radius) returns that size; its only caller, the instance drawer sub_0004C1B0, compares it with each model's four
 * thresholds (+0x18 words) and takes the first model whose threshold it reaches. Cars: sub_001298F0 steps from the
 * car's finest allowed model while its size is under the .rdata table {120, 45, 20, 0} (0x2047F4); at 0x204804 the
 * same size under 18 takes the cheaper path. NFSU1_DETAIL_DISTANCE (1 = the original, 2, 4, 6, 8) multiplies the scenery
 * size and divides those car sizes, so finer models hold that many times as far. Drawing only: no game logic reads
 * either. */
#define CAR_LOD_TABLE 0x2047F4u
static const float k_car_lod[5] = {120.0f, 45.0f, 20.0f, 0.0f, 18.0f};
volatile float nfsu1_detail_distance = -1.0f;

static float detail_distance(void)
{
    static float applied = 1.0f;
    static int table_ok = -1;
    float k = nfsu1_detail_distance;

    if (k < 0.0f) {                                /* not set by the menu: the variable, else the original */
        k = nfsu1_detail_factor(getenv("NFSU1_DETAIL_DISTANCE"));
        nfsu1_detail_distance = k;
    }
    if (table_ok < 0) {
        table_ok = 1;
        for (int i = 0; i < 5; i++)
            table_ok &= getf(CAR_LOD_TABLE + 4u * (uint32_t)i) == k_car_lod[i];
        fprintf(stderr, "[detail] distance x%.0f%s%s\n", k, k == 1.0f ? " (original)" : "",
                table_ok ? "" : "; car table not as expected, cars keep the original distances");
    }
    if (table_ok && k != applied) {
        for (int i = 0; i < 5; i++)
            setf(CAR_LOD_TABLE + 4u * (uint32_t)i, k_car_lod[i] / k);
        applied = k;
    }
    return k;
}

void sub_0004C0E0(void)
{
    float k = detail_distance();
    sub_0004C0E0_gen();
    eax = (uint32_t)nfsu1_detail_size((int)eax, k);
}

/* ---- Options > Camera: extra rows ---------------------------------------------------------------------------- */
/* The game's options screens are one class; the chosen screen index is at [0x2BBB54] (1 = Camera). Camera shows
 * two rows. Ours are added after them as rows 3.., each with a handler that the dispatch at 0x000C281C finds
 * through recomp_lookup_manual(DUMMY_RETURN + i). The language files are packed, so our texts are copied into a
 * guest block of our own. */

enum { FIRST_ROW = 3, MSG_PAD_LEFT = 0x9120409E, MSG_PAD_RIGHT = 0xB5971BF1, MAX_ROWS = 5 };

static uint32_t guest_text(const char *s)
{
    static uint32_t block, used;
    static const char *keys[32];
    static uint32_t vas[32];
    static int n;
    size_t len = strlen(s) + 1;

    for (int i = 0; i < n; i++)
        if (!strcmp(keys[i], s))
            return vas[i];
    if (!block)
        block = xbox_ContiguousAlloc(0x400, 16);
    if (!block || used + len > 0x400 || n == 32)
        return 0;
    memcpy((void *)XBOX_PTR(block + used), s, len);
    keys[n] = s;
    vas[n] = block + used;
    used += (uint32_t)len;
    return vas[n++];
}

/* sub_000DD490(package, object name, text): cdecl */
static void set_text(uint32_t screen, const char *object, const char *text)
{
    uint32_t name = guest_text(object), value = guest_text(text);
    if (name && value) {
        const uint32_t args[3] = { MEM32(screen + 0xC), name, value };
        guest_call(sub_000DD490, DUMMY_RETURN, 3, 3, args);
    }
}

static void show_row(uint32_t screen, int row)
{
    static const char *const names[MAX_ROWS][2] = {
        { "OptionName_3", "OptionData_3" }, { "OptionName_4", "OptionData_4" }, { "OptionName_5", "OptionData_5" },
        { "OptionName_6", "OptionData_6" }, { "OptionName_7", "OptionData_7" },
    };
    set_text(screen, names[row][0], nfsu1_row_label(row));
    set_text(screen, names[row][1], nfsu1_row_text(row));
}

void sub_000C2A70(void)
{
    uint32_t screen = ecx;
    sub_000C2A70_gen();
    for (int i = 0; i < NFSU1_ROWS; i++) {
        uint32_t n = FIRST_ROW + i, a[3];
        a[0] = n; a[1] = 1; a[2] = 0;
        ecx = screen;
        guest_call(sub_000C1D30, 0x000C2A99, 0, 3, a);
        a[1] = 0;
        ecx = screen;
        guest_call(sub_000C1E10, 0x000C2AB3, 0, 2, a);
        MEM32(screen + 0x3C + 4 * (n - 1)) = DUMMY_RETURN + i;
        show_row(screen, i);
    }
}

/* Row handler: ecx = screen, [esp+4] = the FE message. Left and right step the value (wrapping). */
static void row_input(int row)
{
    uint32_t screen = ecx, msg = MEM32(esp + 4);

    if (msg == MSG_PAD_LEFT || msg == MSG_PAD_RIGHT) {
        uint32_t snd[3] = { msg, 0xA, 0xB }, play[2];
        nfsu1_row_step(row, msg == MSG_PAD_RIGHT ? 1 : -1);
        show_row(screen, row);
        guest_call(sub_000DDDE0, DUMMY_RETURN, 3, 3, snd);
        play[0] = MEM32(screen + 0xC);
        play[1] = eax;
        guest_call(sub_000DDD60, DUMMY_RETURN, 2, 2, play);
    }
    esp += 8;
}

static void row_input_0(void) { row_input(0); }
static void row_input_1(void) { row_input(1); }
static void row_input_2(void) { row_input(2); }
static void row_input_3(void) { row_input(3); }
static void row_input_4(void) { row_input(4); }

recomp_func_t recomp_lookup_manual(uint32_t va)
{
    static const recomp_func_t handlers[MAX_ROWS] = { row_input_0, row_input_1, row_input_2, row_input_3, row_input_4 };
    uint32_t i = va - DUMMY_RETURN;
    return i < (uint32_t)NFSU1_ROWS ? handlers[i] : (recomp_func_t)0;
}

/* Car reflections off: the six environment-map views (ids 10..15 at 0x2C5F20 + id * 0x60, enabled by the byte
 * at +8) are switched off for the render call only. */
void sub_00016050(void)
{
    uint8_t saved[6];
    if (nfsu1_reflections_on()) {
        sub_00016050_gen();
        return;
    }
    for (int i = 0; i < 6; i++) {
        uint32_t flag = 0x002C5F20u + (10 + i) * 0x60u + 8;
        saved[i] = MEM8(flag);
        MEM8(flag) = 0;
    }
    sub_00016050_gen();
    for (int i = 0; i < 6; i++)
        MEM8(0x002C5F20u + (10 + i) * 0x60u + 8) = saved[i];
}

/* ---- NFSU1_AUTOLOAD=1: load the newest profile at start (a tester's switch) -------------------------------------- */
/* The game asks: main menu, "load a profile?", the list, "load this one?". Each screen's message handler is answered
 * once, in that order. Every step moves the state on before it sends anything, because a message can run the next
 * screen's handler inside the call. */

#define LOGIN_PENDING   0x00286195u   /* byte, 1 while the login question is still open */

enum {
    MSG_TICK = 0xC98356BA, MSG_SHOWN = 0x35F8620B, MSG_LOAD_PROFILE = 0xFEDCBA03, MSG_DOWN = 0x911C0A4B,
    MSG_ACCEPT = 0x406415E3, MSG_YES = 0x12312300
};

static enum { AUTOLOAD_START, AUTOLOAD_MENU, AUTOLOAD_LIST, AUTOLOAD_QUESTION, AUTOLOAD_OVER } s_autoload;
static uint32_t s_autoload_menu;      /* the main menu screen to answer from */
static char s_autoload_save[32];

/* A message straight to a screen's handler; eax stays what the game's own call returned. */
static void send_message(void (*handler)(void), uint32_t screen, uint32_t msg)
{
    const uint32_t args[4] = { msg, 0, 0, 0 };
    uint32_t keep = eax;

    ecx = screen;
    guest_call(handler, DUMMY_RETURN, 0, 4, args);
    eax = keep;
}

/* Main menu constructor. With the question open it would ask by itself, so it is built as if that were settled. */
void sub_000AB510(void)
{
    uint32_t screen = ecx;
    int saves = 0;

    if (s_autoload == AUTOLOAD_START && MEM8(LOGIN_PENDING) == 1) {
        s_autoload = AUTOLOAD_OVER;
        if (env_starts_with("NFSU1_AUTOLOAD", '1')) {
            saves = nfsu1_newest_save(s_autoload_save, sizeof s_autoload_save);
            if (saves > 0)
                fprintf(stderr, "[autoload] saves on disk: %d, will load \"%s\"\n", saves, s_autoload_save);
            else
                fprintf(stderr, "[autoload] no save on disk, the game starts as usual\n");
        }
    }
    if (saves <= 0) {
        sub_000AB510_gen();
        return;
    }
    MEM8(LOGIN_PENDING) = 0;
    sub_000AB510_gen();
    MEM8(LOGIN_PENDING) = 1;
    s_autoload_menu = screen;
    s_autoload = AUTOLOAD_MENU;
}

/* Main menu messages */
void sub_000AAE80(void)
{
    uint32_t screen = ecx, msg = MEM32(esp + 4);

    sub_000AAE80_gen();
    if (s_autoload == AUTOLOAD_MENU && screen == s_autoload_menu && (msg == MSG_SHOWN || msg == MSG_TICK)) {
        s_autoload = AUTOLOAD_LIST;
        send_message(sub_000AAE80_gen, screen, MSG_LOAD_PROFILE);
    }
}

/* Pick the newest save (else the first entry, which is the highlighted one) and accept it. */
static void autoload_pick(uint32_t screen)
{
    uint32_t list = MEM32(screen + 0xA8), size, count, entries, pick = 0;

    s_autoload = AUTOLOAD_OVER;
    if (!list)
        return;
    size = MEM32(list);
    count = MEM32(list + 8);
    entries = MEM32(list + 0xC);
    if (!size || !count || !entries)
        return;
    while (pick < count &&
           strncasecmp((const char *)XBOX_PTR(entries + pick * size), s_autoload_save, sizeof s_autoload_save - 1) != 0)
        pick++;
    if (pick == count)
        pick = 0;
    fprintf(stderr, "[autoload] choosing profile %u of the %u in the list\n", pick + 1, count);
    for (uint32_t i = 0; i < pick; i++)
        send_message(sub_000BD7E0_gen, screen, MSG_DOWN);
    s_autoload = AUTOLOAD_QUESTION;
    send_message(sub_000BD7E0_gen, screen, MSG_ACCEPT);
}

/* Profile list messages. The byte at +0x44 is set while the screen is being entered, +0x3C is its present handler. */
void sub_000BD7E0(void)
{
    uint32_t screen = ecx;
    int ready = MEM32(esp + 4) == MSG_TICK && MEM8(screen + 0x44) == 0;

    sub_000BD7E0_gen();
    if (ready && s_autoload == AUTOLOAD_LIST && MEM8(LOGIN_PENDING) == 1 && MEM32(screen + 0x3C) == 0x000BD7E0u)
        autoload_pick(screen);
}

/* "Load this profile?" messages: the tick that would open the question becomes its answer. */
void sub_000BCD20(void)
{
    if (s_autoload == AUTOLOAD_QUESTION && MEM32(esp + 4) == MSG_TICK && MEM8(ecx + 0x44) != 0 &&
        MEM8(LOGIN_PENDING) == 1) {
        s_autoload = AUTOLOAD_OVER;
        MEM8(ecx + 0x44) = 0;
        MEM32(esp + 4) = MSG_YES;
        fprintf(stderr, "[autoload] answered yes, the game reads the save now\n");
    }
    sub_000BCD20_gen();
}
