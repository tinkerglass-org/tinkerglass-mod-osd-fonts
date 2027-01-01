/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "tg.h"
static void *mock_dlsym(void *, const char *);
#define dlsym mock_dlsym
#include "../src/kiss_menu.c"
#undef dlsym

static int native = 2, notifications, writes;
static int native_get(void *object) { (void)object; return native; }
static int other_get(void *object) { (void)object; return 77; }
static void native_set(void *object, int value) { (void)object; assert(value == 1 || value == 2); native = value; writes++; }
static ew_ref make_ref(void *object, value_get get, value_set set) { return (ew_ref){object, get, set}; }
static int native_size(void *self) { (void)self; return 3; }
static void *native_name(void *self, int index) { (void)self; assert(index >= 1 && index <= 2); return index == 1 ? "Betaflight" : "INAV"; }
static void *new_string(const char *s) { return (void *)s; }
static void notify(ew_ref *ref, int flags) { (void)flags; assert(ref->get && ref->set); notifications++; }
static void *mock_dlsym(void *unused, const char *name) {
    (void)unused;
    if (!strcmp(name, "EwNewRef")) return make_ref;
    if (!strcmp(name, "EwNewStringAnsi")) return new_string;
    if (!strcmp(name, "EwNotifyRefObservers")) return notify;
    if (!strcmp(name, "DeviceExternalFlycontrolDisplayPortFcType_OnGetValue")) return native_get;
    if (!strcmp(name, "DeviceExternalFlycontrolDisplayPortFcType_OnSetValue")) return native_set;
    if (!strcmp(name, "DuMenuItemsDataSourceDisplayPortFcType_Size")) return native_size;
    if (!strcmp(name, "DuMenuItemsDataSourceDisplayPortFcType_DisplayNameForIndex")) return native_name;
    return NULL;
}
static void content(const char *file, const char *text) { FILE *f = fopen(file, "wb"); assert(f); assert(fwrite(text, 1, strlen(text), f) == strlen(text)); assert(!fclose(f)); }
int main(int argc, char **argv) {
    assert(argc == 2);
    assert(DuMenuItemsDataSourceDisplayPortFcType_Size(NULL) == 3);
    ew_ref off = EwNewRef(&native, native_get, native_set); assert(off.get == native_get);
    ready = 1;
    assert(DuMenuItemsDataSourceDisplayPortFcType_Size(NULL) == 4);
    assert(!strcmp(DuMenuItemsDataSourceDisplayPortFcType_DisplayNameForIndex(NULL, 1), "Betaflight"));
    assert(!strcmp(DuMenuItemsDataSourceDisplayPortFcType_DisplayNameForIndex(NULL, 2), "INAV"));
    assert(!strcmp(DuMenuItemsDataSourceDisplayPortFcType_DisplayNameForIndex(NULL, 3), "KISS Ultra"));
    ew_ref ref = EwNewRef(&native, native_get, native_set);
    assert(ref.object == &native && ref.get != native_get);
    ref.set(ref.object, 3); assert(native == 2 && ref.get(ref.object) == 3 && pending == 1);
    ref.set(ref.object, 2); assert(native == 2 && ref.get(ref.object) == 2 && pending == 0);
    ref.set(ref.object, 1); assert(native == 1 && ref.get(ref.object) == 1 && pending == 0);
    assert(notifications == 3 && writes == 3);
    ref.set(ref.object, 4); assert(writes == 3);
    ew_ref other = EwNewRef(&native, other_get, native_set); assert(other.get == other_get && other.set == native_set);
    kiss_menu_sync(1); native = 2; assert(ref.get(ref.object) == 3);
    native = 1; assert(ref.get(ref.object) == 1);

    char file[512], bytes[8500];
    snprintf(file, sizeof file, "%s/osd_fonts.conf", argv[1]);
    content(file, "bf_font=dji\nkiss_ultra=off\n# keep comment\ngoggles_font=inav\nkiss_ultra=on\nother=value");
    assert(!kiss_config_write(file, 1));
    FILE *f = fopen(file, "rb"); assert(f); size_t n = fread(bytes, 1, sizeof bytes - 1, f); fclose(f); bytes[n] = 0;
    assert(!strcmp(bytes, "bf_font=dji\n# keep comment\ngoggles_font=inav\nother=value\nkiss_ultra=on\n"));
    assert(!kiss_config_write(file, 0));
    f = fopen(file, "rb"); assert(f); n = fread(bytes, 1, sizeof bytes - 1, f); fclose(f); bytes[n] = 0;
    assert(strstr(bytes, "kiss_ultra=off\n") && !strstr(bytes, "kiss_ultra=on"));
    memset(bytes, 'x', 8193); bytes[8193] = 0; content(file, bytes);
    assert(kiss_config_write(file, 1) < 0);
    struct stat st; assert(!stat(file, &st) && st.st_size == 8193);
    puts("KISS selector: three choices, virtual 3/native 2, unrelated refs, atomic save: OK");
}
