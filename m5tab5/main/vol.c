/*
 * vol.c -- see vol.h. u-avoidant-0015: feckless_console's (feckless-libs'
 * 9030), which these were moved into with the console; kept under their
 * old names for limport.c, elfrun.c and install.c.
 *
 * SPDX-License-Identifier: MIT
 */
#include "vol.h"

#include "feckless_console.h"

bool vol_path(const char *in, char *out, size_t out_len) { return fcon_path(in, out, out_len); }
bool vol_hold(const char *path, storage_id_t *id) { return fcon_hold(path, id); }
void vol_release(storage_id_t id) { fcon_release(id); }
esp_err_t vol_space(const char *path, uint64_t *total, uint64_t *free_bytes)
{
    return fcon_space(path, total, free_bytes);
}
