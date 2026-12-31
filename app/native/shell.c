// Wayland glue: layer-shell overlays and plain windows with shared-memory buffers, plus input.
//
// No drawing and no policy here. Blood owns the pixels and decides; this file moves them to the
// compositor and queues what happens. Everything runs on the thread that calls it.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <wayland-client.h>

#include "protocols/cursor-shape-v1-client-protocol.h"
#include "protocols/fractional-scale-v1-client-protocol.h"
#include "protocols/viewporter-client-protocol.h"
#include "protocols/wlr-layer-shell-unstable-v1-client-protocol.h"
#include "protocols/xdg-output-unstable-v1-client-protocol.h"
#include "protocols/xdg-shell-client-protocol.h"

enum { MAX_SURFACES = 8, MAX_OUTPUTS = 8, BUFFERS = 3, QUEUE = 256 };

// Keep in step with `EventKind` in shell.blood.
enum {
    EV_CONFIGURE = 1, // a, b: logical size
    EV_FRAME = 2,     // the last present is on screen
    EV_MOTION = 3,    // x, y: surface-local
    EV_PRESS = 4,     // a: button code
    EV_RELEASE = 5,
    EV_LEAVE = 6,
    EV_KEY = 7,       // a: evdev key code
    EV_CLOSE = 8,
    EV_SCALE = 9,     // a: scale x 120
    EV_SCROLL = 10,   // y: distance
    EV_OUTPUTS = 11,
};

struct event {
    uint32_t kind, surface;
    float x, y;
    int32_t a, b;
};

struct buffer {
    struct wl_buffer *wl;
    uint32_t *px;
    size_t len;
    int w, h;
    bool busy;
};

struct surface {
    bool used, configured;
    struct wl_surface *wl;
    struct zwlr_layer_surface_v1 *layer;
    struct xdg_surface *xdg;
    struct xdg_toplevel *top;
    struct wp_viewport *view;
    struct wp_fractional_scale_v1 *frac;
    struct wl_callback *frame;
    struct buffer buf[BUFFERS];
    int w, h, inset;
};

struct output {
    struct wl_output *wl;
    struct zxdg_output_v1 *xdg;
    uint32_t global;
    int32_t x, y, w, h;
    char name[64];
};

static struct {
    struct wl_display *dpy;
    struct wl_registry *reg;
    struct wl_compositor *comp;
    struct wl_shm *shm;
    struct wl_seat *seat;
    struct wl_pointer *ptr;
    struct wl_keyboard *kbd;
    struct zwlr_layer_shell_v1 *layers;
    struct xdg_wm_base *wm;
    struct wp_viewporter *viewer;
    struct wp_fractional_scale_manager_v1 *fracs;
    struct wp_cursor_shape_manager_v1 *shapes;
    struct wp_cursor_shape_device_v1 *shape;
    struct zxdg_output_manager_v1 *xouts;
    struct output out[MAX_OUTPUTS];
    int outs;
    struct surface s[MAX_SURFACES];
    int over, focus;
    uint32_t enter_serial, press_serial;
    struct event q[QUEUE];
    unsigned head, tail;
} g = {.over = -1, .focus = -1};

static void push(uint32_t kind, int surface, float x, float y, int32_t a, int32_t b) {
    if (g.tail - g.head == QUEUE) {
        return; // full: the caller is not draining; dropping input is the safe choice
    }
    // Only the latest motion matters.
    if (kind == EV_MOTION && g.tail != g.head) {
        struct event *last = &g.q[(g.tail - 1) % QUEUE];
        if (last->kind == EV_MOTION && last->surface == (uint32_t)surface) {
            last->x = x;
            last->y = y;
            return;
        }
    }
    g.q[g.tail++ % QUEUE] = (struct event){kind, (uint32_t)surface, x, y, a, b};
}

static int find(struct wl_surface *wl) {
    for (int i = 0; wl && i < MAX_SURFACES; i++) {
        if (g.s[i].used && g.s[i].wl == wl) return i;
    }
    return -1;
}

static struct surface *get(int id) {
    return id >= 0 && id < MAX_SURFACES && g.s[id].used ? &g.s[id] : NULL;
}

// --- Buffers ---

static void buffer_release(void *data, struct wl_buffer *wl) {
    (void)wl;
    ((struct buffer *)data)->busy = false;
}
static const struct wl_buffer_listener buffer_listener = {buffer_release};

static void buffer_free(struct buffer *b) {
    if (b->wl) wl_buffer_destroy(b->wl);
    if (b->px) munmap(b->px, b->len);
    *b = (struct buffer){0};
}

static struct buffer *buffer_for(struct surface *s, int w, int h) {
    for (int i = 0; i < BUFFERS; i++) {
        struct buffer *b = &s->buf[i];
        if (b->busy) continue;
        if (b->wl && b->w == w && b->h == h) return b;
        buffer_free(b);
        size_t len = (size_t)w * (size_t)h * 4;
        int fd = memfd_create("oihar", MFD_CLOEXEC);
        if (fd < 0) return NULL;
        void *px = MAP_FAILED;
        if (ftruncate(fd, (off_t)len) == 0) px = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (px == MAP_FAILED) {
            close(fd);
            return NULL;
        }
        struct wl_shm_pool *pool = wl_shm_create_pool(g.shm, fd, (int32_t)len);
        b->wl = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
        wl_shm_pool_destroy(pool);
        close(fd);
        wl_buffer_add_listener(b->wl, &buffer_listener, b);
        b->px = px;
        b->len = len;
        b->w = w;
        b->h = h;
        return b;
    }
    return NULL;
}

// --- Surface events ---

static void frame_done(void *data, struct wl_callback *cb, uint32_t time) {
    (void)time;
    struct surface *s = data;
    wl_callback_destroy(cb);
    s->frame = NULL;
    push(EV_FRAME, (int)(s - g.s), 0, 0, 0, 0);
}
static const struct wl_callback_listener frame_listener = {frame_done};

static void layer_configure(void *data, struct zwlr_layer_surface_v1 *l, uint32_t serial, uint32_t w, uint32_t h) {
    struct surface *s = data;
    zwlr_layer_surface_v1_ack_configure(l, serial);
    s->configured = true;
    push(EV_CONFIGURE, (int)(s - g.s), 0, 0, w ? (int)w : s->w, h ? (int)h : s->h);
}
static void layer_closed(void *data, struct zwlr_layer_surface_v1 *l) {
    (void)l;
    push(EV_CLOSE, (int)((struct surface *)data - g.s), 0, 0, 0, 0);
}
static const struct zwlr_layer_surface_v1_listener layer_listener = {layer_configure, layer_closed};

static void xdg_configure(void *data, struct xdg_surface *x, uint32_t serial) {
    struct surface *s = data;
    xdg_surface_ack_configure(x, serial);
    s->configured = true;
    push(EV_CONFIGURE, (int)(s - g.s), 0, 0, s->w, s->h);
}
static const struct xdg_surface_listener xdg_listener = {xdg_configure};

// The windows have a fixed size, so the size that the compositor suggests is ignored.
static void top_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) {
    (void)d, (void)t, (void)w, (void)h, (void)st;
}
static void top_close(void *data, struct xdg_toplevel *t) {
    (void)t;
    push(EV_CLOSE, (int)((struct surface *)data - g.s), 0, 0, 0, 0);
}
static void top_bounds(void *d, struct xdg_toplevel *t, int32_t w, int32_t h) { (void)d, (void)t, (void)w, (void)h; }
static void top_caps(void *d, struct xdg_toplevel *t, struct wl_array *c) { (void)d, (void)t, (void)c; }
static const struct xdg_toplevel_listener top_listener = {top_configure, top_close, top_bounds, top_caps};

static void frac_scale(void *data, struct wp_fractional_scale_v1 *f, uint32_t scale) {
    (void)f;
    push(EV_SCALE, (int)((struct surface *)data - g.s), 0, 0, (int32_t)scale, 0);
}
static const struct wp_fractional_scale_v1_listener frac_listener = {frac_scale};

static void wm_ping(void *d, struct xdg_wm_base *wm, uint32_t serial) {
    (void)d;
    xdg_wm_base_pong(wm, serial);
}
static const struct xdg_wm_base_listener wm_listener = {wm_ping};

// --- Input ---

static void ptr_enter(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *wl, wl_fixed_t x, wl_fixed_t y) {
    (void)d, (void)p;
    g.over = find(wl);
    g.enter_serial = serial;
    if (g.shape) wp_cursor_shape_device_v1_set_shape(g.shape, serial, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
    if (g.over >= 0) push(EV_MOTION, g.over, (float)wl_fixed_to_double(x), (float)wl_fixed_to_double(y), 0, 0);
}
static void ptr_leave(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *wl) {
    (void)d, (void)p, (void)serial;
    int id = find(wl);
    if (id >= 0) push(EV_LEAVE, id, 0, 0, 0, 0);
    g.over = -1;
}
static void ptr_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y) {
    (void)d, (void)p, (void)t;
    if (g.over >= 0) push(EV_MOTION, g.over, (float)wl_fixed_to_double(x), (float)wl_fixed_to_double(y), 0, 0);
}
static void ptr_button(void *d, struct wl_pointer *p, uint32_t serial, uint32_t t, uint32_t button, uint32_t state) {
    (void)d, (void)p, (void)t;
    if (state == WL_POINTER_BUTTON_STATE_PRESSED) g.press_serial = serial;
    if (g.over >= 0) push(state == WL_POINTER_BUTTON_STATE_PRESSED ? EV_PRESS : EV_RELEASE, g.over, 0, 0, (int32_t)button, 0);
}
static void ptr_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t axis, wl_fixed_t v) {
    (void)d, (void)p, (void)t;
    if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL && g.over >= 0) push(EV_SCROLL, g.over, 0, (float)wl_fixed_to_double(v), 0, 0);
}
static void ptr_frame(void *d, struct wl_pointer *p) { (void)d, (void)p; }
static void ptr_source(void *d, struct wl_pointer *p, uint32_t s) { (void)d, (void)p, (void)s; }
static void ptr_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) { (void)d, (void)p, (void)t, (void)a; }
static void ptr_discrete(void *d, struct wl_pointer *p, uint32_t a, int32_t v) { (void)d, (void)p, (void)a, (void)v; }
static const struct wl_pointer_listener ptr_listener = {
    .enter = ptr_enter, .leave = ptr_leave, .motion = ptr_motion, .button = ptr_button, .axis = ptr_axis,
    .frame = ptr_frame, .axis_source = ptr_source, .axis_stop = ptr_stop, .axis_discrete = ptr_discrete,
};

static void key_map(void *d, struct wl_keyboard *k, uint32_t f, int32_t fd, uint32_t n) {
    (void)d, (void)k, (void)f, (void)n;
    close(fd); // only layout-independent keys are used
}
static void key_enter(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *wl, struct wl_array *keys) {
    (void)d, (void)k, (void)s, (void)keys;
    g.focus = find(wl);
}
static void key_leave(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *wl) {
    (void)d, (void)k, (void)s, (void)wl;
    g.focus = -1;
}
static uint32_t held_mods;
static void key_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t, uint32_t key, uint32_t state) {
    (void)d, (void)k, (void)s, (void)t;
    if (state == WL_KEYBOARD_KEY_STATE_PRESSED && g.focus >= 0) push(EV_KEY, g.focus, 0, 0, (int32_t)key, (int32_t)held_mods);
}
static void key_mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t down, uint32_t latched, uint32_t locked, uint32_t group) {
    (void)d, (void)k, (void)s, (void)latched, (void)locked, (void)group;
    held_mods = down; // bit 0 is Shift in every usual keymap
}
static void key_repeat(void *d, struct wl_keyboard *k, int32_t rate, int32_t delay) { (void)d, (void)k, (void)rate, (void)delay; }
static const struct wl_keyboard_listener key_listener = {key_map, key_enter, key_leave, key_key, key_mods, key_repeat};

static void seat_caps(void *d, struct wl_seat *seat, uint32_t caps) {
    (void)d;
    bool pointer = caps & WL_SEAT_CAPABILITY_POINTER, keyboard = caps & WL_SEAT_CAPABILITY_KEYBOARD;
    if (pointer && !g.ptr) {
        g.ptr = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(g.ptr, &ptr_listener, NULL);
        if (g.shapes) g.shape = wp_cursor_shape_manager_v1_get_pointer(g.shapes, g.ptr);
    } else if (!pointer && g.ptr) {
        if (g.shape) wp_cursor_shape_device_v1_destroy(g.shape);
        wl_pointer_release(g.ptr);
        g.ptr = NULL;
        g.shape = NULL;
        g.over = -1;
    }
    if (keyboard && !g.kbd) {
        g.kbd = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(g.kbd, &key_listener, NULL);
    } else if (!keyboard && g.kbd) {
        wl_keyboard_release(g.kbd);
        g.kbd = NULL;
        g.focus = -1;
    }
}
static void seat_name(void *d, struct wl_seat *s, const char *n) { (void)d, (void)s, (void)n; }
static const struct wl_seat_listener seat_listener = {seat_caps, seat_name};

// --- Outputs ---

static void xout_pos(void *data, struct zxdg_output_v1 *x, int32_t px, int32_t py) {
    (void)x;
    struct output *o = data;
    o->x = px;
    o->y = py;
}
static void xout_size(void *data, struct zxdg_output_v1 *x, int32_t w, int32_t h) {
    (void)x;
    struct output *o = data;
    o->w = w;
    o->h = h;
    push(EV_OUTPUTS, 0, 0, 0, 0, 0);
}
static void xout_done(void *d, struct zxdg_output_v1 *x) { (void)d, (void)x; }
static void xout_name(void *data, struct zxdg_output_v1 *x, const char *name) {
    (void)x;
    strncpy(((struct output *)data)->name, name, sizeof ((struct output *)0)->name - 1);
}
static void xout_desc(void *d, struct zxdg_output_v1 *x, const char *t) { (void)d, (void)x, (void)t; }
static const struct zxdg_output_v1_listener xout_listener = {xout_pos, xout_size, xout_done, xout_name, xout_desc};

static void output_attach(struct output *o) {
    if (!g.xouts || o->xdg) return;
    o->xdg = zxdg_output_manager_v1_get_xdg_output(g.xouts, o->wl);
    zxdg_output_v1_add_listener(o->xdg, &xout_listener, o);
}

// --- Registry ---

static void reg_add(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
    (void)d;
#define BIND(field, type, max) \
    if (!strcmp(iface, type##_interface.name)) g.field = wl_registry_bind(r, name, &type##_interface, v < (max) ? v : (max))
    BIND(comp, wl_compositor, 4);
    BIND(shm, wl_shm, 1);
    BIND(layers, zwlr_layer_shell_v1, 4);
    BIND(viewer, wp_viewporter, 1);
    BIND(fracs, wp_fractional_scale_manager_v1, 1);
    BIND(shapes, wp_cursor_shape_manager_v1, 1);
    BIND(xouts, zxdg_output_manager_v1, 3);
    if (!strcmp(iface, xdg_wm_base_interface.name)) {
        g.wm = wl_registry_bind(r, name, &xdg_wm_base_interface, v < 5 ? v : 5);
        xdg_wm_base_add_listener(g.wm, &wm_listener, NULL);
    }
    if (!strcmp(iface, wl_seat_interface.name) && !g.seat) {
        g.seat = wl_registry_bind(r, name, &wl_seat_interface, v < 5 ? v : 5);
        wl_seat_add_listener(g.seat, &seat_listener, NULL);
    }
    if (!strcmp(iface, wl_output_interface.name)) {
        for (int i = 0; i < MAX_OUTPUTS; i++) {
            struct output *o = &g.out[i];
            if (o->wl) continue;
            *o = (struct output){.global = name};
            o->wl = wl_registry_bind(r, name, &wl_output_interface, v < 3 ? v : 3);
            output_attach(o);
            break;
        }
    }
#undef BIND
}
static void reg_del(void *d, struct wl_registry *r, uint32_t name) {
    (void)d, (void)r;
    for (int i = 0; i < MAX_OUTPUTS; i++) {
        struct output *o = &g.out[i];
        if (!o->wl || o->global != name) continue;
        if (o->xdg) zxdg_output_v1_destroy(o->xdg);
        wl_output_release(o->wl);
        *o = (struct output){0};
        push(EV_OUTPUTS, 0, 0, 0, 0, 0);
    }
}
static const struct wl_registry_listener reg_listener = {reg_add, reg_del};

// --- Interface for Blood ---

// 0 when ready, or: -1 no display, -2 the compositor lacks something essential.
int oh_ui_open(void) {
    if (g.dpy) return 0;
    g.dpy = wl_display_connect(NULL);
    if (!g.dpy) return -1;
    g.reg = wl_display_get_registry(g.dpy);
    wl_registry_add_listener(g.reg, &reg_listener, NULL);
    wl_display_roundtrip(g.dpy);
    for (int i = 0; i < MAX_OUTPUTS; i++) {
        if (g.out[i].wl) output_attach(&g.out[i]);
    }
    wl_display_roundtrip(g.dpy);
    if (g.ptr && g.shapes && !g.shape) g.shape = wp_cursor_shape_manager_v1_get_pointer(g.shapes, g.ptr);
    return g.comp && g.shm && g.wm && g.layers && g.viewer ? 0 : -2;
}

// Slot i of the outputs: fills rect with x, y, w, h and name with a NUL-terminated name.
bool oh_ui_output(int i, int32_t *rect, size_t n, char *name, size_t cap) {
    if (i < 0 || i >= MAX_OUTPUTS || !g.out[i].wl || g.out[i].w <= 0 || n < 4 || cap < sizeof g.out[i].name) return false;
    rect[0] = g.out[i].x;
    rect[1] = g.out[i].y;
    rect[2] = g.out[i].w;
    rect[3] = g.out[i].h;
    memcpy(name, g.out[i].name, sizeof g.out[i].name);
    return true;
}

static int surface_new(int w, int h) {
    for (int i = 0; i < MAX_SURFACES; i++) {
        struct surface *s = &g.s[i];
        if (s->used) continue;
        *s = (struct surface){.used = true, .w = w, .h = h};
        s->wl = wl_compositor_create_surface(g.comp);
        s->view = wp_viewporter_get_viewport(g.viewer, s->wl);
        if (g.fracs) {
            s->frac = wp_fractional_scale_manager_v1_get_fractional_scale(g.fracs, s->wl);
            wp_fractional_scale_v1_add_listener(s->frac, &frac_listener, s);
        }
        return i;
    }
    return -1;
}

// An overlay at (x, y) of an output (-1: the compositor picks). `keys` lets a click focus it.
int oh_ui_overlay(int output, int w, int h, int x, int y, bool keys) {
    int id = surface_new(w, h);
    if (id < 0) return -1;
    struct surface *s = &g.s[id];
    struct wl_output *o = output >= 0 && output < MAX_OUTPUTS ? g.out[output].wl : NULL;
    s->layer = zwlr_layer_shell_v1_get_layer_surface(g.layers, s->wl, o, ZWLR_LAYER_SHELL_V1_LAYER_TOP, "oihar");
    zwlr_layer_surface_v1_add_listener(s->layer, &layer_listener, s);
    zwlr_layer_surface_v1_set_size(s->layer, (uint32_t)w, (uint32_t)h);
    zwlr_layer_surface_v1_set_anchor(s->layer, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
    zwlr_layer_surface_v1_set_exclusive_zone(s->layer, -1);
    zwlr_layer_surface_v1_set_margin(s->layer, y, 0, 0, x);
    if (keys && zwlr_layer_surface_v1_get_version(s->layer) >= 4) {
        zwlr_layer_surface_v1_set_keyboard_interactivity(s->layer, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND);
    }
    wl_surface_commit(s->wl);
    return id;
}

// A normal window of fixed size. `inset` is the transparent border that holds its shadow.
int oh_ui_window(int w, int h, int inset, const char *title) {
    int id = surface_new(w, h);
    if (id < 0) return -1;
    struct surface *s = &g.s[id];
    s->inset = inset;
    s->xdg = xdg_wm_base_get_xdg_surface(g.wm, s->wl);
    xdg_surface_add_listener(s->xdg, &xdg_listener, s);
    s->top = xdg_surface_get_toplevel(s->xdg);
    xdg_toplevel_add_listener(s->top, &top_listener, s);
    xdg_toplevel_set_title(s->top, title);
    xdg_toplevel_set_app_id(s->top, "io.github.digiogithub.Oihar");
    xdg_surface_set_window_geometry(s->xdg, inset, inset, w - 2 * inset, h - 2 * inset);
    xdg_toplevel_set_min_size(s->top, w - 2 * inset, h - 2 * inset);
    xdg_toplevel_set_max_size(s->top, w - 2 * inset, h - 2 * inset);
    wl_surface_commit(s->wl);
    return id;
}

// Moves an overlay. Takes effect with the next present.
void oh_ui_place(int id, int x, int y) {
    struct surface *s = get(id);
    if (s && s->layer) zwlr_layer_surface_v1_set_margin(s->layer, y, 0, 0, x);
}

// Changes the logical size of an overlay. A configure event answers.
void oh_ui_resize(int id, int w, int h) {
    struct surface *s = get(id);
    if (!s || !s->layer) return;
    s->w = w;
    s->h = h;
    zwlr_layer_surface_v1_set_size(s->layer, (uint32_t)w, (uint32_t)h);
    wl_surface_commit(s->wl);
}

// Lets the compositor drag a window, following the button that is held now.
void oh_ui_drag_window(int id) {
    struct surface *s = get(id);
    if (s && s->top) xdg_toplevel_move(s->top, g.seat, g.press_serial);
}

// The part that receives the pointer, as x, y, w, h quadruples. The rest lets clicks through.
void oh_ui_input(int id, const int32_t *r, size_t n) {
    struct surface *s = get(id);
    if (!s) return;
    struct wl_region *region = wl_compositor_create_region(g.comp);
    for (size_t i = 0; i + 3 < n; i += 4) wl_region_add(region, r[i], r[i + 1], r[i + 2], r[i + 3]);
    wl_surface_set_input_region(s->wl, region);
    wl_region_destroy(region);
}

// Shows w x h premultiplied RGBA pixels. False when it cannot take a frame yet.
bool oh_ui_present(int id, const uint8_t *px, size_t n, int w, int h) {
    struct surface *s = get(id);
    if (!s || !s->configured || w <= 0 || h <= 0 || n < (size_t)w * (size_t)h * 4) return false;
    struct buffer *b = buffer_for(s, w, h);
    if (!b) return false;
    const uint32_t *src = (const uint32_t *)(const void *)px;
    for (size_t i = 0, c = (size_t)w * (size_t)h; i < c; i++) {
        uint32_t p = src[i];
        b->px[i] = (p & 0xFF00FF00u) | ((p & 0xFFu) << 16) | ((p >> 16) & 0xFFu);
    }
    if (!s->frame) {
        s->frame = wl_surface_frame(s->wl);
        wl_callback_add_listener(s->frame, &frame_listener, s);
    }
    wp_viewport_set_destination(s->view, s->w, s->h);
    wl_surface_attach(s->wl, b->wl, 0, 0);
    wl_surface_damage_buffer(s->wl, 0, 0, w, h);
    b->busy = true;
    wl_surface_commit(s->wl);
    return true;
}

void oh_ui_close(int id) {
    struct surface *s = get(id);
    if (!s) return;
    if (s->frame) wl_callback_destroy(s->frame);
    if (s->frac) wp_fractional_scale_v1_destroy(s->frac);
    wp_viewport_destroy(s->view);
    if (s->top) xdg_toplevel_destroy(s->top);
    if (s->xdg) xdg_surface_destroy(s->xdg);
    if (s->layer) zwlr_layer_surface_v1_destroy(s->layer);
    wl_surface_destroy(s->wl);
    for (int i = 0; i < BUFFERS; i++) buffer_free(&s->buf[i]);
    *s = (struct surface){0};
    if (g.over == id) g.over = -1;
    if (g.focus == id) g.focus = -1;
    // Forget what was queued for it: the slot can be reused at once.
    for (unsigned i = g.head; i != g.tail; i++) {
        if (g.q[i % QUEUE].surface == (uint32_t)id && g.q[i % QUEUE].kind != EV_OUTPUTS) g.q[i % QUEUE].kind = 0;
    }
}

// Waits up to `ms` for something to happen. False when the connection is lost.
bool oh_ui_wait(int ms) {
    if (!g.dpy) return false;
    while (wl_display_prepare_read(g.dpy) != 0) {
        if (wl_display_dispatch_pending(g.dpy) < 0) return false;
    }
    if (g.head != g.tail) ms = 0;
    if (wl_display_flush(g.dpy) < 0 && errno != EAGAIN) {
        wl_display_cancel_read(g.dpy);
        return false;
    }
    struct pollfd p = {.fd = wl_display_get_fd(g.dpy), .events = POLLIN};
    if (poll(&p, 1, ms) > 0) {
        if (wl_display_read_events(g.dpy) < 0) return false;
    } else {
        wl_display_cancel_read(g.dpy);
    }
    return wl_display_dispatch_pending(g.dpy) >= 0;
}

// Takes the next event. False when there is none.
bool oh_ui_next(struct event *out) {
    while (g.head != g.tail) {
        *out = g.q[g.head++ % QUEUE];
        if (out->kind) return true;
    }
    return false;
}

// True for the first instance of the session. The lock lasts as long as the process.
bool oh_ui_first(void) {
    const char *dir = getenv("XDG_RUNTIME_DIR");
    char path[512];
    if (!dir || snprintf(path, sizeof path, "%s/oihar.lock", dir) >= (int)sizeof path) return true;
    int fd = open(path, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    return fd < 0 || flock(fd, LOCK_EX | LOCK_NB) == 0;
}

uint64_t oh_ui_now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
}
