/*
 * osd_fonts — the flight OSD overlay in a different typeface.
 *
 * When a flight controller sends an OSD (Betaflight / INAV "custom OSD"), the goggles draw it from
 * four bitmap font atlases: MxDisplayPort{BF,INAV}{HD,Auto}Font. Each is a 16-column character grid
 * whose cell index is `code = row*16 + col`, and which of the four is used depends on the Canvas
 * layout (30x16 default / 53x20 HD) and the FC type (BF / INAV) setting.
 *
 * The UI fetches the active atlas with EwLoadResource(descriptor, vmt_ResourcesBitmap), so this mod
 * interposes that one function: for the atlas descriptors of a flight controller it has a file for,
 * it hands the engine an object whose pixels are that file's compressed stream, in place, and
 * passes every other resource through untouched. The renderer still scrolls one cell at a time, so
 * every element keeps its position.
 *
 * The files are finished atlases (.dpf, built on the host: web/atlas.ts, presets.ts): one per
 * flight controller, holding its HD and Auto sheets at exactly the stock sizes in the stock code
 * order. Nothing is decoded, composed or encoded here; a file is only checked before it is used
 * (dpf.h atlas_check), because the engine trusts a stream to the end of the frame.
 *
 *   bf_font    dji | betaflight | clarity | default | bold | digital | large | vision | inav |
 *              atkinson | uploaded
 *   inav_font  dji | inav | atkinson | uploaded
 *
 * dji serves nothing for that flight controller, which leaves its overlay byte-identical. uploaded
 * is <data>/osd_fonts-<bf|inav>.dpf, written by the app.
 *
 * A settings change shows on the next frame: the mod also wraps the DisplayPort view's config
 * handler and destructor (DuDisplayPortView_onConfigChanged, DuDisplayPortView__Done) to know the
 * live view, and asks it to re-read its atlas.
 *
 * The goggles' own OSD text (voltage, battery, timer, bitrate) is a different path, the font engine's
 * glyphs: goggles_font.c serves those from an .ofa atlas, set by `goggles_font`.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tg.h"

TG_MOD("osd_fonts");

#include "dpf.h"

int kiss_menu_init(const tg_host *host);
void kiss_menu_sync(int on);
void kiss_rows_init(const tg_host *host);
void kiss_rows_sync(int on);
void kiss_grid_init(const tg_host *host, const tg_display_api *display, void (*redraw)(void));
void kiss_grid_sync(int visor);
void kiss_grid_clear(void *display);
void kiss_grid_configured(void *view, int visor);
void kiss_grid_done(void *view);
int goggles_font_init(const tg_host *host);    /* goggles_font.c */

/* ---- what we hand the engine -------------------------------------------------- */

typedef struct {                        /* ewextbmp.h XBmpFrameRes, 24 B */
    int opq_x, opq_y, opq_w, opq_h;
    unsigned int pixel1, pixel2;
} ew_frame;

typedef struct {                        /* ewextbmp.h XBmpRes, 80 B */
    unsigned int magic;
    int format;                         /* 1 = RGBA8888, straight alpha */
    int frame_w, frame_h;
    int delay, frames;
    const unsigned short *mapping;
    const ew_frame *frame_res;
    const void *pixel1, *pixel2;
    const unsigned int *clut;
    int compressed;
    const char *name;
} ew_bmp;

typedef struct {                        /* the 24-byte XVariant the UI passes to EwLoadResource */
    const void *entries;
    long count;
    long reserved;
} ew_variant;

typedef struct {                        /* one entry of that variant, 16 B */
    int lang, style;
    const void *block;
    int reserved;
} ew_entry;

typedef struct {
    ew_entry entry;
    ew_variant variant;
    ew_bmp bmp;
    ew_frame frame;
    unsigned short mapping[2];
    unsigned int clut[1];
    int kiss;                           /* the extended KISS character map */
    int cw, ch;
    int served;                         /* 0: DJI's stays */
} atlas;

/* ATLASES, a new set per settings change: a new XBmpRes is what makes the engine's resource cache
 * miss. A set is never freed (an object built around it may still be drawn), nor is the pack its
 * streams live in. */
static atlas *g_at;
static const void *g_stock[ATLASES];    /* the stock descriptors, for identity */
static int g_stock_ready;

static const tg_host *H;
static const tg_display_api *g_display;   /* core.display, for ui_post */
static void *g_redraw_view;               /* a live atlas reload awaiting its queued clear */
static void *g_view;                      /* the live DisplayPort view, NULL once it is destroyed */
static unsigned g_served;

/* resolve DJI's four atlas descriptors once (their symbols are GLOBAL DEFAULT, so dlsym sees
 * them); we compare them by address to recognise the atlases the UI asks for */
static void stock_resolve(void) {
    if (g_stock_ready) return;
    g_stock_ready = 1;
    for (int k = 0; k < ATLASES; k++) {
        g_stock[k] = dlsym(RTLD_NEXT, ATLAS[k].name);
        if (!g_stock[k]) TG_LOG(H, TG_WARN, "%s not found; that atlas stays DJI's", ATLAS[k].name);
    }
}

/* the XBmpRes for sheet `s` of pack `p`: one frame, its stream read in place */
static void atlas_fill(atlas *a, int i, dpack *p, const dsheet *s) {
    a->mapping[0] = a->mapping[1] = 0xFFFF;
    a->bmp.magic = 0x626D7064u;
    a->bmp.format = 1;
    a->bmp.frame_w = s->frame_w;
    a->bmp.frame_h = s->frame_h;
    a->bmp.frames = 1;
    a->bmp.mapping = a->mapping;
    a->bmp.frame_res = &a->frame;
    a->bmp.pixel1 = p->file + s->off;
    a->bmp.pixel2 = p->file + s->off;
    a->bmp.clut = a->clut;
    a->bmp.compressed = 1;
    a->bmp.name = ATLAS[i].name;
    a->entry.block = &a->bmp;
    a->variant.entries = &a->entry;
    a->variant.count = 1;
    a->served = 1;
    a->cw = s->cell_w;
    a->ch = s->cell_h;
}

/* The BF bitmap and its buffered group are normally clipped to ten rows.
 * Widen only the stock font bounds, inside setConfig after it loaded KISS.
 * No character history: blank cells remain blank on the very next frame. */
typedef struct { int x1, y1, x2, y2; } kiss_rect;
static _Thread_local int configuring_font, kiss_cell_height, kiss_cell_width, stock_cell_height, stock_cell_width;

__attribute__((visibility("default"))) void DuDisplayPortView_setConfig(void *view) {
    static void (*real)(void *);
    if (!real) real = (void (*)(void *))dlsym(RTLD_NEXT, "DuDisplayPortView_setConfig");
    if (!real) return;
    int previous = configuring_font, previous_height = kiss_cell_height, previous_width = kiss_cell_width;
    int previous_stock_height = stock_cell_height, previous_stock_width = stock_cell_width;
    configuring_font = 1;
    kiss_cell_height = kiss_cell_width = 0;
    real(view);
    kiss_grid_configured(view, kiss_cell_width == 32 && kiss_cell_height == 48);
    kiss_cell_height = previous_height;
    kiss_cell_width = previous_width;
    stock_cell_height = previous_stock_height;
    stock_cell_width = previous_stock_width;
    configuring_font = previous;
}

__attribute__((visibility("default"))) kiss_rect EwSetRectH(kiss_rect rect, int height) {
    static kiss_rect (*real)(kiss_rect, int);
    if (!real) real = (kiss_rect (*)(kiss_rect, int))dlsym(RTLD_NEXT, "EwSetRectH");
    if (configuring_font && kiss_cell_height && (height == 10 * stock_cell_height || height == 32 * stock_cell_height))
        height = 32 * kiss_cell_height;
    return real ? real(rect, height) : rect;
}

__attribute__((visibility("default"))) kiss_rect EwSetRectW(kiss_rect rect, int width) {
    static kiss_rect (*real)(kiss_rect, int);
    if (!real) real = (kiss_rect (*)(kiss_rect, int))dlsym(RTLD_NEXT, "EwSetRectW");
    if (configuring_font && kiss_cell_width && width == 16 * stock_cell_width)
        width = 16 * kiss_cell_width;
    return real ? real(rect, width) : rect;
}

/* ---- the hooks ---------------------------------------------------------------- */

__attribute__((visibility("default"))) void *EwLoadResource(const void *res, const void *vmt) {
    static void *(*real)(const void *, const void *);
    if (!real) real = (void *(*)(const void *, const void *))dlsym(RTLD_NEXT, "EwLoadResource");
    if (!real) return 0;

    const atlas *at = __atomic_load_n(&g_at, __ATOMIC_ACQUIRE);
    if (at && res) {
        stock_resolve();
        for (int i = 0; i < ATLASES; i++) {
            if (!g_stock[i] || g_stock[i] != res) continue;
            if (!at[i].served) break;
            if (!(++g_served & 7)) TG_LOG(H, TG_INFO, "atlases served: %u", g_served);
            void *bitmap = real(&at[i].variant, vmt);
            if (configuring_font && at[i].kiss && bitmap) {
                kiss_cell_height = at[i].ch;
                kiss_cell_width = at[i].cw;
                stock_cell_height = ATLAS[i].ch;
                stock_cell_width = ATLAS[i].cw;
            }
            return bitmap;
        }
    }
    return real(res, vmt);
}

/* The view is the only thing that knows which atlas is active, and it re-reads it through
 * DuDisplayPortView_setConfig - which its own change handler calls. We never need to create one:
 * the UI calls the handler on every config change, so this wrapper just remembers the instance
 * (until DuDisplayPortView__Done below forgets it). */
__attribute__((visibility("default"))) void DuDisplayPortView_onConfigChanged(void *view) {
    static void (*real)(void *);
    if (!real) real = (void (*)(void *))dlsym(RTLD_NEXT, "DuDisplayPortView_onConfigChanged");
    __atomic_store_n(&g_view, view, __ATOMIC_RELEASE);
    if (real) real(view);
}

/* Embedded Wizard frees the view when the OSD session ends: forget it then, so reload_on_ui never
 * calls into a destroyed object. Only the remembered one is cleared, never a newer view. */
__attribute__((visibility("default"))) void DuDisplayPortView__Done(void *view) {
    static void (*real)(void *);
    if (!real) real = (void (*)(void *))dlsym(RTLD_NEXT, "DuDisplayPortView__Done");
    kiss_grid_done(view);
    void *expected = view;
    __atomic_compare_exchange_n(&g_view, &expected, NULL, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    expected = view;
    __atomic_compare_exchange_n(&g_redraw_view, &expected, NULL, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    if (real) real(view);
}

/* setConfig queues this handler, which removes every existing character item.
 * Redraw the most recently received rows after that clear, even if the FC is
 * showing a static menu and sends no new DisplayPort frame. */
__attribute__((visibility("default"))) void MxDisplayPortDisplayPort_OnConfigChanged(void *display) {
    static void (*real)(void *);
    if (!real) real = (void (*)(void *))dlsym(RTLD_NEXT, "MxDisplayPortDisplayPort_OnConfigChanged");
    if (!real) return;
    kiss_grid_clear(display);
    real(display);
    void *view = __atomic_exchange_n(&g_redraw_view, NULL, __ATOMIC_ACQ_REL);
    if (view && view == __atomic_load_n(&g_view, __ATOMIC_ACQUIRE)) {
        void (*rows)(void *) = (void (*)(void *))dlsym(RTLD_NEXT, "DuDisplayPortView_onDisplayPortRows");
        if (rows) rows(view);
    }
}

static void redraw_received_rows(void) {
    void *view = __atomic_load_n(&g_view, __ATOMIC_ACQUIRE);
    void (*rows)(void *) = (void (*)(void *))dlsym(RTLD_NEXT, "DuDisplayPortView_onDisplayPortRows");
    if (view && rows) rows(view);
}

/* on the UI thread (EwLoadResource and every Embedded Wizard call must stay there): ask the view to
 * re-read its atlas, which now answers with the new pack - a new XBmpRes, so the resource cache
 * misses and the frames are decoded again instead of being served from the old surfaces */
static void reload_on_ui(void *arg) {
    (void)arg;
    void *view = __atomic_load_n(&g_view, __ATOMIC_ACQUIRE);
    void (*real)(void *) = (void (*)(void *))dlsym(RTLD_NEXT, "DuDisplayPortView_onConfigChanged");
    if (view && real) {
        __atomic_store_n(&g_redraw_view, view, __ATOMIC_RELEASE);
        real(view);
    }
}

/* ---- settings ------------------------------------------------------------------ */

static const char *const FC_KEY[FCS] = { "bf_font", "inav_font" };
static const char *const FC_TAG[FCS] = { "bf", "inav" };

static int kiss_atlas_check(dpack *pack, int visor) {
    if (!visor) return atlas_check(pack, FC_INAV);
    if (pack->count != 2) return -1;
    for (int i = 2; i < ATLASES; i++) {
        const dsheet *s = pack_sheet(pack, ATLAS[i].name);
        if (!s || s->cell_w != 32 || s->cell_h != 48 || s->rows != 32 ||
            s->off % 4 || (s->end - s->off) % 4 ||
            ew_check(pack->file + s->off, s->end - s->off, (size_t)s->frame_w * s->frame_h * 4)) return -1;
    }
    return 0;
}

/* The file `fc`'s setting names, checked, or NULL (dji, missing, or not usable as it is). */
static dpack *resolve(int fc, const char *files, const char *data) {
    char value[64] = "dji", path[512];
    H->cfg_get(NULL, FC_KEY[fc], value, sizeof value);
    if (!strcmp(value, "dji")) return NULL;
    int uploaded = !strcmp(value, "uploaded");
    const char *dir = uploaded ? data : files;
    if (!dir) {
        TG_LOG(H, TG_WARN, "%s=%s: no %s folder", FC_KEY[fc], value, uploaded ? "data" : "files");
        return NULL;
    }
    if (uploaded) snprintf(path, sizeof path, "%s/osd_fonts-%s.dpf", dir, FC_TAG[fc]);
    else snprintf(path, sizeof path, "%s/assets/%s-%s.dpf", dir, FC_TAG[fc], value);
    dpack *p = pack_load(path, NULL);   /* a replaced file's pack stays allocated */
    if (!p) TG_LOG(H, TG_WARN, "%s: missing or not a .dpf; DJI's atlases stay", path);
    else if (atlas_check(p, fc) != 0) TG_LOG(H, TG_WARN, "%s: not two complete %s atlases; DJI's stay", path, FC_TAG[fc]);
    else return p;
    return NULL;
}

/* 1 when anything is served */
static int apply_config(void) {
    char files[256], data[256];
    int have_files = H->path(TG_PATH_KIND_FILES, NULL, files, sizeof files) >= 0;
    int have_data = H->path(TG_PATH_KIND_DATA, NULL, data, sizeof data) >= 0;

    char kiss[16] = "off", canvas[16] = "dji", kiss_path[512];
    H->cfg_get(NULL, "kiss_ultra", kiss, sizeof kiss);
    H->cfg_get(NULL, "kiss_canvas", canvas, sizeof canvas);
    int visor = !strcmp(canvas, "visor");
    dpack *kiss_pack = NULL;
    if (!strcmp(kiss, "on") && have_files) {
        snprintf(kiss_path, sizeof kiss_path, "%s/assets/kiss-ultra%s.dpf", files, visor ? "-visor" : "");
        kiss_pack = pack_load(kiss_path, NULL);
        if (kiss_pack && kiss_atlas_check(kiss_pack, visor)) kiss_pack = NULL;
        if (!kiss_pack) TG_LOG(H, TG_WARN, "KISS Ultra atlas missing or invalid; using BF/INAV settings");
    }
    kiss_menu_sync(kiss_pack != NULL);
    kiss_rows_sync(kiss_pack != NULL);
    kiss_grid_sync(kiss_pack && visor);
    dpack *pick[FCS];
    for (int fc = 0; fc < FCS; fc++) pick[fc] = kiss_pack ? kiss_pack : resolve(fc, have_files ? files : NULL, have_data ? data : NULL);
    if (!pick[FC_BF] && !pick[FC_INAV]) {
        __atomic_store_n(&g_at, NULL, __ATOMIC_RELEASE);
        TG_LOG(H, TG_INFO, "ready: DJI's own OSD atlases (nothing served)");
        return 0;
    }
    atlas *fresh = calloc(ATLASES, sizeof *fresh);
    if (!fresh) {
        __atomic_store_n(&g_at, NULL, __ATOMIC_RELEASE);
        TG_LOG(H, TG_WARN, "out of memory; DJI's atlases stay");
        return 0;
    }
    for (int i = 0; i < ATLASES; i++) {
        dpack *p = pick[ATLAS[i].fc];
        if (p) {
            atlas_fill(&fresh[i], i, p, pack_sheet(p, ATLAS[kiss_pack ? 2 + i % 2 : i].name));
            fresh[i].kiss = kiss_pack != NULL;
        }
    }
    /* the previous set stays allocated: an object built around it may still be drawn */
    __atomic_store_n(&g_at, fresh, __ATOMIC_RELEASE);
    for (int fc = 0; fc < FCS; fc++)
        TG_LOG(H, TG_INFO, "ready: %s canvas: %s", FC_TAG[fc], pick[fc] ? pick[fc]->path : "DJI's");
    return 1;
}

__attribute__((visibility("default"))) int tg_mod_init(const tg_host *host) {
    H = host;
    kiss_rows_init(host);
    g_display = H->service_get(TG_SERVICE_DISPLAY, 2);
    kiss_grid_init(H, g_display, redraw_received_rows);
    if (kiss_menu_init(host)) TG_LOG(H, TG_WARN, "KISS Ultra menu choice unavailable");
    apply_config();
    return goggles_font_init(host);
}

/* Live: no UI restart, and the overlay changes on the next frame - the mod hands the view a new
 * atlas (see reload_on_ui). While there is no view (none seen yet, or the last one destroyed), the
 * change lands with the next OSD session instead. */
__attribute__((visibility("default"))) void tg_mod_changed(int what) {
    if (!(what & (TG_CHANGED_CONFIG | TG_CHANGED_DATA))) return;
    int was = __atomic_load_n(&g_at, __ATOMIC_ACQUIRE) != NULL;
    int now = apply_config();
    /* turned off (both dji, or nothing usable): the view still holds our last atlas, so it
     * re-reads too, and the hook now passes DJI's own descriptor through */
    if (!now && !was) return;
    if (!g_display || g_display->ui_post(reload_on_ui, NULL) < 0 ||
        !__atomic_load_n(&g_view, __ATOMIC_ACQUIRE))
        TG_LOG(H, TG_INFO, "the overlay picks this up with the next OSD session");
}
