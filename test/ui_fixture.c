// SPDX-License-Identifier: AGPL-3.0-or-later
int MxDisplayPortBFHDFont, MxDisplayPortBFAutoFont, MxDisplayPortINAVHDFont, MxDisplayPortINAVAutoFont;

void *EwLoadResource(const void *resource, const void *vmt) {
    return resource == &MxDisplayPortBFHDFont ? (void *)vmt : 0;
}
void DuDisplayPortView_onConfigChanged(void *view) { ++*(int *)view; }
void DuDisplayPortView__Done(void *view) { *(int *)view = -1; }
unsigned long EwFntOpen(const void *res) { return (unsigned long)res; }
int EwFntIsGlyphAvailable(void *handle, unsigned short code) { return handle && code == '7'; }
int EwFntLoadGlyph(void *handle, unsigned short code, void *memory) {
    return handle && code == '7' && memory;
}
int EwFntGetGlyphMetrics(void *handle, unsigned short code, int *x, int *y, int *w, int *h, int *advance) {
    *x = -1; *y = 2; *w = 10; *h = 16; *advance = 12;
    return handle && code == '7';
}
