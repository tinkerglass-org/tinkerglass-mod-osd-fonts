/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <dlfcn.h>
#include <pthread.h>
#include "tg.h"
#include "kiss_frame.h"

typedef struct { int x1, y1, x2, y2; } grid_rect;
typedef struct { int x, y; } grid_point;
static const tg_display_api *grid_display;
static const tg_host *grid_host;
static void (*grid_redraw)(void);
static int capture_enabled, redraw_pending, render_visor;
static unsigned captured_frames;
static pthread_mutex_t frame_lock = PTHREAD_MUTEX_INITIALIZER;
static kiss_frame frame;
static void *grid_parent, *grid_view, *items[KISS_CELLS];

static void *(*new_object)(const void *, unsigned long);
static void (*lock_object)(void *), (*unlock_object)(void *);
static void (*set_bounds)(void *, grid_rect);
static void (*set_group)(void *, void *);
static void (*add_child)(void *, void *, int);
static void (*remove_child)(void *, void *);
static void (*set_scroll)(void *, grid_point);
static const void *item_vmt;
static pthread_once_t render_once = PTHREAD_ONCE_INIT;
static void resolve_render(void) {
    new_object = (void *(*)(const void *, unsigned long))dlsym(RTLD_NEXT, "EwNewObjectIndirect");
    lock_object = (void (*)(void *))dlsym(RTLD_NEXT, "EwLockObject");
    unlock_object = (void (*)(void *))dlsym(RTLD_NEXT, "EwUnlockObject");
    set_bounds = (void (*)(void *, grid_rect))dlsym(RTLD_NEXT, "CoreRectView__OnSetBounds");
    set_group = (void (*)(void *, void *))dlsym(RTLD_NEXT, "ViewsGroup_OnSetGroup");
    add_child = (void (*)(void *, void *, int))dlsym(RTLD_NEXT, "CoreGroup__Add");
    remove_child = (void (*)(void *, void *))dlsym(RTLD_NEXT, "CoreGroup__Remove");
    set_scroll = (void (*)(void *, grid_point))dlsym(RTLD_NEXT, "ViewsGroup_OnSetScrollOffset");
    item_vmt = dlsym(RTLD_NEXT, "__vmt_MxDisplayPortCharItem");
}

void kiss_grid_init(const tg_host *host, const tg_display_api *display, void (*redraw)(void)) {
    grid_host = host;
    grid_display = display;
    grid_redraw = redraw;
}
void kiss_grid_sync(int visor) {
    pthread_mutex_lock(&frame_lock);
    int previous = __atomic_exchange_n(&capture_enabled, !!visor, __ATOMIC_ACQ_REL);
    if (previous != !!visor) {
        memset(&frame, 0, sizeof frame);
        captured_frames = 0;
    }
    pthread_mutex_unlock(&frame_lock);
}

static void redraw_on_ui(void *unused) {
    (void)unused;
    __atomic_store_n(&redraw_pending, 0, __ATOMIC_RELEASE);
    if (__atomic_load_n(&capture_enabled, __ATOMIC_ACQUIRE) && grid_redraw) grid_redraw();
}
static void request_redraw(void) {
    if (!grid_display || __atomic_exchange_n(&redraw_pending, 1, __ATOMIC_ACQ_REL)) return;
    if (grid_display->ui_post(redraw_on_ui, NULL) < 0)
        __atomic_store_n(&redraw_pending, 0, __ATOMIC_RELEASE);
}

/* This firmware's native MSP wrapper supplies a uint32 payload length at 0x10
 * followed by its DisplayPort payload at 0x14. Keep DJI's receiver running;
 * capture before its 53x20 clipping and ten-bit packed-row conversion. */
__attribute__((visibility("default")))
int DisplayPortProcess(unsigned int channel, const void *packet) {
    static int (*real)(unsigned int, const void *);
    if (!real) real = (int (*)(unsigned int, const void *))dlsym(RTLD_NEXT, "DisplayPortProcess");
    int result = real ? real(channel, packet) : -1;
    if (packet && __atomic_load_n(&capture_enabled, __ATOMIC_ACQUIRE)) {
        uint32_t len;
        memcpy(&len, (const unsigned char *)packet + 0x10, sizeof len);
        pthread_mutex_lock(&frame_lock);
        int published = kiss_frame_feed(&frame, (const unsigned char *)packet + 0x14, len);
        unsigned count = 0, columns = 0, rows = 0;
        int report = published && captured_frames++ == 0;
        if (report) for (int i = 0; i < KISS_CELLS; i++) if (frame.visible[i]) {
            count++;
            if ((unsigned)(i % KISS_COLS + 1) > columns) columns = i % KISS_COLS + 1;
            if ((unsigned)(i / KISS_COLS + 1) > rows) rows = i / KISS_COLS + 1;
        }
        pthread_mutex_unlock(&frame_lock);
        if (report && grid_host) TG_LOG(grid_host, TG_INFO, "Visor raw frame: %u cells, extent %ux%u", count, columns, rows);
        if (published) request_redraw();
    }
    return result;
}

/* Items are EW children, so their live parent owns the GC references. The C
 * table is only a lookup cache and must be forgotten before that parent dies. */
void kiss_grid_clear(void *parent) {
    if (!grid_parent || (parent && parent != grid_parent)) return;
    for (int i = 0; i < KISS_CELLS; i++) {
        if (items[i] && remove_child) remove_child(grid_parent, items[i]);
        items[i] = NULL;
    }
    grid_parent = NULL;
}
void kiss_grid_configured(void *view, int visor) {
    if (grid_view != view || render_visor != visor) kiss_grid_clear(NULL);
    grid_view = view;
    render_visor = visor;
}
void kiss_grid_done(void *view) {
    if (view != grid_view) return;
    memset(items, 0, sizeof items);
    grid_parent = grid_view = NULL;
    render_visor = 0;
}

/* All accesses below are the verified EW ABI on zv902/01.00.1600. In
 * particular, never grow DJI's embedded 1060-entry CharItems array in place. */
static int draw_visor(void *parent) {
    if (!render_visor) return 0;
    pthread_once(&render_once, resolve_render);
    if (!new_object || !lock_object || !unlock_object || !set_bounds || !set_group || !add_child || !remove_child || !set_scroll || !item_vmt)
        return 0;
    uint16_t cells[KISS_CELLS];
    pthread_mutex_lock(&frame_lock);
    int valid = frame.valid;
    memcpy(cells, frame.visible, sizeof cells);
    pthread_mutex_unlock(&frame_lock);
    if (!valid) return 1;
    if (grid_parent != parent) { kiss_grid_clear(NULL); grid_parent = parent; }
    grid_rect bounds;
    void *font_group;
    memcpy(&bounds, (unsigned char *)parent + 0x50, sizeof bounds);
    memcpy(&font_group, (unsigned char *)parent + 0xe0 + 0x2148, sizeof font_group);
    if (!font_group) return 1;
    int x0 = (bounds.x2 - bounds.x1 - KISS_COLS * 32) / 2;
    int y0 = (bounds.y2 - bounds.y1 - KISS_ROWS * 48) / 2;
    for (int i = 0; i < KISS_CELLS; i++) {
        unsigned code = cells[i] < 512 ? cells[i] : 0;
        if (!items[i] && code) {
            void *item = new_object(item_vmt, 0);
            if (!item) continue;
            /* Until Add establishes an EW graph reference, native setters may
             * allocate; an external C local alone is not a GC root. */
            lock_object(item);
            int x = x0 + (i % KISS_COLS) * 32, y = y0 + (i / KISS_COLS) * 48;
            set_bounds(item, (grid_rect){x, y, x + 32, y + 48});
            set_group(item, font_group);
            add_child(parent, item, 0);
            items[i] = item;
            unlock_object(item);
        }
        if (items[i]) set_scroll(items[i], (grid_point){-(int)(code & 15) * 32, -(int)(code >> 4) * 48});
    }
    return 1;
}

__attribute__((visibility("default")))
void MxDisplayPortDisplayPort_DrawScreen(void *parent, void *rows) {
    static void (*real)(void *, void *);
    if (!real) real = (void (*)(void *, void *))dlsym(RTLD_NEXT, "MxDisplayPortDisplayPort_DrawScreen");
    if (parent && draw_visor(parent)) return;
    if (real) real(parent, rows);
}
