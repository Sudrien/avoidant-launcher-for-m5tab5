# SPDX-License-Identifier: MIT

# console.c reads the USB-Serial/JTAG's FIFO directly during a transfer
# (its hal header is esp_hal_usb since IDF 6).
set(DUP_HAL_USB esp_hal_usb)

idf_component_register(
    SRCS "main.c" "install.c" "console.c" "vol.c"
         "ymodem.c" "sha256.c" "xfer.c" "elfrun.c"
         "settings.c"   # 0028
         "limport.c" "limport_core.c"   # 0045
         "wifiui.c"     # 0051
         "clock.c"      # 0052
         "elfsym.c"     # u-avoidant-0001
         "boxns.c"      # u-avoidant-0004
         "elfperm.c"    # u-avoidant-0009, listed by u-avoidant-0010
    INCLUDE_DIRS "."
    REQUIRES app_update esp_app_format spi_flash esp_partition bootloader_support nvs_flash
             fatfs sdmmc esp_driver_sdmmc esp_driver_usb_serial_jtag vfs
             esp_lcd esp_timer ${DUP_HAL_USB} feckless_graphics_handler feckless_drivers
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
)
