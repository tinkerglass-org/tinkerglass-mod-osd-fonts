// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "tg.h"
#include "tg_sym.h"

/* The N3 loads the UI libraries with RTLD_LOCAL, where a plain dlsym finds nothing. tg_sym tries
 * dlsym first, which is all the Goggles 3 needs. NULL = search after this library: a hook's own
 * address may belong to another mod that exports the same function. */
#define UI_NEXT(fn) tg_sym_next(#fn, NULL)
#define UI_RESOURCE(name) tg_sym(name)
