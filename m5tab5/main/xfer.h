/*
 * xfer.h -- what the console is doing to the card, for the screen.
 *
 * The console sets it as a transfer or an install goes; ui_task reads a
 * copy and shows it, so whoever is at the Tab5 can see that a computer is
 * writing, what, and how far it has got. That is the whole of the
 * console's "permission": anyone with the cable could flash over Avoidant
 * anyway (README).
 *
 * u-avoidant-0015: the state is feckless_console's (feckless-libs' 9030),
 * which keeps it for any firmware's screen; these are its old names.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "feckless_console.h"

typedef fcon_xfer_t xfer_t;

static inline uint32_t xfer_get(xfer_t *out) { return fcon_xfer_get(out); }
