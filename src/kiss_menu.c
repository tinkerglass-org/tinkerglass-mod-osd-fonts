/* KISS Ultra is a UI-only third choice. DJI receives INAV (2), never 3.
 * SPDX-License-Identifier: AGPL-3.0-or-later */
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "tg.h"
#include "kiss_config.h"

#define EXPORT __attribute__((visibility("default")))
typedef int (*value_get)(void *);
typedef void (*value_set)(void *, int);
typedef struct { void *object; value_get get; value_set set; } ew_ref;

static const tg_host *host;
static char config_path[384];
static int ready, enabled;
static value_get original_get;
static value_set original_set;
static pthread_mutex_t save_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t save_cond = PTHREAD_COND_INITIALIZER;
static int pending = -1;

void kiss_menu_sync(int on) { __atomic_store_n(&enabled, !!on, __ATOMIC_RELEASE); }

static void *save_worker(void *unused) {
    (void)unused;
    for (;;) {
        pthread_mutex_lock(&save_lock);
        while (pending < 0) pthread_cond_wait(&save_cond, &save_lock);
        int on = pending;
        pending = -1;
        pthread_mutex_unlock(&save_lock);
        if (kiss_config_write(config_path, on)) {
            TG_LOG(host, TG_WARN, "could not save KISS Ultra profile: %s", strerror(errno));
            char saved[16] = "off";
            host->cfg_get(NULL, "kiss_ultra", saved, sizeof saved);
            kiss_menu_sync(!strcmp(saved, "on"));
        }
    }
    return NULL;
}

static int profile_get(void *object) {
    int value = original_get(object);
    return value == 2 && __atomic_load_n(&enabled, __ATOMIC_ACQUIRE) ? 3 : value;
}

static void profile_set(void *object, int value) {
    if (value < 1 || value > 3) return;
    int on = value == 3;
    kiss_menu_sync(on);
    pthread_mutex_lock(&save_lock);
    pending = on;
    pthread_cond_signal(&save_cond);
    pthread_mutex_unlock(&save_lock);
    original_set(object, on ? 2 : value);
    /* 2 -> virtual 3 and virtual 3 -> 2 keep the same DJI value, so its setter
     * emits no notification. Our bound reference still changed. */
    void (*notify)(ew_ref *, int) = (void (*)(ew_ref *, int))dlsym(RTLD_NEXT, "EwNotifyRefObservers");
    if (notify) { ew_ref ref = {object, profile_get, profile_set}; notify(&ref, 0); }
}

EXPORT int DuMenuItemsDataSourceDisplayPortFcType_Size(void *self) {
    static int (*real)(void *);
    if (!real) real = (int (*)(void *))dlsym(RTLD_NEXT, "DuMenuItemsDataSourceDisplayPortFcType_Size");
    return __atomic_load_n(&ready, __ATOMIC_ACQUIRE) ? 4 : (real ? real(self) : 3);
}

EXPORT void *DuMenuItemsDataSourceDisplayPortFcType_DisplayNameForIndex(void *self, int index) {
    static void *(*real)(void *, int);
    if (!real) real = (void *(*)(void *, int))dlsym(RTLD_NEXT, "DuMenuItemsDataSourceDisplayPortFcType_DisplayNameForIndex");
    if (index == 3 && __atomic_load_n(&ready, __ATOMIC_ACQUIRE)) {
        void *(*text)(const char *) = (void *(*)(const char *))dlsym(RTLD_NEXT, "EwNewStringAnsi");
        return text ? text("KISS Ultra") : NULL;
    }
    return real ? real(self, index) : NULL;
}

/* XRef is the public EW three-pointer property binding, returned indirectly
 * on arm64. Change only this property's callbacks, leaving its stored value
 * and every non-menu user of the DJI object in the native 1/2 domain. */
EXPORT ew_ref EwNewRef(void *object, value_get get, value_set set) {
    static ew_ref (*real)(void *, value_get, value_set);
    if (!real) real = (ew_ref (*)(void *, value_get, value_set))dlsym(RTLD_NEXT, "EwNewRef");
    ew_ref ref = real ? real(object, get, set) : (ew_ref){object, get, set};
    if (!__atomic_load_n(&ready, __ATOMIC_ACQUIRE)) return ref;
    if (!original_get) original_get = (value_get)dlsym(RTLD_NEXT, "DeviceExternalFlycontrolDisplayPortFcType_OnGetValue");
    if (!original_set) original_set = (value_set)dlsym(RTLD_NEXT, "DeviceExternalFlycontrolDisplayPortFcType_OnSetValue");
    if (get && set && get == original_get && set == original_set) {
        ref.get = profile_get;
        ref.set = profile_set;
    }
    return ref;
}

int kiss_menu_init(const tg_host *h) {
    host = h;
    if (host->path(TG_PATH_KIND_CONFIG, NULL, config_path, sizeof config_path) < 0) return -1;
    pthread_t thread;
    if (pthread_create(&thread, NULL, save_worker, NULL)) return -1;
    pthread_detach(thread);
    __atomic_store_n(&ready, 1, __ATOMIC_RELEASE);
    return 0;
}
