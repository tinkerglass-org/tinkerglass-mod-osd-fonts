/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include "tg.h"
static void *test_dlsym(void *, const char *);
#define dlsym test_dlsym
#include "../src/mod.c"
#undef dlsym

static int configuring_index, missing, profile, loads, heights[3], stock_id[4];
static const void *loaded;
static int cleared, drawn;
static int cfg_get(const char *mod, const char *key, char *out, int n) {
    (void)mod;
    snprintf(out, n, "%s", !strcmp(key, "kiss_ultra") ? (profile ? "on" : "off") : "dji");
    return 0;
}
static int get_path(int kind, const char *tail, char *out, int n) {
    (void)kind; (void)tail;
    snprintf(out, n, "%s", missing ? "out/not-present" : "."); return 0;
}
static void log_msg(char level, const char *mod, const char *fmt, ...) {
    (void)level; (void)mod; (void)fmt;
}
int kiss_menu_init(const tg_host *host) { (void)host; return 0; }
void kiss_menu_sync(int on) { (void)on; }
void kiss_rows_init(const tg_host *host) { (void)host; }
void kiss_rows_sync(int on) { (void)on; }
void kiss_grid_init(const tg_host *host, const tg_display_api *display, void (*redraw)(void)) { (void)host; (void)display; (void)redraw; }
void kiss_grid_sync(int visor) { (void)visor; }
void kiss_grid_clear(void *display) { (void)display; }
void kiss_grid_configured(void *view, int visor) { (void)view; (void)visor; }
void kiss_grid_done(void *view) { (void)view; }
int goggles_font_init(const tg_host *host) { (void)host; return 0; }
static void *load_resource(const void *res, const void *vmt) {
    (void)vmt; loaded = res; return (void *)res;
}
static kiss_rect rect_height(kiss_rect r, int height) {
    heights[loads++] = height; r.y2 = r.y1 + height; return r;
}
static kiss_rect rect_width(kiss_rect r, int width) { r.x2 = r.x1 + width; return r; }
static void configure(void *view) {
    (void)view;
    EwLoadResource(&stock_id[configuring_index], NULL);
    EwSetRectH((kiss_rect){0}, ATLAS[configuring_index].ch * (configuring_index < 2 ? 10 : 32));
    EwSetRectH((kiss_rect){0}, 123); /* unrelated geometry */
}
static void config_changed(void *view) { configure(view); }
static void clear_display(void *display) { (void)display; cleared++; }
static void redraw_rows(void *view) { (void)view; assert(cleared); drawn++; }
static void *test_dlsym(void *handle, const char *name) {
    (void)handle;
    for (int i = 0; i < 4; i++) if (!strcmp(name, ATLAS[i].name)) return &stock_id[i];
    if (!strcmp(name, "EwLoadResource")) return load_resource;
    if (!strcmp(name, "DuDisplayPortView_setConfig")) return configure;
    if (!strcmp(name, "EwSetRectH")) return rect_height;
    if (!strcmp(name, "EwSetRectW")) return rect_width;
    if (!strcmp(name, "DuDisplayPortView_onConfigChanged")) return config_changed;
    if (!strcmp(name, "MxDisplayPortDisplayPort_OnConfigChanged")) return clear_display;
    if (!strcmp(name, "DuDisplayPortView_onDisplayPortRows")) return redraw_rows;
    return NULL;
}
int main(void) {
    tg_host host = { .cfg_get = cfg_get, .path = get_path, .log = log_msg };
    H = &host;
    assert(!apply_config());
    EwLoadResource(&stock_id[0], NULL); assert(loaded == &stock_id[0]);
    profile = 1; assert(apply_config());
    for (int i = 0; i < 4; i++) {
        EwLoadResource(&stock_id[i], NULL);
        assert(loaded == &g_at[i].variant && g_at[i].kiss);
        assert(g_at[i].bmp.frame_h == 32 * ATLAS[i].ch);
    }
    for (int i = 0; i < 4; i++) {
        configuring_index = i; loads = 0; DuDisplayPortView_setConfig(NULL);
        assert(heights[0] == 32 * ATLAS[i].ch && heights[1] == 123);
    }
    configuring_index = 0;
    loads = 0; EwSetRectH((kiss_rect){0}, 540); assert(heights[0] == 540);
    profile = 0; assert(!apply_config());
    loads = 0; DuDisplayPortView_setConfig(NULL);
    assert(heights[0] == 540 && heights[1] == 123);
    EwLoadResource(&stock_id[0], NULL); assert(loaded == &stock_id[0]);
    missing = profile = 1; assert(!apply_config());
    EwLoadResource(&stock_id[0], NULL); assert(loaded == &stock_id[0]);
    missing = 0; assert(apply_config());
    dpack *pack = pack_load("assets/kiss-ultra.dpf", NULL);
    assert(pack && !atlas_check(pack, FC_INAV));
    assert(atlas_check(pack, FC_BF) != 0);
    pack->s[0].rows--;
    pack->usable[FC_INAV] = 0;
    assert(atlas_check(pack, FC_INAV) != 0);
    pack->s[0].rows++;
    pack->usable[FC_INAV] = 0;
    g_view = &stock_id[0]; loads = 0;
    reload_on_ui(NULL);
    assert(!drawn && !cleared && g_redraw_view == g_view);
    MxDisplayPortDisplayPort_OnConfigChanged(&stock_id[1]);
    assert(cleared == 1 && drawn == 1 && !g_redraw_view);
    MxDisplayPortDisplayPort_OnConfigChanged(&stock_id[1]);
    assert(cleared == 2 && drawn == 1);
    g_redraw_view = g_view;
    DuDisplayPortView__Done(g_view);
    assert(!g_redraw_view && !g_view);
    MxDisplayPortDisplayPort_OnConfigChanged(&stock_id[1]);
    assert(cleared == 3 && drawn == 1);
    dpack *visor = pack_load("assets/kiss-ultra-visor.dpf", NULL);
    assert(visor && !kiss_atlas_check(visor, 1) && atlas_check(visor, FC_INAV));
    assert(kiss_atlas_check(pack, 1));
    visor->s[0].cell_h--;
    assert(kiss_atlas_check(visor, 1));
    visor->s[0].cell_h++;
    for (int i = 0; i < 4; i++) {
        atlas_fill(&g_at[i], i, visor, pack_sheet(visor, ATLAS[2 + i % 2].name));
        g_at[i].kiss = 1;
        configuring_index = i; loads = 0; DuDisplayPortView_setConfig(NULL);
        assert(heights[0] == 1536 && heights[1] == 123);
    }
    configuring_font = 1; kiss_cell_width = 32; stock_cell_width = 36;
    assert(EwSetRectW((kiss_rect){0}, 576).x2 == 512);
    assert(EwSetRectW((kiss_rect){0}, 123).x2 == 123);
    configuring_font = 0;
    assert(EwSetRectW((kiss_rect){0}, 576).x2 == 576);
    puts("KISS runtime: on/off, four atlas resources, scoped BF bounds: OK");
}
