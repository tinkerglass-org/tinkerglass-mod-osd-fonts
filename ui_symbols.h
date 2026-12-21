// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <dlfcn.h>
#include "tg.h"

/* N3 loads UI libraries with RTLD_LOCAL. Keep the smaller native lookup on G3. */
#ifdef TG_FLAT
#include "tg_sym.h"
#define UI_NEXT(fn) tg_sym_next(#fn, (const void *)fn)
#define UI_RESOURCE(name) tg_sym(name)
#else
#define UI_NEXT(fn) dlsym(RTLD_NEXT, #fn)
#define UI_RESOURCE(name) dlsym(RTLD_NEXT, name)
#endif
