// SPDX-License-Identifier: AGPL-3.0-or-later
#include <assert.h>
#include "../osd_fonts.c"

unsigned long EwFntOpen(const void *);
int EwFntIsGlyphAvailable(void *, unsigned short);
int EwFntLoadGlyph(void *, unsigned short, void *);
int EwFntGetGlyphMetrics(void *, unsigned short, int *, int *, int *, int *, int *);

#ifdef TG_FLAT
static void log_missing(char level, const char *component, const char *fmt, ...) {
    (void)component;
    (void)fmt;
    assert(level == TG_WARN);
}
#endif

int main(int argc, char **argv) {
    assert(argc == 2);
    assert(!EwLoadResource(NULL, NULL));
#ifdef TG_FLAT
    static const tg_host host = { .log = log_missing };
    H = &host;
    stock_resolve();
    assert(!g_stock[0]);
    void *ui = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    assert(ui && !dlsym(RTLD_DEFAULT, ATLAS_NAMES[0]));
    int initial = 0;
    DuDisplayPortView_onConfigChanged(&initial);
    assert(initial == 1);
#else
    void *ui = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL);
    assert(ui);
#endif
    stock_resolve();
    for (int k = 0; k < ATLASES; k++)
        assert(g_stock[k] && g_stock[k] == dlsym(ui, ATLAS_NAMES[k]));

    int view = 0, old = 0;
    assert(EwLoadResource(g_stock[0], &view) == &view);
    DuDisplayPortView_onConfigChanged(&view);
    DuDisplayPortView__Done(&old);
    reload_on_ui(NULL);
    assert(view == 2 && old == -1);
    DuDisplayPortView__Done(&view);
    reload_on_ui(NULL);
    assert(view == -1);

    int font, memory, x, y, w, h, advance;
    assert(EwFntOpen(&font) == (unsigned long)&font);
    assert(EwFntIsGlyphAvailable(&font, '7') && !EwFntIsGlyphAvailable(&font, '8'));
    assert(EwFntLoadGlyph(&font, '7', &memory));
    assert(EwFntGetGlyphMetrics(&font, '7', &x, &y, &w, &h, &advance));
    assert(x == -1 && y == 2 && w == 10 && h == 16 && advance == 12);
    return 0;
}
