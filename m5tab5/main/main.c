/*
 * Avoidant for the M5Stack Tab5 -- choose a .bin on the microSD card,
 * or a USB drive, write it to app2 and boot it, in the manner of
 * bmorcelli/Launcher.
 *
 * At power-on, if app2 holds an app, it boots after a short countdown
 * unless the screen is touched. Otherwise, or after a touch, the card and
 * the drive are listed, then their folders and .bin files; tapping a .bin asks, writes and
 * boots it. An .elf -- an app built against feckless-abi-for-m5tab5 --
 * is run instead, on this board as it is, without a restart (0023). The console on the USB-C port (console.h) does the same
 * from a computer, and sends files to either.
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>

#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lcd_panel_ops.h"
#include "esp_system.h"
#include "esp_sleep.h"          /* 0059 */
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_handler.h"     /* 0035 */

#include "storage.h"
#include "storage_list.h"    /* 0057 */
#include "storage_io.h"
#include "usbhost.h"
#include "feckless_net.h"     /* 0043 */

#include "gfx.h"
#include "lcd.h"
#include "tab5io.h"
#include "touch.h"

#include "clock.h"           /* 0052 */
#include "console.h"
#include "elfrun.h"
#include "elfsym.h"           /* u-avoidant-0001 */
#include "boxns.h"            /* u-avoidant-0004 */
#include "feckless_abi.h"
#include "feckless_box_calls.h"    /* u-avoidant-0001 */
#include "feckless_umode_idf.h"
#include "feckless_umode_load.h"
#include "install.h"
#include "libversions.h"     /* 0028: generated, cmake/libversions.cmake */
#include "settings.h"        /* 0028 */
#include "i18n.h"            /* u-avoidant-0016 */
#include "fonts.h"           /* u-avoidant-0017 */
#include "vol.h"
#include "wifistore.h"       /* 0051 */
#include "wifiui.h"          /* 0051 */
#include "xfer.h"

static const char *TAG = "avoidant";

#define AUTOBOOT_MS     3000

/*
 * Phase markers, for finding a cyan screen (a DSI underrun). IDF's
 * esp_lcd logs each underrun from its ISR ("can't fetch data from
 * external memory fast enough, underrun happens"); these say what was
 * running at the time, in the same log, with a millisecond clock.
 * Warnings, so the console's WARN level lets them through. Temporary:
 * out again once the cause is found (ARCHITECTURE.md, 0013).
 */
#define PHASE(...) ESP_LOGW("phase", __VA_ARGS__)
#define BRIGHTNESS      60

/* Layout, portrait 720 x 1280. */
#define W           LCD_H_RES
#define H           LCD_V_RES
#define PAD         24
#define SCALE       3
#define TEXT_H      GFX_GLYPH_H(SCALE)
#define HEAD_H      140
#define ROW_H       88
#define FOOT_H      130
#define LIST_Y      HEAD_H
#define ROWS        ((H - HEAD_H - FOOT_H) / ROW_H)

#define C_BG        RGB(16, 18, 24)
#define C_HEAD      RGB(32, 36, 48)
#define C_TEXT      RGB(235, 235, 235)
#define C_DIM       RGB(140, 145, 160)
#define C_DIR       RGB(120, 190, 255)
#define C_BIN       RGB(255, 210, 120)
#define C_ELF       RGB(170, 225, 140)     /* 0023: runs, does not install */
#define C_TRUST     C_BIN                  /* u-avoidant-0008: a trusted .elf's line, amber */
#define C_RULE      RGB(44, 48, 60)
#define C_BTN       RGB(52, 58, 76)
#define C_GO        RGB(40, 130, 70)
#define C_BAD       RGB(220, 90, 80)

/* ---- touch: one tap at a time ------------------------------------------ */

/* Wait up to ms (forever if < 0) for a finger to touch and lift; the tap
 * is where it touched. False on timeout. */
static bool wait_tap(int *x, int *y, int ms)
{
    int64_t until = ms < 0 ? INT64_MAX : esp_timer_get_time() + (int64_t)ms * 1000;
    bool down = false;
    for (;;) {
        int tx, ty;
        bool now = touch_get(&tx, &ty);
        if (now && !down) { down = true; *x = tx; *y = ty; }
        if (!now && down) return true;
        if (!down && esp_timer_get_time() > until) return false;
        vTaskDelay(pdMS_TO_TICKS(15));
    }
}

static bool hit(int x, int y, int bx, int by, int bw, int bh)
{
    return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

/* ---- drawing ------------------------------------------------------------ */

static void text(int x, int y, const char *s, int max_w, uint16_t c)
{
    gfx_draw_text(x, y, s, SCALE, max_w, c);
}

static void text_centred(int y, const char *s, uint16_t c)
{
    int w = gfx_text_w(s, SCALE);
    text(w < W - 2 * PAD ? (W - w) / 2 : PAD, y, s, W - 2 * PAD, c);
}

static void button(int x, int y, int w, int h, const char *label, uint16_t bg)
{
    gfx_fill_rect(x, y, w, h, bg);
    int tw = gfx_text_w(label, SCALE);
    text(x + (w - tw) / 2, y + (h - TEXT_H) / 2, label, w, C_TEXT);
}

static void header(const char *title, const char *sub)
{
    gfx_fill_rect(0, 0, W, HEAD_H, C_HEAD);
    text(PAD, 28, title, W - 2 * PAD, C_TEXT);
    if (sub) gfx_draw_text_tail(PAD, 28 + TEXT_H + 18, sub, SCALE, W - 2 * PAD, C_DIM);
}

static void show(void) { gfx_blit(0, H); }

/* A message and one OK button. */
static void message(const char *title, const char *body, uint16_t c)
{
    gfx_fill_rect(0, 0, W, H, C_BG);
    header(title, NULL);
    gfx_draw_para(PAD, HEAD_H + 40, body, SCALE, W - 2 * PAD, TEXT_H + 10, 20, c);
    button(PAD, H - FOOT_H + 20, W - 2 * PAD, FOOT_H - 40, _("OK"), C_BTN);
    show();
    int x, y;
    do wait_tap(&x, &y, -1); while (!hit(x, y, 0, H - FOOT_H, W, FOOT_H));
}

/* ---- the gear and its page (0028) -------------------------------------- */

/* The gear, top right of the menu's header: a hub, eight teeth round it
 * and a hole, drawn rather than a glyph -- the fonts have none. */
#define GEAR_X      (W - PAD - 34)
#define GEAR_Y      (HEAD_H / 2)

static void draw_gear(void)
{
    for (int i = 0; i < 8; i++) {
        static const int dx[8] = { 0, 21, 30, 21, 0, -21, -30, -21 };
        static const int dy[8] = { -30, -21, 0, 21, 30, 21, 0, -21 };
        gfx_fill_circle(GEAR_X + dx[i], GEAR_Y + dy[i], 8, C_DIM);
    }
    gfx_fill_circle(GEAR_X, GEAR_Y, 25, C_DIM);
    gfx_fill_circle(GEAR_X, GEAR_Y, 10, C_HEAD);
}

/* Generous: the whole top-right square of the header. */
static bool gear_hit(int x, int y)
{
    return y < HEAD_H && x >= W - HEAD_H;
}

/* u-avoidant-0016: ESP-IDF's own names, as the log prints them, in every
 * language. */
static const struct { esp_log_level_t level; const char *name; } k_levels[] = {
    { ESP_LOG_NONE, same("None") }, { ESP_LOG_ERROR, same("Error") }, { ESP_LOG_WARN, same("Warn") },
    { ESP_LOG_INFO, same("Info") }, { ESP_LOG_DEBUG, same("Debug") },
};
#define N_LEVELS    (int)(sizeof k_levels / sizeof k_levels[0])

/*
 * The console's log level, five buttons, the one in force lit; and under
 * it the libraries this build was made from, with their versions and
 * licences, from libversions.h. A tap on a level applies it at once and
 * keeps it. Back returns to the menu.
 *
 * 0065: and Power off, beside Back: the board off from Avoidant itself,
 * which until now went off only when an app asked as it ended. Two taps
 * from the menu, the gear and this, so a stray one does not do it.
 */
/*
 * u-avoidant-0016: the language, first on the page, as Errant's and
 * Defeatist's: nothing on its line is translated -- the heading stays
 * "Language", the button names the language in itself, and the note the
 * one a tap goes to, in itself too -- so a reader who lands in one they
 * cannot read finds the top of the page and reads their own. A tap goes
 * round Defeatist's seven, and is kept (settings.h).
 */
static void power_off(void);
static void settings_page(void)
{
    const int lscale = SCALE - 1, lh = GFX_GLYPH_H(lscale) + 10;
    const int bw = (W - (N_LEVELS + 1) * PAD / 2) / N_LEVELS, bh = 80;
    const int fy = H - FOOT_H + 20, fh = FOOT_H - 40;
    const int ih = 80;
    /* u-avoidant-0016: the language's heading, button and note, then a
     * rule, then the log level as before, lower by that much */
    const int ly = HEAD_H + 30 + TEXT_H + 16;
    const int lgy = ly + ih + 16 + lh + 30;
    const int by = lgy + TEXT_H + 20;
    for (;;) {
        const esp_log_level_t cur = settings_log_level();
        gfx_fill_rect(0, 0, W, H, C_BG);
        header(_("Settings"), avoidant_title());

        text(PAD, HEAD_H + 30, same("Language"), W - 2 * PAD, C_TEXT);
        button(PAD, ly, W - 2 * PAD, ih, i18n_lang_name(i18n_lang()), C_BTN);
        {
            char next[64];
            snprintf(next, sizeof next, "%s %s", same("Next:"),
                     i18n_lang_name((i18n_lang_t)((i18n_lang() + 1) % I18N_LANG_COUNT)));
            gfx_draw_text(PAD, ly + ih + 16, next, lscale, W - 2 * PAD, C_DIM);
        }
        gfx_fill_rect(0, lgy - 16, W, 2, C_RULE);

        text(PAD, lgy, _("Console log level"), W - 2 * PAD, C_TEXT);
        for (int i = 0; i < N_LEVELS; i++)
            button(PAD / 2 + i * (bw + PAD / 2), by, bw, bh, k_levels[i].name,
                   k_levels[i].level == cur ? C_GO : C_BTN);
        int y = by + bh + 16;
        gfx_draw_text(PAD, y, _("On the USB-C port, Avoidant's and a running app's."),
                      lscale, W - 2 * PAD, C_DIM);
        y += lh;
        gfx_draw_text(PAD, y, _("Off during a transfer, whatever this says."),
                      lscale, W - 2 * PAD, C_DIM);
        y += lh + 30;

        gfx_fill_rect(0, y - 16, W, 2, C_RULE);             /* 0045 */
        text(PAD, y, _("Wi-Fi networks"), W - 2 * PAD, C_TEXT);
        y += TEXT_H + 16;
        const int iy = y;
        {   /* 0051: the saved list, Add and Forget; the import moved there */
            char lbl[96];
            const int nsaved = wifistore_count();
            snprintf(lbl, sizeof lbl, _p("Networks (%d saved)", nsaved), nsaved);
            button(PAD, iy, W - 2 * PAD, ih, lbl, C_BTN);
        }
        y += ih + 16;
        gfx_draw_text(PAD, y, _("Add from a scan, forget, or import from M5Launcher."),
                      lscale, W - 2 * PAD, C_DIM);
        y += lh + 30;

        gfx_fill_rect(0, y - 16, W, 2, C_RULE);
        text(PAD, y, _("Libraries"), W - 2 * PAD, C_TEXT);
        y += TEXT_H + 16;
        /* three columns: module, its checkout, its licence */
        const int cx1 = PAD, cx2 = W * 52 / 100, cx3 = W * 74 / 100;
        int shown = 0;
        for (int i = 0; i < LIBVERSIONS_COUNT && y + lh <= fy - 10; i++, shown++, y += lh) {
            gfx_draw_text(cx1, y, k_libversions[i][0], lscale, cx2 - cx1 - 12, C_TEXT);
            gfx_draw_text(cx2, y, k_libversions[i][1], lscale, cx3 - cx2 - 12, C_DIM);
            gfx_draw_text(cx3, y, k_libversions[i][2], lscale, W - PAD - cx3, C_DIM);
        }
        if (shown < LIBVERSIONS_COUNT) {
            char more[64];
            snprintf(more, sizeof more, _("and %d more"), LIBVERSIONS_COUNT - shown);
            gfx_draw_text(cx1, y, more, lscale, W - 2 * PAD, C_DIM);
        }

        /* 0065: Back, and Power off at its right, a third of the row */
        const int pw = (W - 3 * PAD) / 3, bkw = W - 3 * PAD - pw;
        button(PAD, fy, bkw, fh, _("Back"), C_BTN);
        button(2 * PAD + bkw, fy, pw, fh, _("Power off"), C_BAD);
        show();

        int x, ty;
        wait_tap(&x, &ty, -1);
        if (hit(x, ty, 2 * PAD + bkw - PAD / 2, H - FOOT_H, W, FOOT_H)) {
            ESP_LOGW(TAG, "power off, from the settings");
            power_off();
        }
        if (hit(x, ty, 0, H - FOOT_H, W, FOOT_H)) return;
        if (hit(x, ty, PAD, iy, W - 2 * PAD, ih)) { wifiui_page(); continue; }    /* 0051 */
        if (hit(x, ty, PAD, ly, W - 2 * PAD, ih)) {                              /* u-avoidant-0016 */
            settings_set_lang((i18n_lang_t)((i18n_lang() + 1) % I18N_LANG_COUNT));
            ESP_LOGW(TAG, "language: %s", i18n_lang_code(i18n_lang()));
            continue;
        }
        for (int i = 0; i < N_LEVELS; i++)
            if (hit(x, ty, PAD / 2 + i * (bw + PAD / 2), by, bw, bh)) {
                settings_set_log_level(k_levels[i].level);
                ESP_LOGW(TAG, "console log level: %s", k_levels[i].name);
            }
    }
}

/* ---- the card listing --------------------------------------------------- */

/* 0057: the listing is feckless_storage_handler's storage_list.h (9011):
 * one pass through FatFs, dotfiles and "System Volume Information" left
 * out, folders first and then by name. What is Avoidant's is the filter. */
static storage_list_t s_list;
#define s_ents (s_list.ents)
#define s_n    (s_list.n)
typedef storage_ent_t entry_t;
static int s_hidden;     /* .bin files here that are not apps */
/* "" is the list of volumes; otherwise a directory on one. */
static char s_dir[512] = "";

#define KIND_BIN 1
#define KIND_ELF 2         /* an .elf for the trusted path */
#define KIND_BOX 3         /* u-avoidant-0008: an .elf built for a box */

static bool is_bin(const char *n)
{
    size_t l = strlen(n);
    return l > 4 && !strcasecmp(n + l - 4, ".bin");
}

static bool is_elf(const char *n)
{
    size_t l = strlen(n);
    return l > 4 && !strcasecmp(n + l - 4, ".elf");
}

/* Folders, and the .bin and .elf files that install or run would take: a
 * project's settings saved as .bin, or another chip's firmware, is left
 * out here rather than refused after "Install?". Called with the volume
 * held. */
static int list_filter(const char *dir, const storage_ent_t *e, void *ctx)
{
    (void)ctx;
    if (e->is_dir) return 0;
    const bool elf = is_elf(e->name);
    if (!elf && !is_bin(e->name)) return STORAGE_LIST_SKIP;
    char full[800], why[96];
    snprintf(full, sizeof full, "%s/%s", dir, e->name);
    if (elf) {
        /* 0023: an .elf that is not a Tab5 app is only logged; s_hidden
         * counts .bins */
        bool boxed;
        if (!elfrun_probe(full, why, sizeof why, &boxed)) {
            PHASE("not listed: %s (%s)", e->name, why);
            return STORAGE_LIST_SKIP;
        }
        return boxed ? KIND_BOX : KIND_ELF;
    }
    if (!install_probe(full, why, sizeof why)) {
        PHASE("not listed: %s (%s)", e->name, why);
        s_hidden++;
        return STORAGE_LIST_SKIP;
    }
    return KIND_BIN;
}

static void scan(void)
{
    s_hidden = 0;
    if (!s_dir[0]) {
        /* the volumes, in storage_id_t order: the card, then the drive */
        storage_list_volumes(&s_list);
        return;
    }
    work_lock();
    storage_list_err_t err = storage_list_read(&s_list, s_dir, STORAGE_SORT_NAME, list_filter, NULL);
    work_unlock();
    if (err == STORAGE_LIST_NO_DIR) {
        /* it went away while we were in it */
        s_dir[0] = '\0';
        scan();
    }
}

static void fmt_size(char *out, size_t n, long size)
{
    if (size < 0) snprintf(out, n, "?");
    else if (size < 1024 * 1024) snprintf(out, n, "%ld KB", (size + 1023) / 1024);
    else snprintf(out, n, "%.1f MB", size / (1024.0 * 1024.0));
}

/* ---- install and boot ---------------------------------------------------- */

static void draw_progress(size_t done, size_t total, void *ctx)
{
    const char *name = ctx;
    static int last_pct = -1;
    int pct = total ? (int)((done * 100) / total) : 0;
    if (done != 0 && pct == last_pct) return;
    last_pct = pct;
    const int y = H / 2;
    gfx_fill_rect(0, HEAD_H, W, H - HEAD_H, C_BG);
    text_centred(y - 120, name, C_TEXT);
    gfx_fill_rect(PAD, y, W - 2 * PAD, 40, C_BTN);
    gfx_fill_rect(PAD, y, (int)((W - 2 * PAD) * (int64_t)done / (total ? total : 1)), 40, C_GO);
    char s[48];
    snprintf(s, sizeof s, "%d%%  (%u / %u KB)", pct, (unsigned)(done / 1024), (unsigned)(total / 1024));
    text_centred(y + 70, s, C_DIM);
    gfx_blit(HEAD_H, H);
}

static void install_and_boot(const entry_t *e)
{
    char path[800], size[24];
    snprintf(path, sizeof path, "%s/%s", s_dir, e->name);
    fmt_size(size, sizeof size, (long)e->size);

    /* ask */
    gfx_fill_rect(0, 0, W, H, C_BG);
    header(_("Install to app2?"), path);
    text_centred(H / 2 - 100, e->name, C_BIN);
    text_centred(H / 2 - 30, size, C_DIM);
    text_centred(H / 2 + 40, _("It replaces what app2 holds."), C_DIM);
    const int bw = (W - 3 * PAD) / 2, by = H - FOOT_H + 20, bh = FOOT_H - 40;
    button(PAD, by, bw, bh, _("Cancel"), C_BTN);
    button(2 * PAD + bw, by, bw, bh, _("Install"), C_GO);
    show();
    int x, y;
    for (;;) {
        wait_tap(&x, &y, -1);
        if (hit(x, y, PAD, by, bw, bh)) return;
        if (hit(x, y, 2 * PAD + bw, by, bw, bh)) break;
    }

    /* write */
    gfx_fill_rect(0, 0, W, H, C_BG);
    header(_("Installing"), path);
    show();
    char err[192];
    if (install_from_file(path, draw_progress, (void *)e->name, err, sizeof err) != ESP_OK) {
        message(_("Not installed"), err, C_BAD);       /* install.c's reason: English, as the log's */
        return;
    }

    /* boot */
    gfx_fill_rect(0, HEAD_H, W, H - HEAD_H, C_BG);
    text_centred(H / 2, _("Booting..."), C_TEXT);
    gfx_blit(HEAD_H, H);
    esp_err_t be = install_boot();
    snprintf(err, sizeof err, _("Installed, but could not boot it: %s"), esp_err_to_name(be));
    message(_("Not booted"), err, C_BAD);
}

/* ---- run an .elf in a box (u-avoidant-0001) ----------------------------- */

/*
 * An .elf built with feckless_abi_box_elf() imports feckless_abi_box_v1
 * (elfsym.c). It runs in RISC-V user mode in one block of PSRAM, the box,
 * which the PMP grants it and nothing else; every call it makes outside the
 * box is an ecall that feckless_box_calls answers, checking each pointer
 * (feckless-libs' umode branch, u-feckless-0001..0008). It runs on this task,
 * as a trusted app does, but this firmware stays itself: when the app ends --
 * returns, exits, faults, overflows its stack, or gives up on an
 * ESP_ERROR_CHECK -- the box is taken away and the menu comes back.
 */

#define BOX_STACK       (64 * 1024)
#define BOX_MARGIN      (2 * 1024 * 1024)      /* PSRAM left to this firmware */
#define BOX_MIN         (1 * 1024 * 1024)
/* u-avoidant-0005: 24 MB, was 16. Errant Moving Map's four tiles are
 * 13.1 MB and its world at boot 3.3 MB more, about 19 MB with its scratch
 * (its u-errant-0001): 16 held the tiles and little else. The margin above
 * still decides on a board with less free. */
#define BOX_MAX         (24 * 1024 * 1024)

/* How the app ended, for the message -- u-avoidant-0016: translated for
 * the screen, English for the log. */
static void box_end_text(const feckless_umode_end_t *end, bool screen, char *out, size_t len)
{
#define T(s) (screen ? _(s) : (s))
    switch (end->reason) {
    case FECKLESS_UMODE_END_EXIT:
        snprintf(out, len, T("The app ended (status %u)."), (unsigned)end->status);
        break;
    case FECKLESS_UMODE_END_FAULT:
        snprintf(out, len, T("The app stopped: %s at 0x%08x (0x%08x). The box kept it from the rest."),
                 feckless_umode_cause_name(end->mcause), (unsigned)end->pc, (unsigned)end->mtval);
        break;
    case FECKLESS_UMODE_END_STACK:
        snprintf(out, len, T("The app ran out of stack at 0x%08x."), (unsigned)end->sp_pc);
        break;
    case FECKLESS_UMODE_END_KILLED:
        snprintf(out, len, "%s", T("The app gave up. The log says why."));
        break;
    default:
        snprintf(out, len, "%s", T("The app was not run."));
        break;
    }
#undef T
}

/* u-avoidant-0003. A fault's pc, and for an access fault the address it
 * touched, as addresses in the app's ELF where they are in its image, with
 * the command that names the function and line. The box address changes
 * from load to load; the ELF address does not. addr2line needs the ELF
 * before it was stripped: elf_loader keeps it as <name>.debug when the app
 * is built with -DELF_LOADER_KEEP_DEBUG_ELF=ON. */
static void box_log_where(const feckless_umode_app_t *app, const char *name,
                          const feckless_umode_end_t *end)
{
    const uint32_t pc = end->reason == FECKLESS_UMODE_END_STACK ? end->sp_pc : end->pc;
    uint32_t at;
    if (feckless_umode_app_elf_vaddr(app, pc, &at)) {
        ESP_LOGE(TAG, "%s: pc 0x%08x is 0x%x in the ELF: riscv32-esp-elf-addr2line -fipe %s.debug 0x%x",
                 name, (unsigned)pc, (unsigned)at, name, (unsigned)at);
    } else {
        ESP_LOGE(TAG, "%s: pc 0x%08x is not in the app's code", name, (unsigned)pc);
    }
    /* mcause 5 and 7, load and store access faults, and 4 and 6, the
     * misaligned ones: mtval is the address. Anything else, it is not. */
    const uint32_t code = end->mcause & 0xfffu;
    if (end->reason == FECKLESS_UMODE_END_FAULT && code >= 4 && code <= 7) {
        if (feckless_umode_app_elf_vaddr(app, end->mtval, &at)) {
            ESP_LOGE(TAG, "%s: the address 0x%08x is 0x%x in the ELF", name, (unsigned)end->mtval, (unsigned)at);
        } else {
            ESP_LOGE(TAG, "%s: the address 0x%08x is not in the app's image%s", name, (unsigned)end->mtval,
                     (end->mtval >> 24) == 0x4f ? " (internal RAM: the launcher's, not the box's)" : "");
        }
    }
}

/* Takes image; frees it either way. */
/*
 * 0059: power off, for a boxed app that ended asking for it
 * (feckless_box_end_wish(), u-feckless-0087) -- Defeatist's Power off and
 * its low-battery power off, which a box cannot do itself: the pulse is
 * raw I2C. The PMS150 cuts the supply when P4 of the expander at 0x44 is
 * toggled, M5Unified's ten writes 50 ms apart; on battery the rail goes
 * somewhere in the loop, and on external power the controller holds it,
 * so deep sleep takes the SoC dark instead. The same as Defeatist's
 * standalone.c, its own launcher. The app saved its settings before it
 * ended. 0065: and the settings' Power off; Avoidant's own settings are in
 * NVS, written as they change, and nothing on the card is open then.
 */
#define PWROFF_PULSE_BIT    (1u << 4)
#define PWROFF_I2C_MS       (1000)

static void blank_on_restart(void);

static void power_off(void)
{
    ESP_LOGW(TAG, "powering off");
    blank_on_restart();
    i2c_master_dev_handle_t exp2 = tab5io_exp2();
    if (exp2) {
        const uint8_t setup[][2] = {
            { PI4IOE_REG_IO_DIR,     1 },     /* output        */
            { PI4IOE_REG_OUT_HIGH_Z, 0 },     /* out of high-Z */
        };
        for (size_t i = 0; i < sizeof setup / sizeof setup[0]; i++) {
            uint8_t reg = setup[i][0], val = 0;
            if (i2c_master_transmit_receive(exp2, &reg, 1, &val, 1, PWROFF_I2C_MS) != ESP_OK) continue;
            val = setup[i][1] ? (uint8_t)(val | PWROFF_PULSE_BIT) : (uint8_t)(val & (uint8_t)~PWROFF_PULSE_BIT);
            const uint8_t w[2] = { reg, val };
            (void)i2c_master_transmit(exp2, w, sizeof w, PWROFF_I2C_MS);
        }
        uint8_t reg = PI4IOE_REG_OUT_SET, out = 0;
        if (i2c_master_transmit_receive(exp2, &reg, 1, &out, 1, PWROFF_I2C_MS) == ESP_OK) {
            for (int i = 0; i < 10; i++) {
                const uint8_t v = (i & 1) ? (uint8_t)(out | PWROFF_PULSE_BIT) : (uint8_t)(out & (uint8_t)~PWROFF_PULSE_BIT);
                const uint8_t w[2] = { PI4IOE_REG_OUT_SET, v };
                (void)i2c_master_transmit(exp2, w, sizeof w, PWROFF_I2C_MS);
                vTaskDelay(pdMS_TO_TICKS(50));
            }
        }
    } else {
        ESP_LOGE(TAG, "power off: expander 0x44 not up");
    }
    esp_deep_sleep_start();
}

static void run_boxed(const char *name, uint8_t *image, size_t len)
{
    /* The stack guard's one interrupt source, out of every core's routing,
     * once and only now: from here ESP-IDF no longer panics on a stack
     * overflow in this firmware, the price of a window (feckless_umode_idf.h). */
    static bool unrouted;
    if (!unrouted) {
        feckless_umode_guard_unroute();
        unrouted = true;
    }

    /* The box: the largest PSRAM block less a margin for this firmware. */
    size_t big = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    size_t box = big > BOX_MARGIN ? big - BOX_MARGIN : 0;
    if (box > BOX_MAX) box = BOX_MAX;
    box &= ~(size_t)63;
    char err[256];          /* u-avoidant-0016: a translation's room */
    if (box < BOX_MIN) {
        heap_caps_free(image);
        snprintf(err, sizeof err, _("No room for a box: %u KB of PSRAM in one block."), (unsigned)(big / 1024));
        message(_("Not run"), err, C_BAD);
        return;
    }

    /* u-avoidant-0004: the app's NVS namespace, from its file name
     * (boxns.c); none if the name gives none, and the box then answers no
     * NVS at all. feckless_box_calls_end() forgets it. */
    char ns[BOXNS_LEN + 1];
    if (boxns_for(name, ns)) {
        const char *const one[] = { ns };
        (void)feckless_box_calls_nvs(one, 1);
        ESP_LOGI(TAG, "%s: NVS in \"%s\"", name, ns);
    } else {
        (void)feckless_box_calls_nvs(NULL, 0);
        ESP_LOGI(TAG, "%s: no NVS (its name gives no namespace this firmware does not keep)", name);
    }

    uint32_t n;
    const feckless_umode_call_t *calls = feckless_box_calls_v1(&n);
    feckless_umode_app_t *app = NULL;
    const esp_err_t e = feckless_umode_load(image, len, calls, n, (uint32_t)box, BOX_STACK, &app);
    heap_caps_free(image);                      /* relocated into the box, or not at all */
    if (e != ESP_OK) {
        snprintf(err, sizeof err, _("It would not load in a box (%s). The log names what it lacked."),
                 esp_err_to_name(e));
        message(_("Not run"), err, C_BAD);
        return;
    }

    clock_net_stop();                           /* 0053: the app starts with the radio down */
    ESP_LOGI(TAG, "running %s in a box of %u KB", name, (unsigned)(box / 1024));
    /* u-avoidant-0002: on core 1. The board came up here, on core 0, and the
     * panel's DMA restart is a core-0 interrupt every frame; a window holds
     * interrupts off on its own core, so an app computing for milliseconds
     * between host calls flashed the panel cyan on core 0. */
    const feckless_umode_end_t end = feckless_umode_app_run_on(app, 1);
    const feckless_umode_window_t *w = feckless_umode_app_window(app);
    ESP_LOGW(TAG, "%s: ended (reason %d), %u calls, %u interrupts, %u core changes", name,
             (int)end.reason, (unsigned)w->syscalls, (unsigned)w->irqs, (unsigned)w->migrations);
    /* u-avoidant-0003: what the panel says, in the log too, and where the
     * fault is in the app's ELF -- before unload, while the image is there
     * to say. The panel was the only place the cause and pc went. */
    if (end.reason != FECKLESS_UMODE_END_EXIT) {
        box_end_text(&end, false, err, sizeof err);
        ESP_LOGE(TAG, "%s: %s", name, err);
        box_log_where(app, name, &end);
    }
    box_end_text(&end, true, err, sizeof err);
    feckless_umode_unload(app);
    /* 0059: what it meant by ending, taken once, before the box's state
     * is let go, whatever the end's reason: the app ends by esp_restart(),
     * which the box answers by retiring it (KILLED). Power off is done here; back to the launcher, and an app
     * that said nothing, are the menu as before. Restart is not offered:
     * the menu is one tap from running it again. */
    const feckless_box_wish_t wish = feckless_box_calls_wish();
    feckless_box_calls_end();                   /* its files, its storage lease and hold */
    if (wish != FECKLESS_BOX_WISH_NONE) ESP_LOGI(TAG, "%s asked for %s", name,
        wish == FECKLESS_BOX_WISH_POWER_OFF ? "a power off" : wish == FECKLESS_BOX_WISH_LAUNCHER ? "the launcher" : "a restart");
    if (wish == FECKLESS_BOX_WISH_POWER_OFF) power_off();

    lcd_backlight_set(BRIGHTNESS);              /* the app may have set its own */
    clock_net_start();
    message(name, err, end.reason == FECKLESS_UMODE_END_EXIT ? C_TEXT : C_BAD);
}

/* ---- what an .elf would use (u-avoidant-0009) ---------------------------- */

/*
 * From Run?: the groups of its imports, where a boxed app keeps its
 * settings, and the paths and file types it names (elfperm.h says what
 * that can and cannot see). Paged; the whole report also goes to the log.
 */
#define USES_LINES  64
#define USES_W      72
#define USES_PITCH  (TEXT_H + 14)
#define USES_TOP    (HEAD_H + 30)
#define USES_ROWS   ((H - FOOT_H - 10 - USES_TOP) / USES_PITCH)

static elfperm_t s_perm;                         /* 1.3 KB: not on the stack */
static char s_uses[USES_LINES][USES_W];
static uint16_t s_uses_c[USES_LINES];
static bool s_uses_tail[USES_LINES];             /* a path: cut at its start */
static int s_uses_n;

static void uses_add(uint16_t c, bool tail, const char *fmt, ...)
{
    if (s_uses_n >= USES_LINES) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_uses[s_uses_n], USES_W, fmt, ap);
    va_end(ap);
    s_uses_c[s_uses_n] = c;
    s_uses_tail[s_uses_n] = tail;
    s_uses_n++;
}

static void show_uses(const entry_t *e, const char *path)
{
    gfx_fill_rect(0, 0, W, H, C_BG);
    header(_("Reading"), path);
    show();
    char err[128];
    if (elfrun_perms(path, &s_perm, err, sizeof err) != ESP_OK) {
        message(_("Not read"), err, C_BAD);
        return;
    }
    const elfperm_t *p = &s_perm;
    const bool boxed = e->kind == KIND_BOX;

    s_uses_n = 0;
    /* u-avoidant-0016: in the screen's language, and so in the log's
     * copy of the report below; the paths and types are as named. */
    if (boxed) uses_add(C_ELF, false, "%s", _("In a box. It uses:"));
    else {
        uses_add(C_TRUST, false, "%s", _("Trusted: it can reach anything."));
        uses_add(C_TRUST, false, "%s", _("What it names:"));
    }
    for (int b = 0; b < ELFPERM_GROUPS; b++) {
        const uint32_t bit = 1u << b;
        if (!(p->groups & bit)) continue;
        if (boxed && (bit == ELFPERM_NVS_R || bit == ELFPERM_NVS_W)) {
            char ns[BOXNS_LEN + 1];
            if (boxns_for(e->name, ns)) uses_add(C_TEXT, false, "%s: \"%s\"", _(elfperm_label(bit)), ns);
            else uses_add(C_DIM, false, _("%s: none allowed"), _(elfperm_label(bit)));
            continue;
        }
        uses_add(C_TEXT, false, "%s", _(elfperm_label(bit)));
    }
    if (!p->groups) uses_add(C_TEXT, false, "%s", _("The screen and touch, no more"));
    /* No write filter is set (feckless_box_calls_write_filter()): a box
     * app's writes may go anywhere on the card or the drive. */
    if (boxed && (p->groups & (ELFPERM_WRITE | ELFPERM_DELETE)))
        uses_add(C_TRUST, false, "%s", _("Its writes have no folder limit"));
    if (boxed) uses_add(C_DIM, false, "%s", _("No network: the box has none"));
    uses_add(C_DIM, false, _("%u imports (%u ungrouped)"),
             (unsigned)p->imports, (unsigned)p->other);

    if (p->npaths) {
        uses_add(C_DIM, false, "%s", _("Paths it names:"));
        for (uint32_t i = 0; i < p->npaths; i++) uses_add(C_TEXT, true, "%s", p->paths[i]);
        if (p->paths_more) uses_add(C_DIM, false, _("and %u more"), (unsigned)p->paths_more);
    } else {
        uses_add(C_DIM, false, "%s", _("Names no path on a volume"));
    }
    if (p->nexts) {
        uses_add(C_DIM, false, "%s", _("File types it names:"));
        char line[USES_W] = "";
        for (uint32_t i = 0; i < p->nexts; i++) {
            /* 31 characters a line at this scale */
            if (strlen(line) + 1 + strlen(p->exts[i]) > 31) {
                uses_add(C_TEXT, false, "%s", line);
                line[0] = 0;
            }
            if (line[0]) strcat(line, " ");
            strcat(line, p->exts[i]);
        }
        if (line[0]) uses_add(C_TEXT, false, "%s", line);
        if (p->exts_more) uses_add(C_DIM, false, _("and %u more"), (unsigned)p->exts_more);
    }

    ESP_LOGI(TAG, "%s uses:", e->name);
    for (int i = 0; i < s_uses_n; i++) ESP_LOGI(TAG, "  %s", s_uses[i]);

    const int pages = (s_uses_n + USES_ROWS - 1) / USES_ROWS;
    const int bw = (W - 3 * PAD) / 2, by = H - FOOT_H + 20, bh = FOOT_H - 40;
    for (int page = 0;;) {
        gfx_fill_rect(0, 0, W, H, C_BG);
        char sub[320];
        if (pages > 1) snprintf(sub, sizeof sub, "%s  (%d/%d)", e->name, page + 1, pages);
        else snprintf(sub, sizeof sub, "%s", e->name);
        header(_("Uses"), sub);
        for (int r = 0; r < USES_ROWS && page * USES_ROWS + r < s_uses_n; r++) {
            const int i = page * USES_ROWS + r, y = USES_TOP + r * USES_PITCH;
            if (s_uses_tail[i]) gfx_draw_text_tail(PAD, y, s_uses[i], SCALE, W - 2 * PAD, s_uses_c[i]);
            else text(PAD, y, s_uses[i], W - 2 * PAD, s_uses_c[i]);
        }
        button(PAD, by, bw, bh, _("Back"), C_BTN);
        if (pages > 1) button(2 * PAD + bw, by, bw, bh, _("More"), C_BTN);
        show();
        int x, y;
        for (;;) {
            wait_tap(&x, &y, -1);
            if (hit(x, y, PAD, by, bw, bh)) return;
            if (pages > 1 && hit(x, y, 2 * PAD + bw, by, bw, bh)) break;
        }
        page = (page + 1) % pages;
    }
}

/* ---- run an .elf (0023) -------------------------------------------------- */

/*
 * Read it into PSRAM and hand it to feckless_abi_run(), on this task: the
 * app's app_main() runs here, with the main task's stack. It finds the
 * board up -- the panel, touch, the USB port with the card's and drive's
 * mass storage on it -- and initialises it again as it would at boot,
 * which feckless-abi v0.2.0's libraries allow. The console and storage
 * keep running under it.
 *
 * If the ELF will not load (a symbol this ABI lacks, another ABI
 * version), nothing of it has run and the menu comes back. If its
 * app_main() returns, its own tasks have the board: this task goes.
 */
static void run_elf(const entry_t *e)
{
    char path[800], size[24];
    snprintf(path, sizeof path, "%s/%s", s_dir, e->name);
    fmt_size(size, sizeof size, (long)e->size);

redraw:
    gfx_fill_rect(0, 0, W, H, C_BG);
    header(_("Run?"), path);
    text_centred(H / 2 - 100, e->name, C_ELF);
    text_centred(H / 2 - 30, size, C_DIM);
    text_centred(H / 2 + 40, _("Runs now, from the card. app2 is kept."), C_DIM);
    char abi[32];
    snprintf(abi, sizeof abi, same("feckless ABI v%d"), FECKLESS_ABI_VERSION);
    text_centred(H / 2 + 100, abi, C_DIM);
    /* u-avoidant-0008: which way, from the list's look at its imports */
    if (e->kind == KIND_BOX)
        text_centred(H / 2 + 170, _("In a box, kept from the rest."), C_ELF);
    else
        text_centred(H / 2 + 170, _("Trusted: the whole board."), C_TRUST);
    /* u-avoidant-0009: Cancel, Uses, Run */
    const int bw = (W - 4 * PAD) / 3, by = H - FOOT_H + 20, bh = FOOT_H - 40;
    button(PAD, by, bw, bh, _("Cancel"), C_BTN);
    button(2 * PAD + bw, by, bw, bh, _("Uses"), C_BTN);
    button(3 * PAD + 2 * bw, by, bw, bh, _("Run"), C_GO);
    show();
    int x, y;
    for (;;) {
        wait_tap(&x, &y, -1);
        if (hit(x, y, PAD, by, bw, bh)) return;
        if (hit(x, y, 2 * PAD + bw, by, bw, bh)) {
            show_uses(e, path);
            goto redraw;
        }
        if (hit(x, y, 3 * PAD + 2 * bw, by, bw, bh)) break;
    }

    gfx_fill_rect(0, 0, W, H, C_BG);
    header(_("Loading"), path);
    show();
    uint8_t *image = NULL;
    size_t len = 0;
    char err[192];
    if (elfrun_load(path, &image, &len, draw_progress, (void *)e->name, err, sizeof err) != ESP_OK) {
        message(_("Not run"), err, C_BAD);
        return;
    }

    /* u-avoidant-0001: the loaded image decides. 0008: if the file changed
     * since the list read it, say so -- the screen said the other thing. */
    const bool boxed = elfsym_imports(image, len, ELFSYM_BOX_MARK);
    if (boxed != (e->kind == KIND_BOX)) {
        ESP_LOGW(TAG, "%s: listed as %s, loaded as %s; running it as loaded", e->name,
                 e->kind == KIND_BOX ? "boxed" : "trusted", boxed ? "boxed" : "trusted");
    }
    if (boxed) {
        run_boxed(e->name, image, len);
        return;
    }

    clock_net_stop();      /* 0053: the app starts with the radio down */
    ESP_LOGI(TAG, "running %s (%u bytes)", path, (unsigned)len);
    int ret = feckless_abi_run(image, len);
    if (ret == 0) {
        ESP_LOGI(TAG, "%s: app_main() returned; its tasks have the board", e->name);
        vTaskDelete(NULL);
    }
    heap_caps_free(image);
    snprintf(err, sizeof err, _("It would not load (%d). The log names the symbol it lacked."), ret);
    message(_("Not run"), err, C_BAD);
}

/* ---- the menu ------------------------------------------------------------ */

static void up_dir(void)
{
    char *slash = strrchr(s_dir, '/');
    if (!slash || slash == s_dir) s_dir[0] = '\0';   /* /sd -> the volumes */
    else *slash = '\0';
}

/* While the console is writing, say so -- what, where, how far -- and
 * nothing else. Taps are ignored: the computer is driving. */
static void show_xfer(void)
{
    xfer_t x;
    uint32_t g = xfer_get(&x), drawn = g - 1;
    int64_t last = 0;
    while (x.active) {
        int64_t now = esp_timer_get_time();
        if (g != drawn && now - last > 150 * 1000) {
            gfx_fill_rect(0, 0, W, H, C_BG);
            header(x.what, x.where);
            text_centred(H / 2 - 160, _("From the computer on USB-C"), C_DIM);
            text_centred(H / 2 - 90, x.name[0] ? x.name : _("waiting for the sender..."), C_BIN);
            const int y = H / 2;
            gfx_fill_rect(PAD, y, W - 2 * PAD, 40, C_BTN);
            if (x.total)
                gfx_fill_rect(PAD, y, (int)((W - 2 * PAD) * (int64_t)x.done / (int64_t)x.total), 40, C_GO);
            char s[64];
            if (x.total) snprintf(s, sizeof s, "%d%%  (%llu / %llu KB)", (int)(x.done * 100 / x.total),
                                  (unsigned long long)(x.done / 1024), (unsigned long long)(x.total / 1024));
            else snprintf(s, sizeof s, "%llu KB", (unsigned long long)(x.done / 1024));
            text_centred(y + 70, s, C_DIM);
            show();
            drawn = g;
            last = now;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
        g = xfer_get(&x);
    }
    touch_swallow();
}

static bool xfer_active(void)
{
    xfer_t x;
    xfer_get(&x);
    return x.active;
}

/* ---- the fonts on the card (u-avoidant-0017) ----------------------------- */

/* A download's result, from fonts_poll() in the wait below, for the menu
 * to show: English keys, translated where drawn. */
static const char *s_fonts_head, *s_fonts_body;

/*
 * Download fonts?, in the screen's language: every character of every
 * translation is built in (uifont), this screen's among them. Full
 * screen, as Install? is; the two answers along the foot, Not now at the
 * left. What is missing is a name's -- a file's, a folder's, a
 * network's, or an app's -- since the screen's own words are built in.
 */
static void fonts_prompt(void)
{
    gfx_fill_rect(0, 0, W, H, C_BG);
    header(_("Download fonts?"), NULL);
    char size[160];
    snprintf(size, sizeof size, _("About %u KB, saved to the SD card."), fonts_missing_kb());
    const int lh = TEXT_H + 10;
    const int rows = gfx_para_rows(_("Some names need fonts from the internet."), SCALE, W - 2 * PAD);
    gfx_draw_para(PAD, HEAD_H + 40, _("Some names need fonts from the internet."), SCALE,
                  W - 2 * PAD, lh, rows, C_TEXT);
    gfx_draw_para(PAD, HEAD_H + 40 + rows * lh + 30, size, SCALE, W - 2 * PAD, lh, 4, C_DIM);
    const int bw = (W - 3 * PAD) / 2, by = H - FOOT_H + 20, bh = FOOT_H - 40;
    button(PAD, by, bw, bh, _("Not now"), C_BTN);
    button(2 * PAD + bw, by, bw, bh, _("Download"), C_GO);
    show();
    int x, y;
    for (;;) {
        wait_tap(&x, &y, -1);
        if (hit(x, y, PAD, by, bw, bh)) {
            ESP_LOGI(TAG, "fonts: not now");
            fonts_not_now();
            return;
        }
        if (hit(x, y, 2 * PAD + bw, by, bw, bh)) {
            ESP_LOGI(TAG, "fonts: download asked for");
            fonts_download();
            return;
        }
    }
}

/* A tap, or false when a card or drive came or went, or the console
 * started writing -- u-avoidant-0017: or the fonts loaded changed (the
 * menu is redrawn with them), a download ended, or the fonts prompt
 * should come up. */
static bool tap_or_change(int *x, int *y, uint32_t *gen)
{
    uint32_t loaded = gfx_font_loaded();
    for (;;) {
        if (wait_tap(x, y, 500)) return true;
        if (xfer_active()) return false;
        uint32_t g = storage_generation();
        if (g != *gen) { *gen = g; return false; }
        if (fonts_poll(&s_fonts_head, &s_fonts_body)) return false;
        if (gfx_font_loaded() != loaded) {
            gfx_font_wanted_clear();    /* what was missed may be there now */
            return false;
        }
        if (fonts_should_ask()) return false;
    }
}

static void menu(void)
{
    int page = 0;
    bool rescan = true;
    uint32_t gen = 0;
    for (;;) {
        if (xfer_active()) { show_xfer(); rescan = true; }
        if (s_fonts_head) {             /* u-avoidant-0017 */
            message(_(s_fonts_head), _(s_fonts_body), C_TEXT);
            s_fonts_head = s_fonts_body = NULL;
        }
        if (fonts_should_ask()) fonts_prompt();
        if (rescan) {
            gen = storage_generation();
            PHASE("scan %s ...", s_dir[0] ? s_dir : "(volumes)");
            scan();
            PHASE("scan done, %d entries", s_n);
            page = 0;
            rescan = false;
        }

        char app[64] = "";
        PHASE("read app2 header and NVS ...");
        bool have_app = install_present(app, sizeof app);
        PHASE("read done");
        /* row 0 is "boot app2" when there is one; the files follow */
        int extra = have_app ? 1 : 0;
        int pages = (s_n + extra + ROWS - 1) / ROWS;
        if (pages < 1) pages = 1;
        if (page >= pages) page = pages - 1;

        gfx_fill_rect(0, 0, W, H, C_BG);
        header(avoidant_title(), s_dir[0] ? s_dir : _("microSD and USB"));
        draw_gear();                    /* 0028 */
        for (int r = 0; r < ROWS; r++) {
            int i = page * ROWS + r - extra;
            int y = LIST_Y + r * ROW_H;
            if (i < -1 || (i == -1 && !have_app) || i >= s_n) break;
            if (i == -1) {
                gfx_fill_rect(0, y, W, ROW_H - 2, RGB(28, 52, 36));
                char s[160];
                snprintf(s, sizeof s, _("Boot app2: %s"), app);
                text(PAD, y + (ROW_H - TEXT_H) / 2, s, W - 2 * PAD, C_TEXT);
            } else {
                const entry_t *e = &s_ents[i];
                if (e->is_dir) {
                    char s[300];
                    if (!s_dir[0]) {
                        /* a volume: its label, "microSD" or "USB" */
                        snprintf(s, sizeof s, "%s", e->label ? e->label : e->name);
                    } else {
                        snprintf(s, sizeof s, "%s/", e->name);
                    }
                    text(PAD, y + (ROW_H - TEXT_H) / 2, s, W - 2 * PAD, C_DIR);
                } else {
                    char sz[64], n[24];
                    fmt_size(n, sizeof n, (long)e->size);
                    /* u-avoidant-0008: an .elf says how it would run */
                    if (e->kind == KIND_BOX) snprintf(sz, sizeof sz, _("box %s"), n);
                    else if (e->kind == KIND_ELF) snprintf(sz, sizeof sz, _("trusted %s"), n);
                    else snprintf(sz, sizeof sz, "%s", n);
                    int sw = gfx_text_w(sz, SCALE);
                    text(PAD, y + (ROW_H - TEXT_H) / 2, e->name, W - 3 * PAD - sw,
                         is_elf(e->name) ? C_ELF : C_BIN);
                    text(W - PAD - sw, y + (ROW_H - TEXT_H) / 2, sz, sw, C_DIM);
                }
            }
            gfx_fill_rect(0, y + ROW_H - 2, W, 2, C_RULE);
        }
        if (s_n == 0)
            text(PAD, LIST_Y + (have_app ? ROW_H : 0) + 30,
                 s_dir[0] ? _("No folders or apps here.") : _("No microSD card or USB drive."),
                 W - 2 * PAD, C_DIM);
        if (s_hidden && page == pages - 1) {
            char note[128];
            snprintf(note, sizeof note, _p("%d .bin files here are not ESP32-P4 apps", s_hidden), s_hidden);
            int rows = s_n + extra - page * ROWS;     /* rows on this, the last, page */
            int ny = LIST_Y + rows * ROW_H + 30;
            if (s_n == 0) ny += TEXT_H + 30;            /* under "No folders or apps here." */
            if (ny + TEXT_H < H - FOOT_H) text(PAD, ny, note, W - 2 * PAD, C_DIM);
        }

        /* Up, Prev, Next, Rescan */
        const int bw = (W - 5 * PAD) / 4, by = H - FOOT_H + 20, bh = FOOT_H - 40;
        const char *labels[4] = { _("Up"), _("Prev"), _("Next"), _("Rescan") };
        bool on[4] = { s_dir[0] != '\0', page > 0, page < pages - 1, true };
        for (int b = 0; b < 4; b++)
            button(PAD + b * (bw + PAD), by, bw, bh, labels[b], on[b] ? C_BTN : C_RULE);
        char pg[24];
        snprintf(pg, sizeof pg, "%d / %d", page + 1, pages);
        text(W - PAD - gfx_text_w(pg, SCALE), by - TEXT_H - 8, pg, W, C_DIM);
        PHASE("blit the menu ...");
        show();
        PHASE("blit done");

        int x, y;
        if (!tap_or_change(&x, &y, &gen)) { rescan = true; continue; }
        if (gear_hit(x, y)) { settings_page(); continue; }     /* 0028 */
        if (y >= by) {
            int b = (x - PAD) / (bw + PAD);
            if (b < 0 || b > 3 || !on[b]) continue;
            if (b == 0) { up_dir(); rescan = true; }
            if (b == 1) page--;
            if (b == 2) page++;
            if (b == 3) rescan = true;
            continue;
        }
        if (y < LIST_Y || y >= LIST_Y + ROWS * ROW_H) continue;
        int i = page * ROWS + (y - LIST_Y) / ROW_H - extra;
        if (i == -1 && have_app) {
            install_boot();
            message(_("Not booted"), _("app2 could not be marked to boot."), C_BAD);
        } else if (i >= 0 && i < s_n) {
            if (s_ents[i].is_dir) {
                size_t l = strlen(s_dir);   /* "" + "/sd", or "/sd" + "/bins" */
                if (l + 1 + strlen(s_ents[i].name) < sizeof s_dir) {
                    snprintf(s_dir + l, sizeof s_dir - l, "/%s", s_ents[i].name);
                    rescan = true;
                }
            } else if (is_elf(s_ents[i].name)) {
                run_elf(&s_ents[i]);
                rescan = true;
            } else {
                install_and_boot(&s_ents[i]);
                rescan = true;
            }
        }
    }
}

/* ---- restarting ---------------------------------------------------------- */

/*
 * On every esp_restart() -- booting app2, "reboot", the console's boot:
 * the panel off and the backlight down first.
 *
 * Between the reset and the next app's panel init (about 1.9 s for the
 * player) nothing drives the DSI link, and the panel shows cyan. Seen on
 * a Tab5 after cancelling autoboot and going on to boot app2 (0013's
 * markers: no "underrun happens" anywhere, so not the scanout starving).
 * DISPOFF holds the glass dark until the next app's init sends DISPON;
 * the backlight off covers the reset itself.
 */
static void blank_on_restart(void)
{
    PHASE("restart: panel off");
    lcd_backlight_set(0);
    if (lcd_panel()) esp_lcd_panel_disp_on_off(lcd_panel(), false);
}

/* ---- power-on ------------------------------------------------------------ */

/* app2 boots unless the screen is touched within AUTOBOOT_MS -- when a
 * reset brought us back out of it. When an app exited to us on purpose,
 * or app2 has never been booted, straight to the menu. */
static void autoboot(void)
{
    char app[64];
    if (!install_present(app, sizeof app)) return;
    if (!install_came_back_by_reset()) { PHASE("autoboot: not back by reset, to the menu"); return; }
    int64_t start = esp_timer_get_time();
    for (;;) {
        int left = AUTOBOOT_MS - (int)((esp_timer_get_time() - start) / 1000);
        if (left <= 0) break;
        gfx_fill_rect(0, 0, W, H, C_BG);
        header(avoidant_title(), NULL);
        text_centred(H / 2 - 120, _("Booting"), C_DIM);
        text_centred(H / 2 - 50, app, C_BIN);
        char s[48];
        snprintf(s, sizeof s, _("in %d"), (left + 999) / 1000);
        text_centred(H / 2 + 20, s, C_DIM);
        text_centred(H / 2 + 160, _("Touch the screen for the menu"), C_TEXT);
        show();
        int x, y;
        if (wait_tap(&x, &y, left < 250 ? left : 250)) { PHASE("autoboot: touched, to the menu"); return; }
        if (xfer_active()) return;      /* a computer is sending: stay */
    }
    install_boot();
}

void app_main(void)
{
    /* 0035: NVS through feckless_nvs_handler, which erases a partition
     * it cannot use, as this did -- and marks NVS up for the apps: the
     * ABI's nvs section hands them its calls but not nvsh_init(). */
    nvsh_init();

    /* 0055: everything in NVS, every app's namespace, on the console at
     * boot -- text values shown (escaped, 160 bytes at most), binary ones
     * as a size and a hash -- so a setting that went missing can be told
     * from one that is there under another name. The listing is INFO;
     * its tag is raised for it and put back to the console's level. */
    esp_log_level_set("nvs_handler", ESP_LOG_INFO);
    nvsh_log(NULL, true);
    esp_log_level_set("nvs_handler", settings_log_level());

    /* u-avoidant-0016: the translations, inflated before anything draws,
     * and the language they are drawn in, from NVS. */
    i18n_init();
    i18n_set_lang(settings_lang());

    /*
     * 0026: the line to start reading a log from, as Lothesome's 0005
     * has it -- above is the ROM, the bootloader and IDF's startup, below
     * is this program -- with what it was built from, so a log can be
     * matched to a tree, and the ABI its .elf apps must be built for.
     * A warning, so the console's WARN level lets it through. 0056: after
     * 0055's NVS listing, which holds secrets, so everything from this
     * line down can be shared and nothing above it should be.
     */
    {
        const esp_app_desc_t *d = esp_app_get_description();
        ESP_LOGW(TAG, "=== Avoidant === %s, IDF %s, built %s %s, feckless ABI v%d",
                 d->version, d->idf_ver, d->date, d->time, FECKLESS_ABI_VERSION);
    }

    ESP_ERROR_CHECK(tab5io_init());     /* bus, expanders, LCD_RST/TP_RST released */
    esp_lcd_panel_handle_t panel;
    ESP_ERROR_CHECK(lcd_init(&panel));
    ESP_ERROR_CHECK(gfx_init(panel, LCD_H_RES, LCD_V_RES));
    if (touch_init(tab5io_bus(), LCD_H_RES, LCD_V_RES) != ESP_OK)
        ESP_LOGE(TAG, "no touch controller found");
    gfx_fill_rect(0, 0, W, H, C_BG);
    show();
    lcd_backlight_set(BRIGHTNESS);
    esp_register_shutdown_handler(blank_on_restart);

    /* The USB host before storage: storage registers mass storage as a
     * class with it, which is refused once the port is up. Then the port,
     * which powers the USB-A socket. The card and the drive mount on
     * storage's own poll task, and remount as they come and go. */
    ESP_ERROR_CHECK(usbhost_init(tab5io_exp2()));
    storage_io_init();
    static const storage_usb_t usb = {
        .register_class = usbhost_register_class,
        .set_power      = usbhost_set_power,
        .powered        = usbhost_powered,
    };
    ESP_ERROR_CHECK(storage_init(&usb));
    /* 0043: the network, as storage: this firmware brings it up for the
     * apps it runs (feckless-libs' 6005) -- the saved networks, Defeatist's
     * list, which Errant reads too; USB Ethernet's class, before the port
     * comes up, with the configuration selector 0042 set here, so a
     * Realtek adapter enumerates in CDC-ECM; the radio's task. Nothing is
     * powered: an app sets its policy and asks for the radio. */
    {
        const feckless_net_start_t net = {
            .exp2                  = tab5io_exp2(),
            .usb_register_class    = usbhost_register_class,
            .usb_set_config_select = usbhost_set_config_select,
            .nvs_ns                = NULL,           /* u-avoidant-0012: the shared, app-neutral store */
            .migrate_from_ns       = "defeatist",    /* the launcher's old "defeatist" list, moved once */
        };
        feckless_net_start(&net);
    }
    clock_start();      /* 0052: the RTC to the clock, and NTP to the RTC */
    usbhost_start();

    if (console_start() != ESP_OK) ESP_LOGE(TAG, "no serial console");

    PHASE("autoboot");
    autoboot();
    PHASE("menu");
    clock_net_start();      /* 0053: autoboot did not take us out */
    menu();
}
