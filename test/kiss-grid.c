/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "tg.h"
static void *test_dlsym(void *, const char *);
#define dlsym test_dlsym
#include "../src/kiss_grid.c"
#undef dlsym

typedef struct { grid_rect bounds; grid_point scroll; void *group, *parent; } test_item;
static unsigned char parent[0x2400], vmt, shared_group;
static int native_packets, native_draws, allocated, removed, queued, redraws;
static void (*pending_callback)(void *);
static void *pending_arg;
static test_item *owned[KISS_CELLS];
static void *locked;
static void lock_item(void *item) { assert(!locked); locked = item; }
static void unlock_item(void *item) { assert(locked == item && ((test_item *)item)->parent); locked = NULL; }
static int receive(unsigned int channel, const void *packet) { (void)channel; (void)packet; native_packets++; return 9; }
static void stock_draw(void *p, void *rows) { (void)p; (void)rows; native_draws++; }
static void *create(const void *type, unsigned long arg) {
    assert(type == &vmt && !arg && allocated < KISS_CELLS);
    test_item *item = calloc(1, sizeof *item); assert(item);
    owned[allocated++] = item; return item;
}
static void bounds(void *item, grid_rect rect) { assert(locked == item); ((test_item *)item)->bounds = rect; }
static void group(void *item, void *shared) { assert(locked == item); ((test_item *)item)->group = shared; }
static void add(void *p, void *item, int order) { assert(p == parent && !order); ((test_item *)item)->parent = p; }
static void remove_item(void *p, void *item) {
    assert(p == parent && ((test_item *)item)->parent == p);
    ((test_item *)item)->parent = NULL; removed++;
}
static void scroll(void *item, grid_point point) { ((test_item *)item)->scroll = point; }
static int post(void (*callback)(void *), void *arg) {
    assert(!pending_callback); queued++; pending_callback = callback; pending_arg = arg; return 0;
}
static void redraw(void) { redraws++; MxDisplayPortDisplayPort_DrawScreen(parent, NULL); }
static void run_ui(void) {
    assert(pending_callback);
    void (*callback)(void *) = pending_callback;
    pending_callback = NULL; callback(pending_arg);
}
static void *test_dlsym(void *handle, const char *name) {
    (void)handle;
    if (!strcmp(name, "DisplayPortProcess")) return receive;
    if (!strcmp(name, "MxDisplayPortDisplayPort_DrawScreen")) return stock_draw;
    if (!strcmp(name, "EwNewObjectIndirect")) return create;
    if (!strcmp(name, "EwLockObject")) return lock_item;
    if (!strcmp(name, "EwUnlockObject")) return unlock_item;
    if (!strcmp(name, "CoreRectView__OnSetBounds")) return bounds;
    if (!strcmp(name, "ViewsGroup_OnSetGroup")) return group;
    if (!strcmp(name, "CoreGroup__Add")) return add;
    if (!strcmp(name, "CoreGroup__Remove")) return remove_item;
    if (!strcmp(name, "ViewsGroup_OnSetScrollOffset")) return scroll;
    if (!strcmp(name, "__vmt_MxDisplayPortCharItem")) return &vmt;
    abort();
}
static void packet(const unsigned char *payload, uint32_t len) {
    unsigned char message[0x14 + 256] = {0};
    assert(len <= 256);
    memcpy(message + 0x10, &len, sizeof len); memcpy(message + 0x14, payload, len);
    assert(DisplayPortProcess(0, message) == 9);
}
int main(void) {
    kiss_frame parser = {0};
    unsigned char edge[] = {3, 21, 59, 1, 'A', 'B', 0};
    assert(!kiss_frame_feed(&parser, edge, sizeof edge));
    assert(parser.staging[1319] == 0x141 && !parser.valid);
    unsigned char draw[] = {4}, clear[] = {2}, close[] = {1};
    assert(kiss_frame_feed(&parser, draw, 1) && parser.visible[1319] == 0x141);
    assert(!kiss_frame_feed(&parser, edge, 3));
    edge[1] = 22; assert(!kiss_frame_feed(&parser, edge, sizeof edge));
    edge[1] = 21; edge[2] = 60; assert(!kiss_frame_feed(&parser, edge, sizeof edge));
    assert(!kiss_frame_feed(&parser, edge, 0) && !kiss_frame_feed(&parser, edge, 257));
    assert(!kiss_frame_feed(&parser, clear, 1) && parser.visible[1319] == 0x141);
    assert(kiss_frame_feed(&parser, draw, 1) && !parser.visible[1319]);
    assert(kiss_frame_feed(&parser, close, 1) && parser.valid);

    grid_rect area = {0, 0, 1920, 1080};
    void *shared = &shared_group;
    memcpy(parent + 0x50, &area, sizeof area);
    memcpy(parent + 0xe0 + 0x2148, &shared, sizeof shared);
    unsigned char original[sizeof parent]; memcpy(original, parent, sizeof parent);
    tg_display_api display = {.ui_post = post};
    kiss_grid_init(NULL, &display, redraw);
    MxDisplayPortDisplayPort_DrawScreen(parent, NULL); assert(native_draws == 1);
    kiss_grid_sync(1); kiss_grid_configured(parent, 1);
    for (unsigned row = 0; row < 22; row++) {
        unsigned char line[65] = {3, (unsigned char)row, 0, (unsigned char)(row & 1)};
        memset(line + 4, 'A', 60); line[64] = 0;
        packet(line, sizeof line);
    }
    assert(!queued && !allocated);
    packet(draw, 1); packet(draw, 1);
    assert(queued == 1 && !allocated); run_ui();
    assert(redraws == 1 && allocated == 1320 && !locked && !memcmp(original, parent, sizeof parent));
    test_item *first = items[0], *last = items[1319];
    assert(first->bounds.x1 == 0 && first->bounds.y1 == 12);
    assert(last->bounds.x1 == 1888 && last->bounds.y1 == 1020 && last->bounds.x2 == 1920 && last->bounds.y2 == 1068);
    assert(last->group == shared && last->scroll.x == -32 && last->scroll.y == -960);
    unsigned char page_change[] = {3, 0, 0, 1, 'A', 0};
    packet(page_change, sizeof page_change); packet(draw, 1); run_ui();
    assert(allocated == 1320 && first->scroll.y == -960);
    packet(clear, 1); packet(draw, 1); run_ui();
    assert(!first->scroll.x && !first->scroll.y && !last->scroll.x && !last->scroll.y);
    kiss_grid_clear(parent); assert(removed == 1320 && !grid_parent);
    kiss_grid_done(parent); assert(!grid_view && !render_visor);
    kiss_grid_sync(0); packet(draw, 1); assert(!pending_callback);
    MxDisplayPortDisplayPort_DrawScreen(parent, NULL); assert(native_draws == 2);
    for (int i = 0; i < allocated; i++) free(owned[i]);
    assert(native_packets >= 22);
    puts("KISS Visor: 60x22 edges, both pages, blanking, coalesced UI and lifecycle passed");
}
