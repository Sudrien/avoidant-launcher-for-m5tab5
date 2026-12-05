/*
 * console.h -- line commands on the USB-C port, including sending files
 * to the card.
 *
 * u-avoidant-0015: feckless-libs' feckless_console (its 9030) is the
 * console -- the commands, YMODEM, the EVENT lines; feckless_console.h
 * lists them -- and this adds Avoidant's own:
 *
 *   version                 "Avoidant <version>", "ABI feckless v<n>"
 *                           (0029: the .elf apps it runs), "CONSOLE
 *                           feckless <n>", then OK
 *   install <path>          write that .bin to app2, with
 *                           "PROGRESS <done>/<total>" lines; OK when it
 *                           verified
 *   boot                    boot app2 (once; a reset comes back here)
 *   reboot                  restart the launcher
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "esp_err.h"

/* "Avoidant <version>": the build's version -- the tag CI built, or
 * `git describe` locally (esp_app_desc_t.version). */
const char *avoidant_title(void);

/* Takes over the USB-Serial/JTAG's input and starts the console task. */
esp_err_t console_start(void);
