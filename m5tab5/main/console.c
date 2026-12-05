/*
 * console.c -- see console.h.
 *
 * u-avoidant-0015: the console itself -- the line reader, the file
 * commands, YMODEM on the raw FIFO -- is feckless-libs' feckless_console
 * now (its 9030, 9031), moved there from here so an app's own .bin can
 * take files over the cable too. What is Avoidant's stays: the title,
 * the ABI line, install, boot and reboot, the work lock around volume
 * work, and the log level from the settings page.
 *
 * SPDX-License-Identifier: MIT
 */
#include "console.h"
#include "settings.h"     /* 0028 */
#include "feckless_abi.h" /* 0029 */
#include "feckless_console.h"

#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "install.h"

const char *avoidant_title(void)
{
    static char t[48];
    if (!t[0]) snprintf(t, sizeof t, "Avoidant %s", esp_app_get_description()->version);
    return t;
}

static void progress(size_t done, size_t total, void *ctx)
{
    fcon_xfer_file(ctx, done, total);
    static size_t last;
    if (done == 0 || done == total || done - last >= 256 * 1024) {
        fcon_reply("PROGRESS %u/%u", (unsigned)done, (unsigned)total);
        last = done;
    }
}

static void cmd_reboot(char *arg)
{
    (void)arg;
    fcon_reply("OK rebooting");
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
}

static void cmd_boot(char *arg)
{
    (void)arg;
    if (!install_present(NULL, 0)) { fcon_reply("ERR app2 is empty"); return; }
    fcon_reply("OK booting app2");
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_err_t e = install_boot();
    fcon_reply("ERR %s", esp_err_to_name(e));
}

static void cmd_install(char *arg)
{
    char path[FCON_LINE_MAX], err[128];
    if (!fcon_path(arg, path, sizeof path)) { fcon_reply("ERR bad path: /sd/... or /usb/..."); return; }
    const char *base = strrchr(path, '/');
    fcon_xfer_begin("Installing", path);
    bool ok = install_from_file(path, progress, (void *)(base ? base + 1 : path), err, sizeof err) == ESP_OK;
    fcon_xfer_end();
    if (ok) fcon_reply("OK installed");
    else fcon_reply("ERR %s", err);
}

esp_err_t console_start(void)
{
    static char abi[32];
    snprintf(abi, sizeof abi, "ABI feckless v%d", FECKLESS_ABI_VERSION);    /* 0029 */
    static const char *lines[] = { abi };
    static const fcon_cmd_t cmds[] = {
        { "install", "install <path>", true,  cmd_install },
        { "boot",    "boot",           false, cmd_boot },
        { "reboot",  "reboot",         false, cmd_reboot },
    };
    const fcon_config_t cfg = {
        .title = avoidant_title(),
        .version_lines = lines, .n_version_lines = 1,
        .cmds = cmds, .n_cmds = sizeof cmds / sizeof cmds[0],
        .lock = work_lock, .unlock = work_unlock,
        /* only warnings from here on: a log line in the middle of a
         * transfer is noise a host has to skip. 0028: or what the
         * settings page set */
        .log_level = (int)settings_log_level(),
        .core = -1,
        .priority = 5,
    };
    return fcon_start(&cfg);
}
