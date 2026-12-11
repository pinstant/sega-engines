// input.c - libpin input helpers (keyboard state, edges, quit requests).
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The Pinstant SDK authors

#include <string.h>
#include <pinstant/pin.h>

static uint8_t held[32], down_edge[32], up_edge[32];
static int quit, paused, suspending, save_edge, local_quit;
static uint32_t pad_held[PIN_PAD_SLOTS], pad_down[PIN_PAD_SLOTS], pad_up[PIN_PAD_SLOTS];
static int16_t pad_ax[PIN_PAD_SLOTS][PIN_PAD_AXES];
static uint8_t pad_on[PIN_PAD_SLOTS];
void (*pin_input_event_hook)(const struct pin_event *ev);

/* overlay-tab events kept for pin_overlay_next() (pin_engine.h) */
static struct pin_event ovq[16];
static unsigned ovq_head, ovq_tail;

static inline void setbit(uint8_t *m, int u, int v)
{
    if (v) m[u >> 3] |= (uint8_t)(1u << (u & 7));
    else m[u >> 3] &= (uint8_t)~(1u << (u & 7));
}
static inline int getbit(const uint8_t *m, int u) { return (m[u >> 3] >> (u & 7)) & 1; }

static void apply(const struct pin_event *e)
{
    switch (e->type) {
    case PIN_EV_KEY_DOWN:
        if (e->code < 256) {
            if (!getbit(held, e->code)) setbit(down_edge, e->code, 1);
            setbit(held, e->code, 1);
        }
        break;
    case PIN_EV_KEY_UP:
        if (e->code < 256) {
            if (getbit(held, e->code)) setbit(up_edge, e->code, 1);
            setbit(held, e->code, 0);
        }
        break;
    case PIN_EV_QUIT_REQUEST:
        save_edge = 1;                      // pin_lifecycle.h: one save path for quit and suspend
        quit = 1;
        break;
    case PIN_EV_CARD_REMOVED:
        quit = 1;
        break;
    case PIN_EV_SUSPENDING:
        save_edge = 1;
        suspending = 1;
        break;
    case PIN_EV_PAUSED:
        paused = 1;
        memset(held, 0, sizeof held);       // keys released while the overlay had input
        memset(pad_held, 0, sizeof pad_held);
        break;
    case PIN_EV_RESUMED:
        paused = 0;
        suspending = 0;
        break;
    case PIN_EV_PAD_BUTTON:
        if (e->device >= 1 && e->device <= PIN_PAD_SLOTS && e->code < 32) {
            int sl = e->device - 1;
            uint32_t bit = 1u << e->code;
            pad_on[sl] = 1;
            if (e->value) { if (!(pad_held[sl] & bit)) pad_down[sl] |= bit; pad_held[sl] |= bit; }
            else { if (pad_held[sl] & bit) pad_up[sl] |= bit; pad_held[sl] &= ~bit; }
        }
        break;
    case PIN_EV_PAD_AXIS:
        if (e->device >= 1 && e->device <= PIN_PAD_SLOTS && e->code < PIN_PAD_AXES) {
            pad_on[e->device - 1] = 1;
            pad_ax[e->device - 1][e->code] = (int16_t)e->value;
        }
        break;
    case PIN_EV_DEVICE_ADDED:
    case PIN_EV_DEVICE_REMOVED:
        if (e->device >= 1 && e->device <= PIN_PAD_SLOTS && e->code) {
            int sl = e->device - 1;
            pad_on[sl] = e->type == PIN_EV_DEVICE_ADDED;
            if (!pad_on[sl]) { pad_held[sl] = 0; memset(pad_ax[sl], 0, sizeof pad_ax[sl]); }
        }
        break;
    case PIN_EV_OVERLAY_ACTIVATE:
    case PIN_EV_OVERLAY_CHANGE:
        if (ovq_tail - ovq_head < 16) ovq[ovq_tail++ & 15] = *e;
        break;
    }
}

int pin_input_poll(struct pin_event *ev)
{
    if (__pin_abi->event_poll(ev, 1) <= 0) return 0;
    apply(ev);
    if (ev->type == PIN_EV_OVERLAY_ACTIVATE || ev->type == PIN_EV_OVERLAY_CHANGE)
        if (ovq_tail != ovq_head) ovq_tail--;   /* the caller has it; do not report it twice */
    return 1;
}

int pin_overlay_next(struct pin_event *ev)
{
    if (ovq_head == ovq_tail) return 0;
    *ev = ovq[ovq_head++ & 15];
    return 1;
}

void pin_input_update(void)
{
    struct pin_event ev[32];
    memset(down_edge, 0, sizeof down_edge);
    memset(up_edge, 0, sizeof up_edge);
    memset(pad_down, 0, sizeof pad_down);
    memset(pad_up, 0, sizeof pad_up);
    save_edge = 0;
    if (local_quit == 1) { local_quit = 2; quit = 1; save_edge = 1; }   // pin_request_quit on a pre-rc9 kernel
    pin_yield();
    for (;;) {
        int n = __pin_abi->event_poll(ev, 32);
        if (n <= 0) break;
        for (int i = 0; i < n; i++) {
            apply(&ev[i]);
            if (pin_input_event_hook) pin_input_event_hook(&ev[i]);
        }
        if (n < 32) break;
    }
}

int pin_key_down(int u)     { return u >= 0 && u < 256 && getbit(held, u); }
int pin_key_pressed(int u)  { return u >= 0 && u < 256 && getbit(down_edge, u); }
int pin_key_released(int u) { return u >= 0 && u < 256 && getbit(up_edge, u); }
int pin_quit_requested(void) { return quit; }
int pin_save_requested(void) { return save_edge; }
int pin_suspending(void) { return suspending; }
void __pin_input_local_quit(void) { if (!local_quit) local_quit = 1; }   // lifecycle.c: seen at the next pin_input_update
int pin_paused(void) { return paused; }

int pin_key_to_ascii(int u, int shift)
{
    static const char lo[] = "1234567890\n\x1b\b\t -=[]\\#;'`,./";
    static const char hi[] = "!@#$%^&*()\n\x1b\b\t _+{}|~:\"~<>?";
    if (u >= PIN_KEY_A && u <= PIN_KEY_Z) return (shift ? 'A' : 'a') + (u - PIN_KEY_A);
    if (u >= PIN_KEY_1 && u <= PIN_KEY_SLASH) return (shift ? hi : lo)[u - PIN_KEY_1];
    if (u == PIN_KEY_KP_ENTER) return '\n';
    return 0;
}

static int pad_ok(int sl) { return sl >= 0 && sl < PIN_PAD_SLOTS; }
int pin_pad_connected(int sl) { return pad_ok(sl) && pad_on[sl]; }
int pin_pad_down(int sl, int b) { return pad_ok(sl) && b >= 0 && b < 32 && (pad_held[sl] >> b & 1); }
int pin_pad_pressed(int sl, int b) { return pad_ok(sl) && b >= 0 && b < 32 && (pad_down[sl] >> b & 1); }
int pin_pad_released(int sl, int b) { return pad_ok(sl) && b >= 0 && b < 32 && (pad_up[sl] >> b & 1); }
int pin_pad_axis(int sl, int a) { return pad_ok(sl) && a >= 0 && a < PIN_PAD_AXES ? pad_ax[sl][a] : 0; }
int pin_pad_get(int sl, struct pin_pad_state *out)
{
    if (!PIN_ABI_HAS(__pin_abi, input_pad)) return PIN_E_NOSYS;
    return __pin_abi->input_pad((uint32_t)sl, out);
}
int pin_input_last_device(int *pad_kind)
{
    if (!PIN_ABI_HAS(__pin_abi, input_last_device)) return PIN_E_NOSYS;
    int32_t k = 0;
    int r = __pin_abi->input_last_device(&k);
    if (pad_kind) *pad_kind = (int)k;
    return r;
}
