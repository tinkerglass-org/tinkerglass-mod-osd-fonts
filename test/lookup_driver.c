// SPDX-License-Identifier: AGPL-3.0-or-later
#include <assert.h>
#include "../osd_fonts.c"
#include "../ofa.h"

unsigned long EwFntOpen(const void *);
int EwFntIsGlyphAvailable(void *, unsigned short);
int EwFntLoadGlyph(void *, unsigned short, void *);
int EwFntGetGlyphMetrics(void *, unsigned short, int *, int *, int *, int *, int *);

/* The two fields of a font resource that goggles_font.c reads. */
typedef struct {
    unsigned magic;
    char other[0x3c];
    const char *name;
} font_res;
_Static_assert(sizeof(font_res) == 0x48 && offsetof(font_res, name) == 0x40, "font resource layout");

typedef struct {                 /* goggles_font.c, ew_surface_memory */
    void *pixel1;
    int pitch1x, pitch1y;
    void *pixel2;
    int pitch2x, pitch2y;
    const unsigned *clut;
} surface;

static const char *selected;

static int setting(const char *mod, const char *key, char *out, int len) {
    (void)mod;
    if (strcmp(key, "goggles_font") && (!selected || strcmp(key, selected))) return -1;
    return snprintf(out, len, "%s", "atkinson");
}

static int folder(int kind, const char *mod, char *out, int len) {
    (void)mod;
    return kind == TG_PATH_KIND_FILES ? snprintf(out, len, "..") : -1;
}

static void logger(char level, const char *component, const char *fmt, ...) {
    (void)component;
    (void)fmt;
    assert(level == TG_WARN || level == TG_INFO);
}

/* ui_fixture.c knows only '7', with this box. */
static void expect_stock_glyph(void *font) {
    int x, y, w, h, advance;
    assert(EwFntIsGlyphAvailable(font, '7') && !EwFntIsGlyphAvailable(font, 'A'));
    assert(EwFntGetGlyphMetrics(font, '7', &x, &y, &w, &h, &advance));
    assert(x == -1 && y == 2 && w == 10 && h == 16 && advance == 12);
}

static void check_glyphs(void) {
    static unsigned char file[1 << 20], got[256 * 256];
    ofa_face faces[OFA_FACES];
    FILE *f = fopen("../assets/goggles-atkinson.ofa", "rb");
    assert(f);
    size_t len = fread(file, 1, sizeof file, f);
    fclose(f);
    assert(len < sizeof file && ofa_parse(file, len, faces) == 0);

    font_res osd = { .magic = 0x666e7464u, .name = "DuFontOSDFontSize32" };
    font_res menu = { .magic = 0x666e7464u, .name = "DuFontMenu" };
    font_res broken = { .magic = 1, .name = "DuFontOSDFontSize32" };
    assert(!EwFntOpen(&broken));
    assert(EwFntOpen(&osd) == (unsigned long)&osd && EwFntOpen(&menu) == (unsigned long)&menu);
    expect_stock_glyph(&menu);

    int x, y, w, h, advance;
    ofa_glyph g;
    /* '7': the atlas's shape, centred in the stock box, with the stock advance */
    assert(ofa_find(&faces[2], '7', &g) && (g.w != 10 || g.h != 16));
    assert(EwFntGetGlyphMetrics(&osd, '7', &x, &y, &w, &h, &advance));
    assert(x == -1 + (10 - g.w) / 2 && y == g.oy && w == g.w && h == g.h && advance == 12);
    /* 'A': only the atlas has it */
    assert(ofa_find(&faces[2], 'A', &g) && g.w && g.h);
    assert(EwFntIsGlyphAvailable(&osd, 'A'));
    assert(EwFntGetGlyphMetrics(&osd, 'A', &x, &y, &w, &h, &advance));
    assert(x == g.ox && y == g.oy && w == g.w && h == g.h && advance == g.advance);
    surface memory = { .pixel1 = got, .pitch1x = 1, .pitch1y = 256 };
    assert(EwFntLoadGlyph(&osd, 'A', &memory));
    int ink = 0;
    for (int row = 0; row < g.h; row++) {
        const unsigned char *want = faces[2].blob + g.off + row * g.w;
        assert(!memcmp(got + row * 256, want, g.w));
        for (int col = 0; col < g.w; col++) ink |= want[col];
    }
    assert(ink);
    /* in neither */
    assert(!ofa_find(&faces[2], 0x4e00, &g) && !EwFntIsGlyphAvailable(&osd, 0x4e00));
    assert(!EwFntLoadGlyph(&osd, 0x4e00, &memory));
}

int main(int argc, char **argv) {
    assert(argc == 2);
    static const tg_host host = { .log = logger, .cfg_get = setting, .path = folder };
    H = &host;
    assert(!EwLoadResource(NULL, NULL));
    assert(!apply_config() && !g_at);
    for (int fc = 0; fc < FCS; fc++) {
        selected = FC_KEY[fc];
        assert(apply_config() && g_at);
        for (int i = 0; i < ATLASES; i++) assert(!!g_at[i].served == (ATLAS[i].fc == fc));
    }
#ifdef TG_FLAT
    stock_resolve();
    assert(!g_stock[0]);
    void *ui = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    assert(ui && !dlsym(RTLD_DEFAULT, ATLAS[0].name));
    int initial = 0;
    DuDisplayPortView_onConfigChanged(&initial);
    assert(initial == 1);
#else
    void *ui = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL);
    assert(ui);
#endif
    int vmt = 0, unrelated = 0;
    for (int fc = 0; fc < FCS; fc++) {
        selected = FC_KEY[fc];
        assert(apply_config());
        for (int k = 0; k < ATLASES; k++) {
            const void *stock = dlsym(ui, ATLAS[k].name);
            assert(stock);
            assert(EwLoadResource(stock, &vmt) == (ATLAS[k].fc == fc ? (const void *)&g_at[k].variant : stock));
            assert(g_stock[k] == stock);
        }
        assert(EwLoadResource(&unrelated, &vmt) == &unrelated);
    }

    int view = 0, old = 0;
    DuDisplayPortView_onConfigChanged(&view);
    DuDisplayPortView__Done(&old);
#ifdef TG_FLAT
    /* a descriptor missed while this view was opening is found on the next settings change */
    const void *found = g_stock[0];
    g_stock[0] = NULL;
    g_stock_ready = 1;
    reload_on_ui(NULL);
    stock_resolve();
    assert(g_stock[0] == found);
#else
    reload_on_ui(NULL);
#endif
    assert(view == 2 && old == -1);
    DuDisplayPortView__Done(&view);
    reload_on_ui(NULL);
    assert(view == -1);

    selected = NULL;
    assert(!apply_config() && !g_at);
    assert(EwLoadResource(g_stock[0], &vmt) == g_stock[0]);

    assert(goggles_font_init(&host) == 0);
    check_glyphs();
    return 0;
}
