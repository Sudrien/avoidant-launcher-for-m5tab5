# Avoidant -- the launcher

A minimal launcher for the M5Stack Tab5 (ESP32-P4): pick a `.bin` on
the microSD card or a USB drive, it is written to the `app2` slot and
booted -- in the
manner of [bmorcelli/Launcher](https://github.com/bmorcelli/Launcher),
in plain ESP-IDF. Or pick an `.elf` built against the feckless ABI and
it runs at once, from the card, with app2 left as it was.

## Using it

At power-on, if `app2` holds an app, Avoidant boots it after three
seconds unless the screen is touched. Otherwise, or after a touch, it
lists the microSD card and the USB drive (FAT32 or exFAT, either or
both), then their folders and their `.bin` and `.elf` files. Plugging
or pulling one updates the list. Tap a folder to open it, a
`.bin` to install and boot it, an `.elf` to run it; *Boot app2* at the
top runs what is already there without writing anything.

A `.bin` can be either

- an app image (starts with `0xE9`), as `idf.py build` leaves in
  `build/<project>.bin`, or
- a merged image from `0x0` (`idf.py merge-bin`, the Tab5 projects'
  `_standalone.bin`): the app is found through the image's own partition
  table at `0x8000` and only that is copied.

Either way it must be built for the ESP32-P4, fit in 3 MB, and verify
after writing; otherwise nothing is booted and the menu says why.

An `.elf` is an app built against the
[feckless ABI](https://github.com/Sudrien/feckless-libs-for-m5tab5/tree/main/components/feckless_abi),
run in place: nothing is written to flash. The list shows which of two
ways it runs, read from what it imports:

- **in a box** (built with `feckless_abi_box_elf()`): RISC-V user mode,
  in one block of PSRAM the PMP grants it and nothing else, reaching
  the board only through calls Avoidant answers. A fault ends the app,
  not the launcher, and the menu comes back. Its settings are kept in
  an NVS namespace named after its file (`defeatist_boxed.app.elf` ->
  `defeatist`).
- **trusted** (ABI v1, in amber): the whole board, as before boxes.

Before it runs, *Uses* lists what its ELF would use -- files read or
written, NVS, audio, camera, network and so on -- and the paths and
file types named in it. A boxed app that ends asking for a power off
gets one; any other end comes back to the menu.

## Settings

The gear at the top right of the menu opens them:

- **Language** -- English, 简体中文, 日本語, Español, Português, Français
  or Italiano, Defeatist's seven; a tap moves to the next, and it is
  kept. Its own line is never translated: the button names the language
  in itself, and the note under it the next one.
- **Console log level** -- what reaches the USB-C port, Avoidant's and a
  running app's; WARN until set. A transfer silences it regardless.
- **Wi-Fi networks** -- add from a scan with the on-screen keyboard,
  forget, or import M5Launcher's saved networks from its
  `/config.conf` on the card (the key is found in the M5Launcher `.bin`
  it was installed from). The list is shared with the apps Avoidant
  runs.
- **Libraries** -- each module built in, its version and its licence.
- **Power off**.

Only Latin is built into the firmware's font, with every character of
Avoidant's words and its apps' (Defeatist's, Errant Moving Map's) in
all seven languages. Anything else -- a file, folder or network name in
Cyrillic, Greek, Hangul, Arabic or most of CJK, or an app's -- needs
the fonts on the card, in `/.feckless/fonts`, which the apps share; when
one is needed with the card in and the internet up, Avoidant asks
whether to download them (about 1 MB, from the feckless-libs release
the build was made against).

At boot Avoidant joins the strongest saved network in range, if any,
for NTP, and keeps the time on the Tab5's RTC, so an app run without a
network still starts from a synced clock. The radio is taken down
before an app gets the board.

## Getting back

The launcher is the `factory` app. When it boots `app2` it marks it
*new*, and the bootloader (built with app rollback on) runs a new app
once; at the next reset, finding it unconfirmed, it falls back to the
launcher. So **reset returns to Avoidant**, which boots the app again
after its countdown.

An app that confirms itself -- any ESP-IDF app built with
`CONFIG_APP_ROLLBACK_ENABLE`, which calls
`esp_ota_mark_app_valid_cancel_rollback()` -- keeps booting instead. To
get back from one, erase `otadata` from the ROM bootloader:

    esptool.py --chip esp32p4 erase_region 0xe000 0x2000

An app with an "exit to Launcher" (defeatist-music-player-for-m5tab5's,
or anything that calls `esp_ota_set_boot_partition()` on the factory
slot and restarts) lands in Avoidant's menu directly: choosing factory
erases otadata, and Avoidant only counts down to app2 when the
bootloader brought it back from app2 by rollback. It stays in the menu
across power cycles until something is booted.

## Partitions

| Name     | Type             | Offset   | Size    |
|----------|------------------|----------|---------|
| nvs      | data nvs         | 0x9000   | 20 KB   |
| otadata  | data ota         | 0xe000   | 8 KB    |
| launcher | app factory      | 0x10000  | 3 MB    |
| app2     | app ota_0        | 0x310000 | 3 MB    |
| ffat     | data fat         | 0x610000 | 9.9 MB  |
| coredump | data coredump    | 0xFF0000 | 64 KB   |

`ffat` and `coredump` are where the Tab5 projects' `app3M_fat9M_16MB`
layout puts them, so an app built for that layout finds its FAT, and
the FAT survives switching. app2 is the size of that layout's app
slots, which the projects' app-only `.bin`s are built to fit; the
launcher, which links what its `.elf` apps take from it, is the same
size (0040, 2 MB and 4 MB until then). Apps that expect a different table (SPIFFS,
a second OTA slot) will not find their data partitions.

## Serial console

The USB-C port carries a line console. Each reply ends with a line
starting `OK` or `ERR`. Paths start with the volume: `/sd/...` for the
card, `/usb/...` for the drive.

    version              Avoidant <version>, ABI feckless v<n>,
                         CONSOLE feckless <n>, then OK
    help                 the command list
    whoami               M5Stack Tab5
    echo <text>          ECHO <SHA-256 of text>: is anything else reading?
    vols                 VOL sd mounted total=<bytes> free=<bytes> |
                         VOL usb absent, one line each, then OK
    ls [dir]             D <name> | F <size> <name>, then OK; with no
                         dir, the mounted volumes (D sd, D usb)
    df [vol]             OK total=<bytes> free=<bytes>, of /sd unless /usb
    rb [-f] [-g] <dir>   receive files by YMODEM into dir (made if need be)
    sha256 <path>        OK <hex>, the file as read back from the card
    rm <path>            file or empty directory
    mkdir <path>         with parents
    install <path>       PROGRESS <done>/<total> lines, then OK
    boot                 boot app2 once
    reboot

Unasked, between commands, the console says when a card or a drive comes
or goes: `EVENT sd mounted`, `EVENT usb removed`. Never inside a reply
or a transfer. The first, just after the console starts, reports what is
already in.

### Sending files

`rb` takes a YMODEM batch, so anything that sends YMODEM works -- the web
flasher, `sz --ymodem` (lrzsz) from a terminal on the port, Tera Term,
ExtraPuTTY. Type `rb /sd/bins`, then start the send; the Tab5 asks every
second for a minute. `-g` asks for YMODEM-G, which streams without
waiting for an acknowledgement per block: much faster. It is safe
because, during a transfer, Avoidant reads the USB port's hardware
FIFO itself rather than through ESP-IDF's driver, so USB's own flow
control holds the sender back while the card is busy (the driver would
drop the bytes instead -- see feckless_console's src/console.c). A
sender that does not
know G will not start, so leave `-g` off for those.

A file that is already there stops the batch unless `-f` is given. Each
file is written as `<name>.part` and renamed when complete, so a
transfer that fails leaves nothing under the name. A name may contain
`/`, and lands in that subdirectory. YMODEM's CRC covers the cable, not
the card: `sha256 <path>` reads the file back, for comparing with the
sender's.

The console is feckless-libs' `feckless_console` (its 9030), which any
firmware can run; Avoidant adds `install`, `boot` and `reboot`
(u-avoidant-0015).

While a transfer or an install runs, the Tab5 shows what is being
written, where, and how far it has got, and the console prints no logs
(a log line would be read as protocol). That screen is the console's
only safeguard, on purpose: anyone with the cable can flash over
Avoidant itself, so a prompt would protect nothing.

## Building

ESP-IDF 6.1 or later:

    idf.py set-target esp32p4
    idf.py build
    idf.py merge-bin -o avoidant_standalone.bin

The panel, backlight, text, IO expanders, touch, USB host, the card and
the drive, and the ABI that .elf apps run on, come from
[feckless-libs-for-m5tab5](https://github.com/Sudrien/feckless-libs-for-m5tab5)'s
components, all named in `main/idf_component.yml` at feckless-libs'
`main` branch; `dependencies.lock` records the commit each build used.

exFAT is built in: feckless-libs' `fatfs` component patches this IDF's
FatFs at configure time. `CONFIG_FECKLESS_FATFS_EXFAT=n` builds FAT32
only. Apps run from the card get the card and the drive through the
feckless ABI's storage section (`feckless_abi_storage`).

Licences other than MIT: feckless-libs' `usb_host_msc` and
`usb_host_uac` are Espressif's esp-usb class drivers, Apache-2.0, with
the Tab5's fixes (their own licence files and change notes inside). The
exFAT fatfs is IDF's component (Apache-2.0) around ChaN's FatFs (a
BSD-style notice that travels with it). `components/esp_ipa` is
Espressif's ISP algorithms, vendored for the P4's pre-v3 silicon
(ESPRESSIF MIT; its VENDORED.md says why), and `camera/` holds the
camera's tuning (the same licence; its README says what changed). Ark12 in the graphics handler is SIL OFL-1.1, and so are the
glyphs of the screen's words the firmware builds in, cut from Fusion
Pixel (Ark Pixel, Cubic 11 and Galmuri); the download puts their
licences beside the fonts on the card. The panel is the rev 2 Tab5's
ST7121; a rev 1 board's ILI9881C stays dark.

MIT License; see [LICENSE](../LICENSE).
