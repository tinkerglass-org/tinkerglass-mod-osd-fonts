// SPDX-License-Identifier: AGPL-3.0-or-later
#include <assert.h>
#include <stddef.h>
#include <dlfcn.h>

/* This earlier definition preempts references to the exported hook inside the mod. */
void *EwLoadResource(const void *resource, const void *vmt) {
    (void)resource;
    (void)vmt;
    return NULL;
}

int main(int argc, char **argv) {
    assert(argc == 3);
    void *mod = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL);
    assert(mod && dlopen(argv[2], RTLD_NOW | RTLD_LOCAL));
    void *(*load)(const void *, const void *) = dlsym(mod, "EwLoadResource");
    int resource = 0;
    assert(load && load != EwLoadResource);
    assert(load(&resource, &resource) == &resource);
}
