# SPDX-License-Identifier: MIT

idf_component_register(
    SRCS "main.c" "install.c" "console.c" "vol.c"
         "sha256.c" "elfrun.c"   # u-avoidant-0015: ymodem.c, xfer.c to feckless_console
         "settings.c"   # 0028
         "limport.c" "limport_core.c"   # 0045
         "wifiui.c"     # 0051
         "clock.c"      # 0052
         "elfsym.c"     # u-avoidant-0001
         "boxns.c"      # u-avoidant-0004
         "elfperm.c"    # u-avoidant-0009, listed by u-avoidant-0010
         "i18n.c" "i18n_tab.c"   # u-avoidant-0016: the screen's languages (tools/i18n.py)
         "fonts.c"      # u-avoidant-0017: the card's fonts, and the prompt to fetch them
         "uifont.c" "uifont_tab.c"   # u-avoidant-0017: the words' glyphs, built in (tools/gen_uifont.py)
    INCLUDE_DIRS "."
    REQUIRES app_update esp_app_format spi_flash esp_partition bootloader_support nvs_flash
             fatfs sdmmc esp_driver_sdmmc esp_driver_usb_serial_jtag vfs
             esp_lcd esp_timer feckless_graphics_handler feckless_drivers
             feckless_storage_handler feckless_abi feckless_abi_storage
             feckless_abi_nvs feckless_nvs_handler   # 0035
             feckless_abi_camera                     # 0036
             feckless_abi_network                    # 0041
             feckless_abi_image feckless_abi_crypto  # 0048
             feckless_abi_audio                      # 0049
             feckless_network_handler                # 0045: wifistore_save()
             feckless_keyboard                       # 0051
             feckless_umode feckless_box_calls       # u-avoidant-0001: apps in a box
             feckless_mail                           # 0062: mailsend() for a boxed app
             feckless_console                        # u-avoidant-0015: the console, moved there
)

# u-avoidant-0017: gfx.c's call to the card's fonts lands in uifont.c
# first, so every language's words -- Avoidant's and its apps' -- draw
# without the card (tools/gen_uifont.py). -u keeps the wrapper in from
# libmain.a. Defeatist's 9007.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=fontfiles_glyph" "-Wl,-u,__wrap_fontfiles_glyph")
