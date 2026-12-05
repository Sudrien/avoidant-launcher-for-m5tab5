# ARCHITECTURE.md

What Avoidant is -- Duplicitous until 0032 -- and why it got that way. The rules for writing a
patch are in `CLAUDE.md`; this file is the record. Entries are in the
order they were written. Where a later one contradicts an earlier one,
the later one is what happened.

## The 0000 series, toward v0.1.0

- **0001** Duplicitous: a minimal launcher for the Tab5. The menu, the
  install into `app2`, booting it once by way of app rollback, and the
  line console with Launcher's READY/ACK framing for `put`. Its own SD
  mount (`main/sd.c`).
- **0002** Move the firmware to m5tab5/, and the web flasher into web/.
- **0003** standards.md: what a firmware needs to be included.
- **0004** standards.md: binaries named for themselves, not the board.
- **0005** standards.md: ESP-IDF 6.1, what inclusion gets you, and a
  request form.
- **0006** m5tab5: build and release workflow, like
  unprofitable-mahjong's. The version shown is the build's.
  *On a Tab5* (43caad9, ESP-IDF 6.1): bootloader, panel (ST7121) and
  touch (ST7123 at 0x55) came up; the card did not mount --
  `diskio_sdmmc: sdmmc_read_blocks failed (0x104)` four times, then
  `vfs_fat_sdmmc: failed to mount card (1)`, and on the retry
  `gpio: conflict found for GPIO[42]`. An exFAT card under a FAT32-only
  FatFs, and `sd.c`'s retry not releasing the slot.
- **0007** m5tab5: USB drives and exFAT, through
  feckless_storage_handler. exFAT from the player's
  `cmake/exfat.cmake`; `sd.c` replaced by the storage handler (`/sd`,
  `/usb`); USB host from feckless_drivers; the player's patched
  `usb_host_msc`; console paths start with the volume.
  *On a Tab5* (6f6ae47, ESP-IDF 6.1): `tab5_storage: microSD mounted
  at /sd` -- SDHC/SDXC, 236012 MB, 40000 kHz, 4-bit. USB drive not yet
  tried.
- **0008** CLAUDE.md: numbered patches in series, like
  defeatist-music-player-for-m5tab5's; no binaries handed over; this
  file, with the series so far.
- **0009** m5tab5: files to the card by YMODEM, and sha256. `put`
  (Launcher's READY/ACK framing) is replaced by `rb [-f] [-g] <dir>`, a
  YMODEM batch receiver written from Forsberg's reference (`ymodem.c`,
  no IDF in it), so terminals' `sz`, Tera Term and the web flasher can
  all send; `-g` is YMODEM-G. `sha256 <path>` reads a file back (vendored
  SHA-256: Mbed TLS 4 dropped the legacy header). No overwriting without
  `-f`; `.part` until complete. A transfer screen on the Tab5, and the
  autoboot countdown stops when one starts. Considered and not taken:
  an on-device approval prompt (the cable can reflash anyway), ZMODEM
  (lrzsz is GPL; NuttX's port is ~3,700 lines), Kermit (no browser
  library), USB mass storage (for later: it takes the console off the
  port). `m5tab5/test/ymodem/run.sh` runs the receiver on the host
  against lrzsz's sz: 15 checks pass -- YMODEM and -G, an empty file,
  1 MB + 1, refusing and replacing, a transfer cut at 500 KB leaving
  nothing behind.
- **0010** web: step 4, files to the Tab5's card or drive. The page asks
  `version` (Duplicitous only; Launcher is told apart), sends
  `rb -g[f] <dir>`, then YMODEM-G from `web/ymodem.js` on the raw bytes
  of the same session, reads the Tab5's verdict, checks each file with
  `sha256`, and with the box ticked runs `install` and `boot`. Source:
  the firmware chosen in step 1 (a merged image; `install` takes those)
  or files from the computer. `m5tab5/test/ymodem/send.mjs` runs
  ymodem.js under Node against the receiver on the host: 20 checks pass,
  C and G -- an empty file, 100 bytes, 1 MB + 1, a subdirectory,
  refusing and replacing, refusing `../`. The page itself was run in
  headless Chromium against a fake Web Serial port whose console handed
  `rb` to the same receiver: two files sent and read back, the refusal
  reported with the Tab5's reason, `-f` replacing, `../` refused. That
  run found Send never enabled at load, fixed here. Not yet run against
  a Tab5.
- **0011** m5tab5: rb reads the USB FIFO itself, so YMODEM-G cannot
  overrun. *0010 on a Tab5* (2c75cac): `READY ymodem-g /sd/bins`, then
  `ERR bad block at 9216 bytes (0 files completed)`. Not a second
  program on the port: ESP-IDF's USB-Serial/JTAG driver empties the
  64-byte FIFO into its 4 KB ring buffer on every packet and drops what
  does not fit (`usb_serial_jtag.c`, `xRingbufferSendFromISR()`
  unchecked, in 5.5 and 6.1 alike), after USB has already acknowledged
  it -- so a stream nothing paces is lost the first time the card stalls
  on a write. 0009's README said the link "does not drop bytes"; at the
  driver it does. Now `rb` masks the receive interrupt, takes what the
  ring buffer holds, and reads the FIFO directly until the transfer
  ends; unread bytes make the hardware NAK, and the host waits. Built
  with 5.5.1 and 6.1.
- **0012** m5tab5: install erases as it writes. *On a Tab5*: a cyan
  strobe between loading the `.bin` and the install's progress bar.
  That window is `esp_ota_begin(dest, len)`, which erased the image's
  whole length in one call before the first write; IDF's DSI driver
  says an underrun can turn the panel blue, and flash erases hold the
  cache the panel's DMA competes with. Taken as the likely cause, not a
  proven one -- defeatist's "cyan flash" history is six patches against
  the wrong mechanism -- so the test is `idf.py monitor` during an
  install: `underrun happens` lines during the strobe confirm it, none
  means look elsewhere. Now `OTA_WITH_SEQUENTIAL_WRITES`: a sector
  erased ahead of each write. Not taken from the suggestion this came
  with: erasing the rest of app2 after the image (useless -- nothing
  reads past the image -- and the same stall again), `vTaskDelay()`
  between erases (the stall is inside each one), and
  `CONFIG_SPI_FLASH_AUTO_SUSPEND` (only for flash chips IDF lists; this
  one, 0x184046, is not known to be among them).
- **0013** m5tab5: phase markers for the cyan screen. *On a Tab5*: a cyan
  screen after touching to cancel the autoboot countdown -- no flash
  erase in that path, so not 0012's mechanism. Between the touch and the
  menu come flash reads (`install_present()`: app2's header, NVS), the
  card scan, and a full-screen blit (1.8 MB PSRAM to PSRAM while the
  panel scans out of PSRAM). Rather than guess -- defeatist's cyan flash
  was none of the six things patched -- `PHASE()` lines (`W (...) phase:`)
  now bracket each, so `idf.py monitor` shows which one the `underrun
  happens` lines fall inside. If none appear at all, it is not an
  underrun. Temporary; removed by the patch that fixes the cause.
- **0014** m5tab5: the panel off before every restart. *0013 on a Tab5*
  (b032786): autoboot, `touched, to the menu` at 5089 ms, the scan, the
  app2 read and the menu's blit all done by 5162 ms -- and no
  `underrun happens` line anywhere in the log, so the cyan is not the
  scanout starving. The next thing in the log is a software reset into
  app2 (the player, whose panel is up 1.9 s later). Between a reset and
  the next app's panel init nothing drives the DSI link; taken as the
  cyan. A shutdown handler now turns the backlight off and sends DISPOFF
  on every `esp_restart()`; the next app's init sends DISPON. Not yet
  confirmed: the markers stay, with a `restart: panel off` line added,
  until a Tab5 shows the gap dark.
- **0015** m5tab5: an app's "exit to Launcher" goes straight to the menu.
  The player's Exit to Launcher (`launcher_exit_to_launcher()`) sets the
  factory slot to boot and restarts; Duplicitous then counted down and
  booted the player again. IDF erases otadata when factory is chosen, so
  app2 has no record afterwards, whereas a reset out of app2 comes back
  by rollback with app2 recorded ABORTED. The countdown now runs only in
  that second case. No change needed in the apps: the same call returns
  to bmorcelli/Launcher. A side effect, on purpose: after exiting to
  Duplicitous, power-cycling stays in Duplicitous until something is
  booted again.
- **0016** m5tab5: .bin files that are not apps are not listed. A
  project that saved its settings as `.bin` put files on the card that
  the menu offered to install, refused only after "Install to app2?"
  with "not an ESP image". The header checks (app image or merged image,
  ESP32-P4, fits app2) are now `locate()` in install.c, shared by
  `install_from_file()` and a new `install_probe()` that reads a few
  dozen bytes; the menu's scan calls it for each `.bin` and leaves out
  what fails, saying "N .bin files here are not an ESP32-P4 app" on the
  last page and logging each with its reason (`phase: not listed: ...`).
  The console's `install` still refuses them as before.
- **0017** Storage notices for the flasher. The console tells the host,
  unasked, when a card or a drive comes or goes (`EVENT sd mounted`,
  `EVENT usb removed`), from the console task between commands, so
  never inside a reply or a YMODEM transfer; its first look reports
  what is already in. `vols` answers with both volumes' state and space.
  The page keeps a storage line in step 4 from `VOL` and `EVENT` lines,
  in any session and in "Show its output"; "Check storage" asks; Send
  asks `vols` first and refuses a volume that is not in, or too full.
  The page sees notices only while it has the port open: it does not
  hold it open between actions, because flashing needs it. Tested in
  headless Chromium against the fake port: the storage line after
  Check storage, the USB drive absent and then too full, and `EVENT`
  lines in the output view (one split across two reads) updating the
  line and the volume menu.
- **0018** A test that nothing else is reading the port. On Linux two
  programs can hold one serial port, and each USB read goes to whichever
  asks first -- a terminal or `idf.py monitor` left open takes pieces of
  the Tab5's replies (it was the first suspect for 0010's failure, wrongly
  then, but it would fail a transfer the same way). `echo <text>` answers
  `ECHO <sha256 of text>`: a hash, so it shows the Tab5 got the whole
  token, not that something echoed it. The page sends eight random
  64-hex tokens and checks each hash; any missing or damaged answer is
  reported as a shared port, with what to close. It runs before every
  Send, and as "Test the port" in step 4. In headless Chromium against
  the fake port: 8 of 8 alone; with a fake second reader taking every
  third 16-byte chunk, caught in the first round, by the button and by
  Send.
- **0019** web: a shared port caught at the first question. *0018 on a
  Tab5* (00317a7), with `idf.py monitor` also open: the two programs
  split every reply a few bytes at a time -- the page read
  `Dulicit0317a7`, `uplicitous 00317a7`, `DOK`; the monitor read the
  rest -- so `version` never came back whole, the page asked for 20 s,
  blamed Duplicitous, and never reached the echo test. Every `version`
  answer from Duplicitous ends with a line `OK`; an `OK` with no whole
  version line before it is bytes gone missing. One helper,
  `askVersion()`, now serves Send, Check storage and Test the port, and
  two such rounds stop it with the shared-port message. In headless
  Chromium with a fake reader taking single bytes at random: caught in
  about 6 s, by the button and by Send. The same log shows 0015 and 0017
  working: `phase: autoboot: not back by reset, to the menu`, and
  `EVENT sd mounted` at boot.
- **0020** web: same file skipped, different file replaced. *0019 on a
  Tab5* (8bdb166): with the monitor still open the first try stopped
  after `version` (the page got an `E` of the first `ECHO`); the second,
  alone, passed 8 of 8, `vols` showed the card (87 GB free), and `rb`
  refused `lothesome_v0.3.0-pre1_..._standalone.bin` as already there
  -- from an earlier send that had worked. Asked: check the SHA-256,
  and replace without asking if it differs. The page now asks `sha256`
  for each file before sending: the same hash is reported "already
  there, identical" and not sent (install and boot still follow); any
  other answer sends it, with `rb -gf`, and the read-back reports "new"
  or "replaced". The free-space check counts only what is sent. The
  "Replace files that are already there" box is gone. `rb` without
  `-f` still refuses for terminals. In headless Chromium: two files
  sent, sent again (nothing sent), one changed (only it sent, and the
  new one on the volume).
- **0021** Launcher off the flasher. bmorcelli/Launcher takes files only
  by its own `flash firmware <name> <size>` framing (READY, raw bytes,
  ACK per 2 KB), not by `rb`/YMODEM, `sha256` or `echo`, so step 3 (talk
  to Launcher) and the pinned download in pages.yml went; step 4 is now
  step 3. A Tab5 still running Launcher answers `version`, and the page
  says it cannot take files. What was learned from it, kept here from
  the CLAUDE.md notes this removed: Launcher 2.9.1's
  `Launcher-m5stack-tab5.bin` is a whole image from 0x0 (0xFF to 0x2000,
  chip ID 18), 1603072 bytes, SHA-256 506b02a4...b0a8, its table
  nvs/otadata/app0 at 0x10000/coredump, and it reworks the partition
  table as it installs apps; its console (src/serial_console.cpp) is
  always on, prints "Press the button to enter the Launcher!" every
  500 ms while waiting to boot an app, and answers `version` with
  "Launcher <version>". On hardware, its first boot after other
  firmware logged `E (278) M5GFX: M5Tab5 display panel was not detected`
  and ran dark until the next reset -- likely the I/O expanders keeping
  the previous firmware's state through a chip-only reset.
  Duplicitous was already in deps.yml's list (since 0002); with
  m5tab5/dependencies.lock now committed, `tools/depcheck.py m5tab5`
  reads it: the feckless components checked against their tags here,
  the registry ones unreachable from a session. The vendored
  `components/usb_host_msc` is not in the lock, so it is not checked.
- **0022** CLAUDE.md: what was learned, and what is planned. A "Learned
  on hardware" list under m5tab5/ (the USB-Serial/JTAG driver dropping
  bytes, the two kinds of cyan, factory erasing otadata, a shared port,
  the exFAT card, the temporary markers); a summary of step 3's
  conversation with the console under web/; and "Planned, not built" --
  first, "flash standalone" and "flash with the Duplicitous launcher"
  side by side -- with what has not yet been seen on a Tab5.
- **0023** m5tab5: .elf apps, run without a restart. Built against
  feckless-abi-for-m5tab5 v0.2.0, which now pins feckless_drivers and
  feckless_graphics_handler for this firmware (main's manifest names it
  in their place). The menu lists `.elf` files beside `.bin`s, in green,
  if the header says 32-bit RISC-V shared object, 4 MB or less
  (`elfrun.c`). Tapping one asks "Run?", reads it into PSRAM, and hands
  it to `feckless_abi_run()` on the main task. The app's `app_main()`
  runs there and initialises the board again, which the ABI's v0.5.10
  and v0.2.8 libraries allow. Its USB classes register late, and the
  port's power is cycled so the card reader and drive enumerate again
  with them. The console and storage keep running underneath. An ELF
  that will not load (a symbol outside the ABI, another ABI version)
  brings the menu back with the log naming the symbol; an app whose
  `app_main()` returns leaves the board to its own tasks, and the main
  task deletes itself. sdkconfig.defaults gains esp_elf's PSRAM load,
  memory protection off, the 256 KB L2 and `CONFIG_UAC_FREQ_NUM_MAX=8`
  for an app's USB microphone: `rm sdkconfig`. Built with ESP-IDF 5.5.1
  and the component manager off, with the drivers' and graphics
  handler's unreleased commits; the image is 1,269 KB, inside the
  launcher's 2 MB. Not on a Tab5.
- **0024** m5tab5: feckless-abi v0.2.1. 0023's v0.2.0 named
  feckless-graphics-handler v0.2.8, which was tagged without the change
  that lets lcd_init() and gfx_init() run a second time: a .elf app
  would have stopped at its lcd_init(). v0.2.1 names v0.2.9, which has
  it. Touches main/idf_component.yml: the lock re-resolves (0023's was
  not committed; this one should be). Not built.
- **0025** m5tab5: feckless-abi v0.2.2. *0024 on a Tab5*: the card
  mounted, Lothesome's .elf listed and ran, and esp_elf refused it --
  `E ELF: Can't find common feckless_abi_v1`, `esp_elf_relocate: -88`.
  The ABI's table registered the version symbol under the name
  "FECKLESS_ABI_SYMBOL" (an unexpanded stringize); v0.2.2 registers it
  as feckless_abi_v1. The menu came back as it should after a failed
  load. Touches main/idf_component.yml: commit the lock. Not built.
- **0026** m5tab5: a `===` line first in the log. `=== Duplicitous ===`,
  the version, IDF, build date and time, and the feckless ABI version,
  as Lothesome's 0005 has it -- a warning, so the console's level lets
  it through. And feckless-abi v0.2.3, whose check deletes an ELF that
  fails it. *0025 on a Tab5*: `feckless_abi_v1` was found, and
  Lothesome's .elf refused on `Can't find common dsps_fft2r_fc32_arp4_`
  -- esp-dsp not linked into that ELF, which a failed build had left
  behind. Built with ESP-IDF 5.5.1 and the component manager off.
- **0027** m5tab5: feckless-abi v0.2.4. *0026 on a Tab5*: the `===`
  line came first (`=== Duplicitous === v0.1.0-8-g77633e5, IDF
  v6.1-829-g9a97f6c54ec, ... feckless ABI v1`), the card mounted, and
  Lothesome's .elf -- a good build -- was refused again on
  `Can't find common dsps_fft2r_fc32_arp4_`. elf_loader 2.0.0 looks a
  relocation against the ELF's own esp-dsp entry point up in this
  firmware's table. Nothing here changes: v0.2.4 links apps with
  -Bsymbolic so they make no such relocation, and checks for it. The
  .elf must be rebuilt against v0.2.4. Not built.
- **0028** m5tab5: the gear, and a settings page under it. A gear at the
  top right of the menu's header (drawn: a hub, eight teeth and a hole)
  opens it. First the console log level -- None, Error, Warn, Info,
  Debug, the one in force lit -- applied at once, kept in NVS
  (`duplicitous`/`loglevel`, `settings.c`), and set by `console_start()`
  in place of the fixed WARN; it covers a running .elf app's logs too,
  and a transfer still silences everything while it runs. Under it the
  libraries the build was made from, with version and licence:
  `cmake/libversions.cmake`, Lothesome's, writing libversions.h at
  configure time from the lock, the vendored `components/` (usb_host_msc
  1.3.0) and the Ark Pixel font. And feckless-abi v0.2.5, whose apps
  carry their own esp_app_desc_t. *0027 on a Tab5*: Lothesome's .elf
  ran from the card under Duplicitous, at 40 fps; only its warnings
  reached the console (the WARN this patch makes a setting), and its
  `===` line gave Duplicitous's version as its own (v0.2.5's fix).
  Built with ESP-IDF 5.5.1 and the component manager off: 1,272 KB, 15
  libraries listed. Not on a Tab5.
- **0029** web, m5tab5: apps on the flasher. pages.yml fetches each
  project's newest release's `.elf` beside its `_standalone.bin`, and
  lists it in firmware/index.json with `kind: elf` and the feckless ABI
  version it refers to -- if it is an app: a 32-bit RISC-V shared object,
  as elfrun.c asks, so a debug `build/<project>.elf` is left out with a
  warning. Step 3 gains a third source, "An app for Duplicitous", which
  fetches the .elf, checks its SHA-256 against the index and sends it, to
  `apps` unless another folder was typed. Any .elf sent, published or
  from the computer, is checked first: an app, and for the ABI the
  Tab5's Duplicitous runs, which `version` now says on a second line,
  `ABI feckless v1` (console.h). An older Duplicitous says nothing; the
  page sends and says so. standards.md describes the optional .elf.
  Tested: the index script on a release folder holding Lothesome's app
  ELF, its debug ELF and a .bin (the app listed with abi 1, the debug
  ELF left out); the page in headless Chromium against that index (step
  1 the .bin alone, step 3 the app, choosing it moves the folder to
  `apps`, no page errors); the ABI test on the same three files in
  Node; the firmware built with ESP-IDF 5.5.1 and the component manager
  off. Not on a Tab5, and not deployed.
- **0030** m5tab5: the feckless libraries from feckless-libs-for-m5tab5
  v0.2.0. `main/idf_component.yml` names feckless_abi, feckless_drivers,
  feckless_graphics_handler and feckless_storage_handler there, each by
  `path:`, all at v0.2.0, in place of feckless-abi v0.2.5 (which pinned
  the drivers and graphics handler) and feckless-storage-handler v0.1.0.
  The code is the same: v0.2.0 imported those tags unchanged, so this is
  still ABI v1 and Lothesome's .elf runs as before. The READMEs,
  standards.md, CLAUDE.md and the flasher's link name the new
  repository. Built with ESP-IDF release/v6.1 (9a97f6c) and the
  component manager off, against feckless-libs at v0.2.0 (2edea9f):
  `duplicitous.bin binary size 0x135030 bytes`. `dependencies.lock` not
  updated. Not on a Tab5.
- **0031** m5tab5: feckless-libs v0.3.0, which takes what was vendored
  here. `main/idf_component.yml` names v0.3.0 for the four feckless
  components, and adds fatfs (exFAT, in place of cmake/exfat.cmake,
  cmake/idfcopy.cmake and tools/enable_exfat.sh, deleted, with the
  .gitignore line for components/fatfs), usb_host_msc (the same patched
  1.3.0 that was components/usb_host_msc, deleted), usb_host_uac (the
  drivers' registry pin until v0.2.0) and feckless_abi_storage, the ABI's
  storage section: .elf apps that call feckless_abi_require_storage() get
  the card and the drive, and FatFs, from Duplicitous. TAB5_NO_EXFAT is
  CONFIG_FECKLESS_FATFS_EXFAT=n now. The README, CLAUDE.md and
  libversions.cmake's notes follow; the planned item for vendored
  components in the dependency check goes, there being none. Built with
  ESP-IDF release/v6.1 and the component manager off, against
  feckless-libs v0.3.0: `fatfs (feckless): exFAT`, no warnings,
  duplicitous.bin 0x137290 bytes, feckless_abi_storage_v1 in it.
  `dependencies.lock` not updated. After applying: delete
  m5tab5/components/fatfs and build/, and `rm sdkconfig`. Not on a Tab5.
- **0032** Duplicitous is Avoidant, and the repository
  avoidant-launcher-for-m5tab5: two Tab5 projects starting with D were
  one too many. The project is `avoidant`, so the image is avoidant.bin
  and the releases' files `avoidant_<tag>_m5tab5*`; the console answers
  `version` with `Avoidant <version>`, and the screen's title, the log's
  `===` line and the licences page say Avoidant. The flasher's Pages
  address is https://sudrien.github.io/avoidant-launcher-for-m5tab5/,
  and its links, pages.yml's and deps.yml's project lists and
  depreport.py's link follow the repository. Kept: the NVS namespace
  `duplicitous`, so a Tab5 updated from Duplicitous keeps its settings
  and its record of app2; and the flasher still takes a `Duplicitous
  <version>` answer as this launcher's, for a Tab5 not yet updated.
  This file's entries before this one keep the old name. Built with
  ESP-IDF release/v6.1 and the component manager off: avoidant.bin
  0x1372c0 bytes, holding "Avoidant %s" and the namespace "duplicitous".
  The page's script parses (node --check); its name tests take
  "Avoidant v0.2.0" and "Duplicitous v0.1.9" as the launcher, "Launcher
  2.9.1" only as Launcher. Not on a Tab5, and the page not deployed.
- **0033** Aimless Moving Map is Errant Moving Map
  (errant-moving-map-for-m5tab5, its 0042), and the dependency check's
  paths. pages.yml's and deps.yml's project lists and standards.md's
  example name it. deps.yml also had three projects' locks at the top of
  the repository, where none is since each moved its firmware into
  m5tab5/ -- Lothesome's 0044, Defeatist's 8059, Errant's 0039 -- so the
  weekly report read nothing for them; all five are `<repo>:m5tab5`
  now. And CLAUDE.md's planned "Flash with the Avoidant launcher" named
  the NVS namespace `minilauncher`; it is `duplicitous` (install.c).
  Run here: tools/depcheck.py on each of the four from its m5tab5/,
  Defeatist's dependencies.lock.idf6 found by itself -- each read, its
  git dependencies up to date (the registry is not reachable from a
  session, so those were not checked).
- **0034** spurious-stardict-reader-for-m5tab5 in pages.yml's and
  deps.yml's project lists: its releases' firmware on the flasher, and
  its lock (m5tab5/) in the weekly report. It was in neither, which is
  how it was missed when the others moved to feckless-libs; its 0017
  moves it. Run here: tools/depcheck.py on its m5tab5/, the lock read.
- **0035** m5tab5: feckless-libs v0.4.1, and the ABI's nvs section.
  All the feckless components at v0.4.1; feckless_nvs_handler and
  feckless_abi_nvs (feckless-libs' 4003, 4004) beside them. app_main()
  brings NVS up with `nvsh_init()` in place of its own
  `nvs_flash_init()` -- the same erase of an unusable partition -- which
  is also what tells the section's calls NVS is up: an .elf app such as
  Unprofitable Mahjong's (its 0101) keeps its game and settings in its
  own namespace. install.c and settings.c keep calling NVS directly.
  Built with ESP-IDF v6.1 and the component manager off: 0x137370
  bytes, no warnings. Not on a Tab5.
- **0036** m5tab5: the ABI's camera section. feckless_abi_camera and
  feckless_camera (feckless-libs' 4005), so an .elf app reads the
  camera -- Unprofitable Mahjong's Scan a code. The camera runs under
  this firmware's build, so it carries what Mahjong's does: the sensor,
  the ISP's controller, AWB and colour correction in sdkconfig.defaults,
  Mahjong's tuning file in camera/, and its esp_ipa in components/ for
  silicon before v3. Avoidant never opens the camera itself. Built with
  ESP-IDF v6.1 and the component manager off: 0x173e70 bytes (0x3cb00
  more; 27% of the 2 MB partition free), the camera's and nvs's tables
  and version symbols in the link. Not on a Tab5.
- **0037** m5tab5: what an .elf app runs under. The main task's stack
  16 KB (8 KB was the menu's), since an app's app_main() runs on it and
  Unprofitable Mahjong's game loop has 16 KB in its own firmware; and
  CONFIG_SPIRAM_XIP_FROM_PSRAM, so a flash write -- an app's NVS save --
  no longer stalls this firmware's code while the app calls into it,
  which flashed Mahjong's panel cyan until its own firmware turned it
  on. Built as 0036: 0x175060 bytes. On a Tab5, the second shows at
  boot as esp_psram's lines that the instructions and rodata were copied
  to SPIRAM. Not on a Tab5 yet.
- **0038** Records 0035-0037 on a Tab5. *On a Tab5*: Unprofitable
  Mahjong's .elf (its 0101, against feckless-libs v0.4.1) run from the
  card through Avoidant with 0035-0037. NVS both ways through the nvs
  section: a game in progress restored after a reboot. The camera
  section: a replay code from the website read off the camera and
  decoded, quirc running in the ELF, and recognised as a game in
  progress. No cyan flash on a save yet (0037's XIP), over a short
  session; Mahjong saves on every move, so longer play is the test. As
  reported; no log was quoted, so the boot's esp_psram lines for XIP
  are still to be seen. Documentation only.
- **0039** m5tab5: feckless-libs v0.5.0. Every feckless component at
  v0.5.0, whose storage section is version 2 (its 5003), with FatFs's
  fast seek -- so CONFIG_FATFS_USE_FASTSEEK=y here, without which the
  section fails configure -- and whose core list has 45 more names (its
  5002) for the ports to come: Spurious StarDict Reader next. Built with
  ESP-IDF v6.1 and the component manager off: 0x1784c0 bytes, no
  warnings, CONFIG_FATFS_USE_FASTSEEK in sdkconfig.h. Not on a Tab5.
- **0040** m5tab5: launcher and app2 3 MB each, from 2 MB and 4 MB. The
  ABI's network section (0041) needs the launcher to link the network
  handler, esp_hosted, lwIP, HTTP and TLS, and put it 0x1cec0 past 2 MB
  (-Os would fit it with 57 KB left, before Defeatist's HTTPS); app2
  becomes the size of the projects' own 3 MB app slots, which their
  app-only .bins are built for. Both still end at 0x610000, so ffat and
  coredump are where they were and the internal FAT survives. A table
  change: flash the merged image from 0x0, which writes the new table
  (and, as any merged image, NVS); what app2 held is gone, to be
  installed again. Built as 0041.
- **0041** m5tab5: feckless-libs v0.6.0, and the ABI's network section.
  feckless_abi_network and feckless_network_handler (feckless-libs'
  6004), so an .elf app gets Wi-Fi, USB Ethernet, sockets and HTTP --
  Errant Moving Map's (its 0043); and v0.6.0's drivers in the core list
  (6002). The network runs under this firmware's configuration, so
  sdkconfig.defaults has the handler's esp_hosted preset and memory
  settings, as Errant's has them, WebSockets and the hardware ECDSA
  signer off, which the section holds both sides to, and 28 lwIP
  sockets, Defeatist's. Avoidant does not start the network; an app's
  wifi_init() does. Built with ESP-IDF v6.1 and the component manager
  off: 0x21cec0 bytes in 0040's 3 MB, 30% free; the four sections'
  version symbols in the link; one warning, in esp_hosted's own
  eh_host_sta_fsm.c. Not on a Tab5.
- **0042** m5tab5: an RTL8152 enumerates in its CDC-ECM configuration,
  and 0040-0041 on a Tab5. *On a Tab5*: Errant Moving Map's .elf (its
  0043, 0044) run from the card in 0040's 3 MB launcher, 0041's network
  section in it -- the radio up from the app's `wifi_init()` (`tab5_wifi:
  radio up`), a scan, the portal's access point and DHCP server, and the
  radio down; the RX8130, the BMI270 and the GNSS on the core list's
  I2C and UART. Ethernet's class registered late, and the port cycled
  for it (`class registered late: cycling VBUS`); the attached RTL8152
  enumerated again, in its vendor configuration (`No ECM interface found
  for device VID: 0BDA, PID: 8152`), since nothing had set the drivers'
  configuration selector -- Errant's 0045 sets it, and so does this, at
  boot, with the network handler's `ethcfg_select()`, so an adapter
  attached at boot is ready for any app. Built with ESP-IDF v6.1 and the
  component manager off. Not on a Tab5.
- **0043** m5tab5: the network is this firmware's, as storage is.
  `feckless_net_start()` (feckless-libs' 6005) after storage and before
  the USB port: the saved networks (Defeatist's list, which Errant reads
  too), USB Ethernet's class with the configuration selector 0042 set,
  the radio's task. Ethernet no longer registers after the port is up,
  so an app's start does not cycle VBUS; nothing is powered until an app
  sets its policy and asks for the radio. Replaces 0042's own selector
  call, which this does. An app built before 6005 (Errant's 0043-0045)
  calls the inits itself and finds them no-ops. Built with ESP-IDF v6.1
  and the component manager off: 0x21d180 bytes. Not on a Tab5.
- **0044** m5tab5: Mbed TLS's hardware ECDSA verifier off. *0043 on a
  Tab5*, with Errant Moving Map's .elf (its 0046): `feckless_net:
  network up to be asked for` at boot; USB Ethernet's class installed
  before the port came up and no `class registered late`; the RTL8152
  asked for its CDC-ECM configuration (`0bda:8152: asking for
  configuration 2`) and up on DHCP before any app (`ecm: address
  192.168.1.125, gateway 192.168.1.254`); Errant's HTTPS request over
  it answered (`range 0+127: HTTP 404`, the build it remembered gone
  from the server). Each TLS handshake logged `E
  psa_crypto_driver_esp_ecdsa: ECDSA peripheral not supported on this
  chip revision` -- 0041 turned off the signer, as the network section
  asks, but not the verifier, which Errant's and Defeatist's
  sdkconfig.defaults also turn off. Now off. And SNTP never started for
  Errant on the cable, which was up before Errant set its hooks:
  feckless-libs' 6006. Built with ESP-IDF v6.1 and the component
  manager off. Not on a Tab5.
- **0045** m5tab5: Wi-Fi networks from M5Launcher, on the settings page.
  The apps Avoidant runs take their saved networks from Avoidant
  (`feckless_net_start()`, the `defeatist` namespace, 0043), so a network
  M5Launcher knew was entered once there and once here. "Import from
  M5Launcher" reads `/config.conf` from the card or the drive and saves
  each secured network with `wifistore_save()`. Its passwords are
  AES-128-CBC under a key M5Launcher's CI builds into its firmware, which
  is not published, so the key is found, not stored: every printable run
  in a `.bin` that carries Launcher's IV mark (`LauncherWifiKey!`) is a
  candidate, and the right one decrypts every entry to valid PKCS#7 over
  printable text. This is Defeatist's `launcher_import.c`, moved here --
  it read the key from the factory partition, and Avoidant now holds that
  slot, so it reads it from a file: any `.bin` of 64 KB to 8 MB in the
  top folder or two folders down, on the volume the config was on and
  then the other. `limport_core.c` has no ESP-IDF in it (its AES
  tables are Defeatist's; the JSON reader is a small one for
  config.conf's shape, so cJSON and a registry dependency stay out);
  `limport.c` is the files and the volumes. Two things differ from
  Defeatist's: a 64-hex PSK is 80 bytes encrypted and its buffer was 64,
  so the PSK branch there could never run (`LI_CT_MAX` is 80); and a
  candidate that straddled a 4096-byte read was tested cut short (its
  `carry` was set only after the run had been ended), so a key that did
  was missed. A wrong key fails the padding of the last block 255 times
  in 256 for one block's work, then every entry is tested. Not measured:
  with a config of one network a wrong key can in principle pass both,
  and the network is saved with a wrong password; entering it again
  replaces it.
  Tested: `make -C m5tab5/test/limport` runs `limport_core.c` under ASan
  and UBSan against a config.conf (pretty and minified, escapes, a
  surrogate pair, an open network, a 33-byte SSID, a PSK) and stand-in
  .bins made by Python's `cryptography` package, for a 36-character key
  (cut to 16) placed over a 4096-byte boundary and a 9-character one
  (cycled): the key found at read sizes from 1 byte to the whole file,
  none found in a file without it, damaged and nested JSON refused;
  98 checks, twice, none failing. `limport.c` compiled with
  `-Wall -Wextra -Werror` against stub headers, not built; main.c's
  edits read, not compiled. No manifest or sdkconfig change. Not on a
  Tab5, and not run on a real M5Launcher config.conf or image: the
  format is as Defeatist's comments describe it.
- **0046** m5tab5: the device's HTTPS certificate is this firmware's.
  Defeatist's ELF will not make its own (its 8070 survey; feckless-libs'
  8004), so this firmware gives the network section's four new names and
  has what they need. The ABI the apps run on is unchanged (v1); the
  names are additions to the network section.
  **Needs feckless-libs v0.8.0, which is not tagged yet: this patch
  cannot configure until it is** (every pin is a tag, and the tag the 8000
  series leads to is the one that has 8004 and 8005). All fourteen feckless
  pins move together from v0.6.2 to v0.8.0, the one tag `feckless_abi`
  checks for. What that crosses, from the libraries' own notes: the core
  list's additions (7002, `esp_ota_set_boot_partition` and four more), the
  image section and `feckless_image_handler` (7004-7010, none used here),
  the nvs migration table and `wifi_request_apply()` (additions to
  components this firmware uses), and the 8000s: the crypto section (8003,
  not linked here -- it is about to shrink to hashing and nothing needs it
  yet), `feckless_https_*` (8004) and the mDNS responder (8005). Per
  Defeatist's 8069 the changes to the components used are additions;
  nothing here was changed to match.
  `main/idf_component.yml` is a manifest change: **`dependencies.lock`
  re-resolves on the next build, and the diff wants reading** -- the
  pins, and the new registry dependency `espressif/mdns` that
  `feckless_network_handler` now brings (a range, `>=1.8.0`, which the
  lock will turn into a version).
  `sdkconfig.defaults` gains `CONFIG_ESP_HTTPS_SERVER_ENABLE=y`:
  `feckless_https_start()` is `httpd_ssl_start()` behind the device's
  certificate, and esp_https_server builds nothing without it. **`rm
  sdkconfig` before the next build.** The line that says it took is an
  absence: `feckless_abi_network` warns at configure time without it
  ("CONFIG_ESP_HTTPS_SERVER_ENABLE=y is needed by a launcher"), so a
  configure with no such warning has it. On a Tab5, the first app that
  starts a server logs `feckless_https: made a certificate for
  feckless-xxxxxx in N ms`, then `answering mDNS as feckless-xxxxxx.local`;
  the next boot loads it (`SHA-256 ...` with no "made" line).
  `sdkconfig.defaults.idf6` is new, read after the shared defaults on IDF
  6 only (CI builds 6.1 by default; 5.5.5 is the other choice, and a symbol
  IDF 5 does not have would warn at every configure), as Defeatist keeps
  its own: `CONFIG_MBEDTLS_X509_CREATE_C=y`, the X.509 writer IDF 5 always
  built and IDF 6 puts behind that. Without it `feckless_cert.c` is two
  stubs and the first server start says `ESP_ERR_NOT_SUPPORTED` in a log
  line; the build does not stop. The top-level CMakeLists.txt adds the file.
  Nothing else changes: this firmware does not call `feckless_https_*`
  itself, and does not name a certificate -- the default name is
  `feckless-` and the last three bytes of the chip's MAC, and it can be
  changed with `feckless_https_set_name()` before the first server starts,
  which nothing here does yet. NVS is up before any app runs (0035), which
  is what the identity needs to be kept.
  Not built (no ESP-IDF in the session, and the tag does not exist), not
  on a Tab5. Open, from feckless-libs 8005: over USB Ethernet the name does
  not resolve by mDNS; the C6 radio's firmware might not pass multicast
  (`ping feckless-xxxxxx.local` from another machine is the test).
- **0048** m5tab5: the ABI's image and crypto sections, for Defeatist
  Music Player's .elf. Defeatist's ELF takes the P4's JPEG engine
  (`jpeg_new_decoder_engine` and the rest of the decoder half, the image
  section) and one SHA-256, in approve.c (the crypto section, which
  feckless-libs 8007 shrank to hashing: `mbedtls_sha256` on Mbed TLS 3.6,
  `psa_hash_compute` on 4.0). A launcher that does not link a section
  refuses an app that names it, in `esp_elf_relocate()`, so this firmware
  links both: `feckless_abi_image` and `feckless_abi_crypto` in main's
  REQUIRES and the manifest. **Every feckless pin is `v0.8.2` now**
  (one tag for all, as `feckless_abi` checks), because the crypto section
  of v0.8.1 is still the large version 1 (pk layer, X.509 writer,
  key generation) and that is not what is wanted linked into a launcher;
  v0.8.2 is feckless-libs' v0.8.1 plus 8007. **The tag must exist before
  this configures.**
  *Number:* 0047 was handed over as a patch that moved the pins to v0.8.1
  and was not applied -- the pins were moved in the "lock" commit instead --
  so this is 0048 and 0047 is left as a gap, not reused.
  **`idf_component.yml` changed, so the lock re-resolves** on the next
  configure: the git pins move to v0.8.2 and two components (and what they
  require: `esp_driver_jpeg` is IDF's) join; read the diff. No
  `sdkconfig.defaults` change. Not built (no ESP-IDF in the session, and
  the tag does not exist), not on a Tab5. What to look for: `feckless_abi:
  ... all in feckless_abi_v1 + ...` is the app's check, not this firmware's;
  here the evidence is a clean configure and link, and Defeatist's ELF
  loading without `feckless_abi_image_v1` or `feckless_abi_crypto_v2` in
  the `esp_elf_relocate()` error.
- **0049** m5tab5: the ABI's audio section, for Defeatist Music Player's
  .elf. Defeatist's ELF (its 8093) takes esp_audio_codec's decoders through
  feckless-libs' new audio section (8008, in v0.8.3): the codec's archives
  are not position-independent, so they cannot link into an ELF, and the
  launcher links them instead. A launcher without the section refuses the
  ELF in `esp_elf_relocate()`, naming `feckless_abi_audio_v1`. So:
  `feckless_abi_audio` in main's REQUIRES and the manifest, and **every
  feckless pin `v0.8.3`** (one tag for all; v0.8.3 is v0.8.2 plus 8008).
  Its manifest pins `espressif/esp_audio_codec` at exactly 2.5.0, so this
  launcher and the app have the same codec headers.
  *Main task stack 16384 -> 24576.* The app's `app_main()` runs on this
  task (0037), and Defeatist decodes on it: esp_audio_codec wants about
  20 KB of stack in the calling task (Defeatist's own firmware sets 24576
  for that), and its radio path checks for `NETDEC_MIN_STACK`, 24576, and
  refuses a stream below it. 16 KB would overflow inside the codec on the
  first FLAC or AAC track. 8 KB more internal RAM for the main task.
  *The codec's decoders.* Which decoders `esp_audio_dec_register_default()`
  registers is this launcher's configuration, and each is code here. Off,
  as in Defeatist's own `sdkconfig.defaults`: MP3 (it uses minimp3), G.711,
  AMR-NB, AMR-WB, SBC, LC3, G.722. On, as the component defaults them: AAC,
  FLAC, Opus, Vorbis, ADPCM, ALAC, PCM and the WAV, M4A, TS and Ogg parsers
  -- what Defeatist's decoder.c and netdec.c open.
  **`idf_component.yml` changed, so the lock re-resolves** on the next
  configure: the git pins move to v0.8.3, and `feckless_abi_audio` and
  `espressif/esp_audio_codec` (registry, 2.5.0) join; read the diff, and
  stop if the codec is anything but 2.5.0. **`sdkconfig.defaults` changed:
  `rm sdkconfig` before the next build.** Proof it took:
  `build/config/sdkconfig.h` has `CONFIG_ESP_MAIN_TASK_STACK_SIZE 24576` and
  no `CONFIG_AUDIO_DECODER_MP3_SUPPORT` (nor the other six); and
  `idf.py size-components` shows `libesp_audio_codec.a` near the 334 KB it
  is in Defeatist's standalone build with the same lines.
  *Size:* the factory slot is 3 MB (0040). This adds the codec, about
  360 KB in Defeatist's build. If the launcher no longer fits,
  `CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT` and `..._CHECKS_SILENT`
  saved 226 KB on Defeatist's (its 8095).
  Not built (no ESP-IDF in the session), not on a Tab5. What to look for:
  Defeatist's ELF starting from the menu, and a FLAC track playing
  (`AUD_Dec_Parse: FLAC sample_rate ...` then `first sound`).
- **0050** Defeatist Music Player's .elf on a Tab5 under Avoidant, and
  what changed since 0049. No code changes.
  *Since 0049:* the lock commits after it re-resolved
  `dependencies.lock` (`espressif/esp_audio_codec` came in at 2.5.0, as
  `feckless_abi_audio` pins it) and moved every feckless pin to `v0.8.4`
  (tagged here as v0.2.0-pre8). v0.8.4 is v0.8.3 plus feckless-libs' 8009,
  `abort` in the core list: Defeatist's 8095 compiles with
  `CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT`, under which IDF's
  `ESP_ERROR_CHECK()` calls `abort()`, and the ELF's ABI check failed on
  that one name until the list had it. A launcher before v0.8.4 refuses
  such an ELF naming `abort`.
  *On a Tab5,* IDF v6.1-829-g9a97f6c54ec. Avoidant `v0.2.0-pre7-dirty`,
  built five minutes before pre8's pin move was committed; Defeatist's ELF
  `v0.8.0-pre2-38-g1372aa9-dirty`, a local commit and uncommitted changes
  on top of its 8095 (what they were is not recorded here). From the menu:
  `avoidant: running /sd/apps/defeatist_player.app.elf (833596 bytes)`,
  `ELF: ELF loader version: 2.0.0`, `feckless_abi: app: 833596 bytes, ABI
  v1`, then Defeatist's banner. Every section the ELF names resolved.
  Played through the audio section: `13 flac-short-3s.flac` and
  `05 flac.flac` (`AUD_Dec_Parse: FLAC sample_rate 44100 ...`, first sound
  158 and 161 ms, trim exact, gapless join possible), `14 wav-mono-22k.wav`
  (the rate change to 22050 Hz drained first) and `06 ogg-vorbis.ogg`
  (`tab5_oggsk: vorbis ...`, first sound 501 ms). No stack fault on the
  main task at 0049's 24576. The image section's engine came up
  (`img_esp: hardware JPEG engine ready`); storage, NVS settings, the
  reindex and NTP over USB Ethernet as in Defeatist's own firmware.
  `ELF: Too much padding before segment[2], padding: 2328` is elf_loader's
  note on the ELF's layout, not an error.
  **Open: a late USB class cycles VBUS, and the wired network drops.**
  Defeatist registers its UAC and HID class drivers when it starts, after
  this firmware's USB host is up with msc and eth, so `tab5_usbhost` cycled
  VBUS twice (`class registered late: cycling VBUS`, at 52733 and 53143 ms).
  The USB Ethernet adapter (0bda:8152) was pulled mid-transfer: `USBH_CDC:
  IN Transfer failed`, `USB HOST: EP command error: ESP_ERR_INVALID_STATE`
  five times, `Enqueue URB error`, and once `HUB: Root port reset failed`.
  It re-enumerated, its link was up at 55149 ms and its address back at
  63653 ms: about 11 s without a network, every time an app with a late
  class starts. Installing uac and hid here at boot, beside msc and eth,
  would leave nothing to register late; not done in this patch.
  **Open: less internal RAM for the app than in its own firmware.** At the
  app's boot under Avoidant: internal free 118827, largest 38912, min-ever
  86780; DMA-capable min-ever 68628. In Defeatist's own firmware at the
  same point: internal free 176675, largest 86016, DMA min-ever 93760.
  netstream's `internal free` when it set up: 160719 here, 260471 there.
  Some of it is this firmware's own allocations, and 8 KB is 0049's larger
  main task. This run had USB Ethernet and no Wi-Fi; Wi-Fi's DMA pool comes
  out of the same RAM, so Defeatist streaming over Wi-Fi under Avoidant is
  the run to make next, watching DMA min-ever and `allocation failures`.
- **0051** m5tab5: Wi-Fi networks on the Tab5's own screen. The gear's
  Wi-Fi button opens a page of the saved networks (the list the apps share,
  `defeatist` namespace) with Forget on each, Add a network, and 0045's
  import, moved there. Add is Defeatist's setup page on the glass, typed
  with feckless_keyboard: the scan's networks strongest first as its
  `<select>` (one row a name, open ones refused, saved ones marked), "Other
  or hidden network" with a name field, Password with Show, a space bar.
  Tried before it is kept, in wifijoin_try()'s order -- the derived key
  first, the passphrase on refusal or on a WPA3-capable network -- then
  Done or Add another. Radio start, scan and join run on a task of their
  own behind a spinner; the radio goes back down on Back if it was down.
  Pins move to `v0.8.7` for feckless_keyboard (v0.8.5+); **`idf_component.yml`
  changed, `dependencies.lock` not updated.** Not built with ESP-IDF; wifiui.c
  compiled on the host at -O2 -Wall -Wextra -Werror and its screens drawn
  through feckless_graphics_handler's real gfx.c with scripted taps. Not on a
  Tab5. What to look for: `wifiui: trying <ssid> (...)` then
  `wifiui: saved <ssid> as PSK|passphrase`.
- **0052** m5tab5: NTP to the RTC. `clock.c` sets the system clock from the
  RX8130 at boot (when it reads 2026 or later), and sets Avoidant's network
  hooks: SNTP on (the NIST servers in feckless_network_handler's wifi.c)
  once Wi-Fi joins or a cable gets an address, and each reply written to
  the RTC with rtc8130_write(). An .elf app that sets its own hooks takes
  over. *On a Tab5,* 0051 confirmed working: networks added and saved from
  the screen. For this patch, look for `clock: RTC to system clock: ...` at
  boot and `clock: NTP to RTC: ... UTC` after a join. Not built with ESP-IDF.
- **0053** m5tab5: a saved network at the menu, down before an app. When
  the menu comes up (autoboot did not take over) and a network is saved,
  `clock.c`'s task starts the radio, scans, joins the strongest saved
  network in range (the next on refusal) and waits up to 15 s for NTP,
  whose reply goes to the RTC (0052). The radio stays up behind the menu.
  `install_boot()` -- the menu's, autoboot's and the console's -- and
  `run_elf()` call `clock_net_stop()` first: the boot join is stopped after
  its current step (a join is up to about 30 s) and the radio is taken down,
  so every app starts with it off. The Wi-Fi page waits for that join
  before it scans. Avoidant's hooks now keep the network component's own
  background join out (`wifi_enabled` false, `portal_running` true); an app
  setting its own hooks gets it back.
  *On a Tab5,* 0052's boot half: `tab5_rtc: RX8130 at 0x32 (backup 0x30)`,
  `clock: RTC to system clock: 2026-11-02 02:52:54 UTC`. NTP not yet seen.
  For this patch look for `clock: boot join: <ssid> joined`, `clock: NTP to
  RTC: ...`, and `clock: radio down for the app` before an app's banner.
  Not built with ESP-IDF.
- **0054** feckless-libs v0.9.4, and esp_hosted held below 3.1.0. A
  manifest-only patch: every feckless pin v0.8.7 -> v0.9.4 (feckless_fetch,
  9003/9004; NVS listing, 9005), and `espressif/esp_hosted: ">=3.0.7,<3.1.0"`
  as in Defeatist's 8097 -- 3.1.0's fixed 1536-byte SDIO staging buffers
  drop the C6's batched reads and every TLS certificate with them.
  **`idf_component.yml` changed, `dependencies.lock` not updated:** read
  the lock diff after the re-resolve; esp_hosted should stay 3.0.10. Not built.
- **0055** m5tab5: list NVS on the console at boot. Right after
  `nvsh_init()`, `nvsh_log(NULL, true)` (feckless-libs' 9005, in 0054's
  v0.9.4): every namespace and key with its type, text values escaped and
  cut at 160 bytes, binary ones as size and FNV-1a hash, then the used and
  free entry counts. Secrets included -- the warning line says not to
  share the log. The `nvs_handler` tag is raised to INFO for it and put back
  to the console's level. Not built. What to look for: `NVS contents
  follow, secrets included`, then `NVS: <n> key(s)`.
- **0056** m5tab5: the `===` line after the NVS listing. 0026's
  `=== Avoidant ===` banner moves below 0055's `nvsh_log()`, so the
  listing (secrets included) is above the line a log is read and shared
  from, and nothing of it below. Not built. What to look for: `NVS:
  <n> key(s)` before `=== Avoidant ===`, not after.
- **0057** feckless-libs v0.10.0, ESP-IDF 6.1 only, and feckless-libs' file
  listing. Every feckless pin v0.9.4 -> v0.10.0 (`main/idf_component.yml`),
  which removes IDF 5.x (feckless-libs' 9015; usb_host_msc and usb_host_uac
  say `idf: ">=6.1"`). So here too: `idf:` is `>=6.1` in main and esp_ipa;
  the top-level CMakeLists.txt stops the configure on anything older; the
  IDF 5 branches go -- `main/CMakeLists.txt`'s `hal` fallback for
  `esp_hal_usb`, esp_ipa's `v5.4-` and `v5.5` blobs and their CMake
  branches, `v5.5.5` in m5tab5.yml's choices -- and
  `sdkconfig.defaults.idf6` is folded into `sdkconfig.defaults`
  (`CONFIG_MBEDTLS_X509_CREATE_C=y`, same value, so an existing sdkconfig is
  already right). The menu's listing is `storage_list.h` (9011) in place of
  Avoidant's own opendir/stat/qsort: one FatFs pass, so a size no longer
  costs a `stat()` that re-reads the folder, dotfiles and "System Volume
  Information" left out by the library, and `list_filter()` keeping folders
  and the `.bin`/`.elf` files `install_probe()`/`elfrun_probe()` accept, as
  before. The volumes row is `storage_list_volumes()`, labelled by the
  library. Also from the range: feckless_chooser (9012), wifi_stop() without
  a false SDMMC error (9013), the RX8130 alarm (9014), none used here yet.
  The ABI stays `feckless_abi_v1`. **`idf_component.yml` changed,
  `dependencies.lock` not updated:** read the lock diff after the
  re-resolve (esp_hosted should still be 3.0.10), and `rm sdkconfig` only if
  it predates 0046. Not built with ESP-IDF; the registry is unreachable
  from a session. What to look for: the menu as before, folders first, with
  sizes on the .bin and .elf rows and "microSD" / "USB" at the top level;
  and no `sd_host_del_sdmmc_controller` error after a radio-down.
- **0058** m5tab5: picolibc, written down. IDF 6's default C library, and
  what this firmware was already built with -- nothing here selects newlib
  -- but only by default, so `sdkconfig.defaults` now says
  `CONFIG_LIBC_PICOLIBC=y` and the next change of default cannot move it.
  The reason it matters is the ABI: an `.elf` app calls this firmware's
  libc, and feckless-libs' 9017 makes that picolibc's (`_ctype_b`, `fputc`,
  `stdout`, `toupper` in; `_ctype_` out) and makes `errno` a call to
  `__errno()` in the app (IDF's v6.1 tag, unlike `release/v6.1`, leaves
  picolibc's `errno` thread-local, which cannot be in an ELF). That is why
  Defeatist Music Player had selected newlib (its 8134, undone by its 8137).
  Apps built before 9017 import `_ctype_`, which no longer exists, so
  esp_elf refuses them by name; rebuild them against the new tag. The ABI
  stays `feckless_abi_v1`. `esp_ipa` already takes its non-newlib library
  here (`libesp_ipa_p4_less_v3.a`). Nothing else in the tree names newlib.
  **Needs** a feckless-libs tag that has 9017: the pins in
  `main/idf_component.yml` are v0.10.1, which does not export `_ctype_b`,
  so on picolibc the table's `_ctype_` has nothing to link to (picolibc's
  libc.a has `_ctype_b` and no `_ctype_`), which is the state 0057 left;
  the pin move is the next patch, once the tag exists. `rm sdkconfig`
  before the next build; `grep LIBC_PICOLIBC sdkconfig` shows `=y` when it
  took (nothing is logged). Not built.
- **0059** m5tab5: a boxed app that ends asking for a power off gets one.
  Defeatist Music Player's Power off and its low-battery power off end the
  app with `feckless_box_end_wish(POWER_OFF)` (u-feckless-0087, its
  u-defeatist-0055), because the pulse to the power controller is raw I2C
  and a box cannot give it. Avoidant never read the wish, so both came back
  to the menu with the board on -- on a low battery, draining it.
  `run_boxed()` now takes `feckless_box_calls_wish()` after the app ends,
  whatever the reason (an app ends by `esp_restart()`, which the box answers
  by retiring it), before `feckless_box_calls_end()`; on POWER_OFF it logs
  `<name> asked for a power off` and runs `power_off()`: the panel dark,
  the ten toggles of 0x44's P4, then deep sleep for external power -- the
  same as Defeatist's standalone.c. LAUNCHER, RESTART and nothing are the
  menu, as before. Not built. What to look for: `asked for a power off`,
  then `powering off, as the app asked`, and the board off on battery.
- **0060** pages.yml: build and deploy in two jobs. The deploy failed with
  `No artifacts named "github-pages" were found for this workflow run`
  (run 46737354758), seconds after the same job had uploaded it. Now
  `build` checks out, fetches the firmware, assembles `_site` and uploads
  it (`upload-pages-artifact@v4`, which leaves out dotfiles; web/ has
  none), and `deploy` needs it and runs `deploy-pages` with the artifact
  named on both sides -- the layout deploy-pages documents, and the fix
  Unprofitable Mahjong made for the same error (its 4de05d4). Not run: a
  session cannot run the workflow.
- **0061** pages.yml: Jinxed Writer on the flasher. `jinxed-writer-for-m5tab5`
  joins the projects whose newest release's `_standalone.bin` the site
  carries; its first release comes from its 0058, the workflow it did not
  have. No `.elf`: Jinxed's editor ELF calls Jinxed's own .bin for the
  keyboard, the sender, power and settings, so Avoidant could not run it,
  and its release does not publish one. Not in deps.yml: Jinxed does not
  commit its `dependencies.lock`, and depcheck.py has nothing to read
  without one. Not run.

- **0062** m5tab5: feckless-libs v0.12.0, and mail for a boxed app. Every
  feckless pin v0.11.0 -> v0.12.0 (`main/idf_component.yml`), which gives a
  boxed app a USB keyboard (feckless 9019, 9020: the box registers its
  kbd.c when the app calls `kbd_init()`, before or after this launcher
  started the port), `mailsend()` (9021) and the RX8130's wake alarm
  (9022) -- what Jinxed Writer's ELF needs to run here (its 0059).
  `feckless_mail` joins the manifest and main's requirements, since the box
  answers `feckless_box_mailsend` only where the launcher links it. A
  manifest change: the lock resolves afresh; **needs** the v0.12.0 tag.
  And 0061's "no `.elf`" no longer holds: Jinxed's 0059 makes its ELF the
  whole writer and its releases publish it, which pages.yml already
  fetches with every project's. Not built.
- **0063** web: every published app at once. Step 3's app list starts
  with "All N apps" when the page carries more than one; chosen, each
  `.elf` is fetched and checked against its SHA-256 and the lot goes as
  one YMODEM batch, which the send already did for several files from the
  computer: the ABI check, the free space, the skip of a file already
  there and identical, and the read-back each cover every file. Not run
  against a Tab5.
- **0064** m5tab5: feckless-libs v0.13.0, so a boxed app can ask whether
  a launcher is above it. Every feckless pin v0.12.0 -> v0.13.0; its box
  answers `feckless_launcher_kind` and `feckless_launcher_present`
  (feckless 9023), which every app's "Exit to launcher" asks before it
  draws itself. Avoidant does not link `feckless_launcher`, so the answer
  is HOSTED -- true: it is the launcher, and the app ending with the
  LAUNCHER wish brings its menu back, as any end but a power off does.
  A manifest change: the lock resolves afresh; **needs** the v0.13.0 tag.
  Not built.
- **0065** m5tab5: Power off in the settings. Avoidant went off only when
  a boxed app asked as it ended (0059); from its own menu there was no way
  but the hardware. The settings' footer is Back and, at its right, a red
  Power off, a third of the row, which runs 0059's `power_off()`: the panel
  dark, the ten toggles of 0x44's P4, deep sleep on external power. Behind
  the gear, so two taps from the menu. Its log line is `powering off`
  now, for both ways in, after `power off, from the settings` or the
  app's wish. Not built (main.c compiles with IDF 6.1.1's compiler but for
  libversions.h, which the build writes).
- **0066** README.md, m5tab5/README.md: brought up to date. The
  launcher's README now covers `.elf` apps (boxed or trusted, *Uses*),
  the settings page (log level, Wi-Fi networks and M5Launcher's import,
  Libraries, Power off), the boot join for NTP and the RTC, `help` and
  `version`'s ABI line, the feckless pins following `main` rather than a
  tag, and the vendored esp_ipa's licence; "a few hundred lines" went.
  The top README notes boxes, and that depcheck runs from the root.
  Documentation only.

## The `umode` branch

.elf apps run in RISC-V user mode, each in one block of PSRAM that the PMP
grants it and nothing else, on feckless-libs' `umode` branch
(`u-feckless-0001` to `0008`: `feckless_umode`, `feckless_box_libc`,
`feckless_box_calls`). Numbered `u-avoidant-NNNN` (CLAUDE.md). The test is
Spurious StarDict Reader's .elf, built with `feckless_abi_box_elf()`.
Trusted (ABI v1) apps run as before.

### u-avoidant-0001 -- apps in a box

- `main/elfsym.c` (no ESP-IDF): does an ELF's `.dynsym` hold an undefined
  `feckless_abi_box_v1`? That is the mark `feckless_abi_require_box()` puts
  in a boxed app. Every offset is checked against the image's length.
- `run_elf()`: an ELF with the mark goes to `run_boxed()`. The box is the
  largest free PSRAM block less 2 MB for this firmware, at most 16 MB
  (24 MB since u-avoidant-0005), at
  least 1 MB, with a 64 KB stack; `feckless_umode_load()` relocates the app
  into it with `feckless_box_calls_v1()`'s table, the image is freed, and
  `feckless_umode_app_run()` runs its constructors and app_main on this task.
  When it ends -- returns, exits, faults, overflows its stack, or gives up on
  an `ESP_ERROR_CHECK` -- it is unloaded, `feckless_box_calls_end()` closes its
  files and gives back its storage lease and hold, the backlight and the
  clock's network are put back, a message says how it ended, and **the menu
  comes back**: unlike a trusted app, a boxed one never had this firmware's
  memory. The log line `<app>: ended (reason N), C calls, I interrupts, M
  core changes` is the record of a run.
- The stack guard's interrupt is un-routed (`feckless_umode_guard_unroute()`)
  the first time a boxed app runs, not at boot: until then ESP-IDF still
  panics on a stack overflow in this firmware.
- `sdkconfig.defaults`: `CONFIG_BOOTLOADER_REGION_PROTECTION_ENABLE=n`.
  Checked in IDF 6.1's source: `bootloader_init_mem()` (bootloader_mem.c),
  called by the bootloader and by the app's `cpu_start.c`, calls
  `esp_cpu_configure_region_protection()` only under it. **`rm sdkconfig`.**
  `grep REGION_PROTECTION sdkconfig` shows `# ... is not set` when it took.
- `main/idf_component.yml`: every feckless pin `v0.10.3` -> `umode`, the
  branch, and `feckless_umode` and `feckless_box_calls` added.
  **`dependencies.lock` is not updated here**: the next build's re-resolve
  writes it, with the branch's commit for each.

*Checked:* `test/elfsym` on the host (`make -C m5tab5/test/elfsym`) under ASan
and UBSan: an ELF built in memory, the mark found undefined and not when
defined, names that are a prefix or longer refused, and eleven kinds of
damage answered false. And on two ELFs linked by riscv32-esp-elf 15.2.0 with
`project_elf()`'s link line and strip (`--strip-all`, then `--strip-unneeded
--remove-section=.dynamic`): the boxed one reads `boxed`, the trusted one
`trusted` (`./elfsymtest <elf>...`).

*Not checked:* an ESP-IDF build of any of it; a board. Nothing of
feckless-libs' umode branch has been built with ESP-IDF either.

*What to look for on a Tab5*, with Spurious's boxed .elf (its own patch):
`feckless_umode: app in its box at 0x48..., N KB, 73 calls` (no `PMP read back
differently` before it); `avoidant: running spurious_reader.app.elf in a box`;
Spurious's own log lines, tagged as it tags them; the dictionary opening
(`fast seek, N of M table items`); and on leaving it, `ended (reason 0)` and
the menu. If the box faults at its first PSRAM access with a load or store
access fault, look first at `bootloader_init_mem()`'s APM setup (every master
in TEE mode on targets with `SOC_APM_SUPPORT_TEE_PERI_ACCESS_CTRL`), which
the protected-mode sample, on IDF 5.5.4, did not meet.

### u-avoidant-0002 -- a boxed app on core 1

`run_boxed()` used to run the app on the main task, on core 0. That is
also where Avoidant brought the board up, so the panel's per-frame DMA
restart is a core-0 interrupt. A window holds interrupts off on its own
core (feckless-libs' u-feckless-0017). Lothesome, drawing in windows of
several milliseconds, starved that interrupt and the panel flashed the
cyan of a DSI underrun. It now runs through
`feckless_umode_app_run_on(app, 1)` (u-feckless-0031): a host task
pinned to core 1, while `run_boxed()` waits on core 0. The app's own
board inits find the drivers up and return ESP_OK, so the panel's
interrupts stay on core 0.

This needs feckless-libs' umode branch at u-feckless-0031 or later.
**The lock pins an older commit, so re-resolve it**
(`idf.py update-dependencies`).

### u-avoidant-0003 -- a boxed app's fault in the log, and where it is in its ELF

When a boxed app ended any way but returning, the cause and the pc went to
the panel only (`box_end_text()`), and the log had `ended (reason 1)`.
Twice that cost a round of asking for the panel's line and guessing what
was at the address: Defeatist's PIE fault (u-feckless-0034) and its errno
fault (u-feckless-0042), a `store access fault at 0x480570be
(0x4ff6feb0)` that turned out to be the box's `tp`.

Now, before the app is unloaded, the panel's text goes to the log as well,
and then where it happened:

    avoidant: defeatist_boxwin.app.elf: The app stopped: store access fault at 0x480570be (0x4ff6feb0). The box kept it from the rest.
    avoidant: defeatist_boxwin.app.elf: pc 0x480570be is 0x1be in the ELF: riscv32-esp-elf-addr2line -fipe defeatist_boxwin.app.elf.debug 0x1be
    avoidant: defeatist_boxwin.app.elf: the address 0x4ff6feb0 is not in the app's image (internal RAM: the launcher's, not the box's)

(figures from the host check below, not a board.) The pc -- for a stack
overflow the guard's -- is turned into the ELF's own address by
feckless-libs' `feckless_umode_app_elf_vaddr()` (u-feckless-0043), which
is the same from load to load, where the box address is not. For a load
or store fault, or a misaligned one (mcause 4 to 7), `mtval` is an address
too and is placed the same way, or said to be outside the image, and
internal RAM is named as the launcher's.

**The `.debug` file.** `addr2line` needs the ELF before it was stripped.
elf_loader keeps that as `<name>.app.elf.debug` beside the app when the
app is built with `-DELF_LOADER_KEEP_DEBUG_ELF=ON`; without it the build
strips at the link and keeps no symbols anywhere.

Needs feckless-libs with u-feckless-0043; `dependencies.lock` has to move
to it.

*Checked, on a host:* `box_end_text()` and the new `box_log_where()`
compiled against feckless-libs' real `feckless_umode_load.h` and
`feckless_umode_run.h`, -Wall -Wextra -Werror, and run with a stand-in for
the image: a store access fault into internal RAM, one into the image, an
illegal instruction (no address line, mtval being an instruction), and a
stack overflow (the guard's pc).

*Not checked:* an ESP-IDF build; a board.

### u-avoidant-0004 -- a boxed app's NVS namespace, and the first build of the umode branch

feckless-libs' box answers NVS only in namespaces the launcher names
(u-feckless-0053), and esp_audio_codec's simple decoder where the
launcher links the codec (u-feckless-0052). This firmware links it
already (0049's `feckless_abi_audio`), so the codec needs nothing here.
The namespace does:

- **`main/boxns.c`** (no ESP-IDF): an app's namespace from its file name,
  the name up to its first `_` or `.`, letters (lower-cased) and digits
  only, at most 15 characters. `defeatist_boxed.app.elf` gets
  `defeatist`, where Defeatist's own firmware keeps its settings, so the
  boxed player finds them. A name this firmware or its libraries keep is
  refused -- `duplicitous`, `avoidant`, `wifistore`, `wifi`, `phy`,
  `misc`, `storage`, and anything beginning `feckless` (the HTTPS key,
  mail), `nvs`, `esp`, `phy` or `wifi` -- so a file renamed
  `wifistore.app.elf` cannot read the saved networks. Too long, empty,
  another character, or kept: no namespace, and the box answers no NVS.
- **`run_boxed()`** names it with `feckless_box_calls_nvs()` before the
  load, or names none, and logs which:

      avoidant: defeatist_boxed.app.elf: NVS in "defeatist"

  `feckless_box_calls_end()` forgets it with the app.

Two apps whose names share a stem share a namespace -- `defeatist_boxed`
and `defeatist_boxwin` both get `defeatist` -- which is the point for one
app's builds, and the price for two unrelated apps that happen to begin
alike. It is the file name, which whoever puts the file on the card
chose; the deny list is what keeps that from reaching this firmware's
own.

**The lock.** `main/idf_component.yml` names feckless-libs' `umode`
branch, unchanged; `dependencies.lock` pins an older commit of it and has
to move to one with u-feckless-0045 to 0053 (`idf.py
update-dependencies`), read before it is committed. Not done here: the
registry is not reachable from the session.

*Checked:* `make -C m5tab5/test/boxns` under ASan and UBSan, 28 names:
Defeatist's two builds, Spurious, upper case, the 15-character edge and
one past it, empty and NULL, other characters (`-`, UTF-8), every kept
name and prefix, and a name that only begins like a kept one. Three
deliberate breaks -- the kept list skipped, no lower-casing, the length
check one late -- each fail it (the last as an ASan overrun).

And **the first ESP-IDF build of the umode branch**, u-avoidant-0001 to
0004: ESP-IDF 6.1.1, riscv32-esp-elf 15.2.0, against feckless-libs' umode
branch with u-feckless-0053 applied; `idf.py build`, `avoidant.bin` 2.68
MB, 11% of the slot free. `box_codec_calls` has its seven entries (the
codec found) and `box_nvs_calls` its fourteen. The component manager
was off: the registry's components came from GitHub at the lock's
versions (esp_audio_codec 2.5.0, esp_video 2.5.0 with esp_cam_sensor
2.6.0 and esp_sccb_intf 1.0.0, and the rest as Defeatist's boxed build
had them), each given its manifest's dependencies with
`idf_component_optional_requires()`.

*Not checked:* a board. Nothing of the umode branch has run on one with
u-feckless-0045 or later.

*What to look for on a Tab5*, with Defeatist's boxed ELF
(`defeatist_boxed.app.elf`, u-defeatist-0022 to 0024):
`defeatist_boxed.app.elf: NVS in "defeatist"`, then `running ... in a box
of N KB` (N should be 16384); Defeatist's `from flash: volume=...` line
if the firmware had stored prefs; and a FLAC playing. A change of volume,
the player left and run again, should come back as set.

### u-avoidant-0005 -- a box of up to 24 MB

`BOX_MAX` in `run_boxed()` goes from 16 MB to 24 MB, for Errant Moving
Map (its `umode` branch, u-errant-0001 to 0003: the map as a boxed ELF).
The map's four 1280 px tiles are 13.1 MB, the world it draws at boot
3.3 MB more, and its render scratch, coarse tiles and Wi-Fi table about
2 MB: some 19 MB, where a 16 MB box held the tiles and then ran short.

The rule is otherwise as it was: the largest free PSRAM block less 2 MB
for this firmware, at least 1 MB. So what a box gets is still what the
board has free; only the ceiling moved, and on a board whose largest
block is under 18 MB nothing changes. With a larger block the firmware
used to keep the rest (10 MB of a 26 MB block); now it keeps the 2 MB
margin, as it already did on a fuller board. Nothing in feckless_umode
limits a box's size.

*Not built:* a one-line constant; the session's ESP-IDF build has no
esp_audio_codec to configure this firmware with. *Not on a board.* What
to look for: `avoidant: running errant_boxed.app.elf in a box of N KB`
with N above 16384, and no `Out of memory` from the map; if N is still
under about 19000 the board has not the PSRAM free, and the map will say
`world: no PSRAM for it` and go on without the world.

### u-avoidant-0006 -- 0005 and the map's box calls, built

No code. u-avoidant-0005 said "not built": the session then had no
esp_audio_codec to configure this firmware with. With it fetched, the
`umode` branch at c7e71e2 (0005 merged) builds and links against
feckless-libs' `umode` branch at 7b9c5fe, which is u-feckless-0062 -- the
UART, I2C device and GPIO calls Errant Moving Map's boxed ELF needs
(its u-errant-0003):

    avoidant.bin binary size 0x2b1bd0 bytes. Smallest app partition is 0x300000 bytes. 0x4e430 bytes (10%) free.

ESP-IDF 6.1.1, riscv32-esp-elf 15.2.0, no warnings. `avoidant.elf` holds
box_drivers.c's twenty handlers and `box_drivers_end`, so a launcher
built from here answers them; feckless_box_calls' new requirements
(esp_driver_uart, esp_driver_gpio, esp_driver_i2c) resolve with nothing
added to this project.

How it was built: the registry is not reachable from a session, so the
component manager was off and the registry's components came from GitHub
-- at the lock's versions for esp_audio_codec (2.5.0), esp_hosted
(3.0.10), esp_video (2.5.0), esp_cam_sensor (2.6.0) and esp_sccb_intf;
esp_h264 at 1.5.0 where the lock has 1.4.1; the others at their
repositories' heads -- each linked to what its manifest names. The
feckless components were the ones `main/idf_component.yml` names, at the
branch's head, not at the commit `dependencies.lock` records (dbbb183,
before the camera and 0062): the lock wants the workflow's refresh
before a release build has these calls.

*Not checked:* a board; a build with the component manager and the
lock's exact versions.

### u-avoidant-0007 -- CMP0225 for ESP-IDF's own ExternalProject

After the ELF's ExternalProject named its prefix, CMake 4.5 still warned
once per configure, for ESP-IDF's:

    ExternalProject_Add(bootloader) uses the default configure command without
    a CMAKE_INSTALL_PREFIX.
      /opt/esp-idf/6.1/esp-idf/components/bootloader/project_include.cmake:127

That call is ESP-IDF's, and a `cmake_policy(SET CMP0225 NEW)` in the
project does not reach it: CMake runs a function with the policies in
force where it was defined, and ESP-IDF's `project()` and
`idf_build_process()` are defined in project.cmake after its own
`cmake_minimum_required(VERSION 3.22)`, which leaves CMP0225 unset. What
does reach it is `CMAKE_POLICY_DEFAULT_CMP0225`, the default that
`cmake_minimum_required()` gives a policy newer than its version. So
`m5tab5/CMakeLists.txt` set it to NEW after their own `cmake_minimum_required()` and
before project.cmake. NEW passes `CMAKE_INSTALL_PREFIX=<INSTALL_DIR>` to
the bootloader's configure; its install step is empty, so nothing else
changes. Older CMake ignores the variable.

*Checked*, on ESP-IDF 6.1.1 with CMake 4.4 (the newest the session can
install; it has no CMP0225), by the same route with CMP0168: a
`cmake_policy(SET … NEW)` before `project()` leaves it unset at the
bootloader's ExternalProject call, and `CMAKE_POLICY_DEFAULT_CMP0168` set
before project.cmake makes it NEW there. Then the change itself: every
project configures with CMake 3.28 and 4.4 without warnings, and the
firmware builds as before. *Not checked:* CMake 4.5; a board.

### u-avoidant-0008 -- the list says box or trusted

An .elf's kind was known only after Run: `run_elf()` loaded the whole
image and then asked `elfsym_imports()` whether it imports
`feckless_abi_box_v1` (0001). Now the list knows first.

- **`elfsym.c`**: the walk reads through a callback,
  `elfsym_imports_from()`: the header, a section header at a time, the
  symbols 32 at a time, and an undefined symbol's name only as far as
  the name asked for -- a few KB of an app of several MB, on 600 bytes of
  stack. `elfsym_imports()` is that walk over memory, so the image and
  the file cannot disagree.
- **`elfrun_probe()`** takes `bool *boxed` and answers it from the open
  file. `list_filter()` keeps the answer as the entry's kind: `KIND_BOX`
  or `KIND_ELF`.
- **The list** puts `box` or `trusted` before an .elf's size. **Run?**
  adds a line: `In a box, kept from the rest.` (green) or `Trusted: the
  whole board.` (amber).
- **Run** still decides from the loaded image. If that differs from the
  list (the file replaced since), it runs as loaded and logs
  `<name>: listed as boxed, loaded as trusted; running it as loaded`.

The tag costs the name some room: "trusted " is eight characters at 21 px,
so a long name is cut sooner on the list.

*Checked:* `make -C m5tab5/test/elfsym` under ASan and UBSan, every case
asked of memory and of a file through `elfsym_imports_from()`, agreeing;
a 70-symbol .dynsym with the mark at 33 (past the first batch) and at 69
(the last); a name over 64 characters refused. A deliberate break (the
last partial batch skipped) fails it. Real linker output: i386 ELF32
shared objects from `gcc -m32 -shared -nostdlib`, one importing the mark,
read by `elfrun_probe()` (compiled on the host against stand-in headers,
`-Wall -Wextra -Werror -O2`) after their machine field was set to RISC-V:
`boxed` and `trusted`; as built, `built for machine 3, not RISC-V`.
*Not checked:* an ESP-IDF build (main.c's part is compiled by nothing
here); a board. What to look for: Defeatist's `.app.elf` listed `box`,
an older trusted build `trusted`, and no `listed as ... loaded as` line.

### u-avoidant-0009 -- Uses: what an .elf would use, from the ELF

**Run?** gets a third button, **Uses**, between Cancel and Run. It opens a
paged list of what the app would use, also written to the log as
`<name> uses:` and a line per item.

There is no manifest to read: feckless_abi's ELFs declare nothing. Two
things can be known before an app runs, and that is what is shown.

- **Its imports, sorted into groups** (`main/elfperm.c`): files read,
  written, deleted or renamed; settings read or saved; sound; microphone;
  USB host; camera; UART/I2C/GPIO; the clock; restart; battery; and, for a
  trusted app, the network. The rules follow feckless_box_calls' tables
  (box_storage.c, box_nvs.c, box_audio.c, box_camera.c, box_drivers.c,
  box_calls.c) as of u-feckless-0066. A boxed app can reach the board
  only through those calls, and the load refuses an import the box does
  not answer, so for a box this part is exact. A call added there later
  counts as "ungrouped" until the list here learns it. Imports come from
  a new `elfsym_each_import()`, the same walk as `elfsym_imports_from()`.
- **The paths and file types in its data**: NUL-terminated strings, each
  starting a section or following a NUL, in allocated, non-executable
  PROGBITS sections. A path starts `/sd`, `/usb`, `0:/` or `1:/`; printf
  patterns are kept as they are (`/sd/tap-%lu.wav`). A file type is a dot
  and 2 to 5 letters or digits. At most 16 paths and 32 types; any more
  are counted.

For a boxed app the page also shows the settings namespace boxns gives
it (`Saves settings: "defeatist"`, or `none allowed`), `No network: the
box has none`, and, if it writes or deletes, `Its writes have no folder
limit`. That last line is true: Avoidant sets no
`feckless_box_calls_write_filter()`, so a boxed app may write or delete
anywhere on the card or the drive. A trusted app is headed `Trusted: it
can reach anything.`, because nothing checks its calls.

What this cannot see: paths an app builds from what it is given (a
folder the listener picked), and which way an `fopen` opens (read or
write is decided at run time; `fwrite` and the rest are what mark a
writer).

Reading costs a pass over the data sections when Uses is tapped, under
`work_lock()` and a volume hold, as a load does; the list's probe is
unchanged.

*Checked:* `make -C m5tab5/test/elfperm` (new) under ASan and UBSan. It
covers the rules (whole names against prefixes, the microphone ahead of
`audio_out_`, every label), an ELF built in memory with imports, a
.rodata of paths, types and look-alikes, a path in .text and in an
unallocated .comment (neither reported), the room limits, a long path
cut, an over-long run, and damage, never reading past the end. Two
deliberate breaks (.text scanned; the microphone rule after
`audio_out_`) each fail it. `elfsym` still passes. On real linker output
(an i386 `-shared -nostdlib` object with fopen, fwrite, rename,
nvsh_set_u8, audio_out_write and uart_write_bytes, and four paths and
three types), `elfrun_perms()` gives those six groups, four paths and
`.flac .mp3 .ogg`. main.c, elfrun.c, elfperm.c and elfsym.c compile at
`-O2 -Wall -Wextra -Werror` on the host against feckless-libs' headers,
with stand-ins for ESP-IDF's. *Not checked:* an ESP-IDF build; a board.
What to look for: Defeatist's `.app.elf` -> Uses: reads, writes, sound,
`Saves settings: "defeatist"`, `/sd/.tap` and `/sd/tap-%lu.wav` among
the paths, and its file types.

### u-avoidant-0010 -- elfperm.c in the build

0009 added `main/elfperm.c` but not to `main/CMakeLists.txt`'s SRCS, so
the ESP-IDF link failed: `undefined reference to elfperm_label` (from
`show_uses()`) and `elfperm_scan` (from `elfrun_perms()`). The host
checks for 0009 compiled the files one by one and linked the test
binaries from their own Makefiles, so none of them read SRCS. It is
listed now.

*Checked:* every `.c` in `m5tab5/main` is now in SRCS (a script compares
the two). *Not checked:* the ESP-IDF build itself, which is the user's.

### u-avoidant-0011 -- CONFIG_ESP_HTTP_CLIENT_SAVE_RESPONSE_HEADERS

The configure stopped:

    CMake Error at managed_components/feckless_abi_network/CMakeLists.txt:88 (message):
      feckless_abi_network: the network section needs
        CONFIG_ESP_HTTP_CLIENT_SAVE_RESPONSE_HEADERS=y (esp_http_client_get_response_header)

feckless-libs' u-feckless-0073 (02b8013) makes a boxed app's HTTP client
the launcher's. The box doesn't call the app's event handler, so the
app reads response headers through
`esp_http_client_get_response_header()`, which ESP-IDF has only with this option. The network section's check
was added with it. Defeatist set it in u-defeatist-0044; this firmware
didn't. `sdkconfig.defaults` now sets it, with ESP-IDF's default limit
of 10 kept headers. **`rm sdkconfig`.**

*Checked:* the option name against the section's check. *Not checked:*
the build, which is the user's; a board.

### u-avoidant-0012 -- the saved networks move to the app-neutral store

Avoidant brought the saved-network list up under the "defeatist" namespace,
the name the whole fleet had settled on -- a store keyed to one of the apps
it runs. `main.c` now passes `nvs_ns = NULL` (feckless-libs' shared
`WIFISTORE_NS`, u-feckless-0090) and `migrate_from_ns = "defeatist"`, so the
launcher and every app it runs share the app-neutral store, and the old
"defeatist" list is moved into it once. Avoidant's own alternate-launcher
import (limport.c, 0045) writes through `wifistore_save()`, so it lands in
the shared store too, with no change there.

*Checked:* the struct passes NULL + the old namespace. *Not checked:* an
ESP-IDF build; the migration on a board.

### u-avoidant-0013 -- ymodem receive on the fast raw writer

`ymodem.c` wrote the received file with `fopen`/`fwrite`, which caps at
~0.70 MB/s on this board (u-feckless-0092's probe). A firmware image is
megabytes, so the transfer waited on the card. It writes through
`storage_writer_*` now -- raw `f_write` from an internal DMA buffer, ~15 MB/s
on a good card -- so a `rb`/`rz` upload is bounded by the serial link, not the
card. The ymodem blocks (128/1024 B) accumulate in the writer's 64 KB buffer
and flush in one go. Open/write/close only; the rename on success is
unchanged.

The other writers considered stay as they are: the tile cache's blob is read
*and* written (the write-only buffered writer would hide a just-written tile
from a read) and its writes arrive at network speed anyway, never near the
card ceiling; the media catalog is ~64 KB a reindex; and `spell_build` is
`#ifdef SPELL_HOST`, a PC tool. The recorder's real-time FLAC trickle is well
under the ceiling.

*Checked:* the swap is open/write/close only (`storage_writer_close` is
NULL-safe, matching the old `if (f) fclose`). *Not checked:* an ESP-IDF
build; an upload on a board.

### u-avoidant-0014 -- feckless-libs followed at main

feckless-libs has one branch now, main (its 9029); `v0.13.x` is deleted, so
a build pinned to it no longer resolves. The 21 feckless pins in
`m5tab5/main/idf_component.yml` go from `version: "v0.13.x"` to
`version: "main"`.

**A manifest change: the next build re-resolves `dependencies.lock`.** It
should move every feckless component from 7e35ac0 to main's head (v0.13.2,
aac2260 at the time of writing); read the rest of its diff before
committing it. *Not checked:* the re-resolve, a build.

### u-avoidant-0015 -- the console moves to feckless_console

The console's line reader, file commands and YMODEM receiver are
feckless-libs' `feckless_console` now (its 9030 and 9031), moved there
so an app's own `.bin` can take files over the cable too -- Errant
Moving Map's, beside the map. `main/console.c` keeps what is Avoidant's
and hands it to `fcon_start()`: the title, the "ABI feckless v<n>" line,
install, boot and reboot, work_lock around volume work, and the log
level from the settings page. `ymodem.c`, `ymodem.h` and `xfer.c` go;
`vol.c` and `xfer.h` keep their names for the rest of Avoidant, as
wrappers of the component's. The protocol is unchanged but for one more
line in `version`'s answer, "CONSOLE feckless 1", before OK.

From the component: a reply is one write and the logs are off while a
command answers, so a log line no longer tears one; and the logs go off
before `READY`, not after.

The web flasher sends to any firmware whose `version` answer has the
CONSOLE line, taking its title from the line before it (not a log line,
not the ABI line); install and boot, and the .elf ABI check, stay
Avoidant's. `test/ymodem/` keeps send.mjs (web/ymodem.js against the
receiver) and builds rx_host from the component (`FECKLESS=`, default
managed_components/feckless_console); rx_host.c and run.sh moved there.

**A manifest change: the next build re-resolves `dependencies.lock`**,
adding feckless_console; read its diff before committing it.

*Checked:* send.mjs against the component's receiver (every case passes);
the page's new version parsing in Node, on Avoidant's answer old and
new, Errant's with a log line before its title, and a bare one;
console.c and vol.c compiled for the P4 against ESP-IDF 6.1.1, -Werror.
*Not checked:* a full build, which needs the registry; a Tab5.

### u-avoidant-0016 -- the screen in seven languages

Defeatist's languages -- English, 简体中文, 日本語, Español, Português,
Français, Italiano -- and its machinery, by way of Errant Moving Map's:
`main/i18n.h`'s `_()`, `N_()`, `_p()` and `same()`, the English as the
key, `m5tab5/tools/i18n.py` extracting the marked literals into
`m5tab5/i18n/<locale>.yml` and compiling those into `main/i18n_tab.c`,
the translations one deflated block inflated once into PSRAM with the
ROM's tinfl (`main/i18n.c`, Defeatist's as it is: the launcher is not in
a box, so the ROM is in reach).

Language is first on the settings page, above the log level: its
heading stays "Language", the button names the language in itself and
the note the next one, so a reader lost in a language finds the top of
the page. A tap goes round the seven; kept in NVS, `lang` in
`duplicitous` beside `loglevel` (`settings_lang()`).

Marked: the menu, its rows and footer, the autoboot countdown,
Install?, Run? and Uses (elfperm.c's group names `N_()`), the ends of a
boxed app, the transfer screen, the settings page, and every Wi-Fi
screen -- 132 strings and 5 plurals. Not: file and folder names, SSIDs,
the volumes' labels (feckless's), the log levels (ESP-IDF's names),
the libraries, sizes, the reasons install.c and elfrun.c give (English,
as the log has them), the security names (WPA2...), the transfer's own
heading (feckless_console's), and the console's protocol. A sentence
the English built of a word slotted in ("%d .bin file%s here %s", "--
saved; this replaces it", "(the rest were open...)") is whole sentences
now; the import's result is two sentences where it was a parenthesis.
A boxed app's end goes to the log in English and to the screen
translated (box_end_text()); the Uses report is logged as drawn, in the
screen's language. Buffers the translations are written into are
larger, for CJK's three bytes a character.

Every translated button label measured against its button at scale 3
(18 px a half-width cell, 36 a full one, the label's 16 px of margin):
the long ones are shorter words (Rescan is 刷新, 再読込, Buscar, Relire,
Rileggi). Every character of every translation is in Ark12's table, the
font built in: a first draft's 即, 換, 覧 and 係 were not, and were
reworded. Defeatist's translations are used where it has the key.

Host: `make -C m5tab5/test/i18n` -- `tools/i18n.py check`, and with
`MINIZ=<dir>` (pngle's miniz, the ROM's code) i18ntest: the table
inflates, every key in every language, the language clamped,
Accept-Language read (2116 checks). elfpermtest passes with the labels
marked. Device: main.c, wifiui.c, settings.c, elfperm.c, i18n.c and
i18n_tab.c compiled for the P4 at -O2, -Og and -Os, `-Wall -Werror`,
against ESP-IDF 6.1.1 and feckless-libs at main (v0.13.5), the registry
components stubbed where these files do not include them. *Not
checked:* a full build, a Tab5. The translations are Claude's and not
yet read by a native speaker.

### u-avoidant-0017 -- the fonts from the card, the words built in, and the prompt

`CONFIG_FECKLESS_GFX_FONT_FILES=y` (feckless-libs' 9026), as Defeatist's
8149 and Errant's 0063: the firmware stops carrying Ark12's whole table
-- 32,334 glyphs, most of them CJK -- and carries ark12_min (Latin
through Extended-A) and `main/uifont_tab.c`, the glyphs of every
character the screen's words use in all seven languages, 790 of them,
24.7 KB, cut by `m5tab5/tools/gen_uifont.py` from the release's PSF2
files. `main/uifont.c` wraps `fontfiles_glyph()` (`-Wl,--wrap`), so
gfx.c asks it before the card's files. Defeatist's 9007, both files.

The table holds the apps' words as well as Avoidant's. An app Avoidant
runs, in a box or trusted, draws through this firmware's gfx.c, so
Defeatist's Japanese settings, Errant's Chinese status line and their
own fonts prompts are drawn from Avoidant's glyphs; with Ark12 gone they
would be boxes until the card had the fonts. `i18n/apps.txt` lists the
characters of those apps' words, 773 of them, from their YAML and main/
literals -- Defeatist at e33a94f with 9009, Errant at 847cc64 with
0061-0064 -- committed so `gen_uifont.py check` needs only this tree;
`gen_uifont.py apps <dir>...` rewrites it from the apps' trees.

`main/fonts.c` is Defeatist's: on the card going in it checks each of
the five files' size and SHA-256 against `gfx_fontfiles.h`, removes a
stale one and loads the rest; it offers the download when a character
in no table was drawn while a file is missing, the card is in, the
internet is up (`net_online()`; the menu's radio is up for NTP when a
saved network is in range), and some file is not loaded. The prompt is
the menu's: its wait (tap_or_change()) polls the fonts and comes back
to redraw when a download ends, when the fonts loaded change (the
names drawn as boxes come back drawn), or when the prompt should come
up. Download fonts? is full screen, as Install? is, in the screen's
language -- its glyphs are in the table -- with what the missing files
weigh, Not now at the left and Download at the right. Download fetches
from `GFX_FONT_URL_BASE GFX_FONT_TAG`, the feckless release the build
was made against, then the licences beside them, and loads; the result
is a message. Not now asks no more this boot. Translations: Errant's
and Defeatist's where they have the key, and five new sentences.

What is loaded here is what the apps draw with, and an app's own
`gfx_font_load()` through the box now loads -- it said NOT_SUPPORTED
under Avoidant before -- so Defeatist's and Errant's prompts work under
it too. The files are Defeatist's directory, shared by all three.

**The release must have the files.** GFX_FONT_TAG is the version of the
feckless_graphics_handler built; feckless-libs' releases carry them
from v0.13.5 (its 9027 and 9028). This tree's lock still holds 7aa3e09
(v0.13.2), whose release has none, and whose card fonts were the older
six (Ark12 and Galmuri11, before feckless-libs' 9032 made them Fusion
Pixel). The next lock update -- this follows main -- moves it; until
then a download fails on the release, and `gen_uifont.py check` against
managed_components/ says the table is stale (it was cut from v0.13.5's
files). Commit the moved lock with this patch's table, or run
`./tools/gen_uifont.py` against whatever it moves to.

The licences on the settings page add Fusion Pixel, Cubic 11 and
Galmuri (`cmake/libversions.cmake`): their glyphs are in the firmware.
**`sdkconfig.defaults` changed: `rm sdkconfig` before the next build.**
Proof it took: `fonts: 5 of 5 font files loaded from
/sd/.feckless/fonts` in the log with a card that has them, at Info.

*Checked:* `make -C m5tab5/test/i18n` with `FECKLESS_GFX` (feckless-libs
v0.13.5) -- `i18n.py check`, `gen_uifont.py check`, i18ntest over 143
strings (2281 checks); every character of every translation and of
apps.txt is in ark12_min or the table. main.c, fonts.c, uifont.c,
uifont_tab.c, i18n_tab.c, wifiui.c, and feckless's gfx.c and fontfiles.c,
compiled for the P4 at -O2, -Og and -Os, `-Wall -Werror`, with the new
sdkconfig, against ESP-IDF 6.1.1, the registry components stubbed where
these files do not include them. *Not checked:* the link and its wrap,
a download, a Tab5. The new translations are Claude's and not yet read
by a native speaker.
