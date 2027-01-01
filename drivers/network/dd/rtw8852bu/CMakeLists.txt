#
# PROJECT:     LiberNT Realtek RTL8852BU/RTL8832BU Native 802.11 USB Miniport
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     RTL8852BU/RTL8832BU Wi-Fi 6 USB miniport build rules
# COPYRIGHT:   Copyright 2026 LiberNT
#

add_definitions(
    -DNDIS620_MINIPORT
    -DNDIS_MINIPORT_DRIVER)

add_library(rtw8852bu MODULE rtw8852bu.c usb.c oid.c rtw8852bu.h rtw8852bu.rc)
set_module_type(rtw8852bu kernelmodedriver)
add_importlibs(rtw8852bu ndis ntoskrnl hal usbd)
add_cd_file(TARGET rtw8852bu DESTINATION libernt/system32/drivers NO_CAB FOR all)
add_driver_inf(rtw8852bu netrtw8852bu.inf)
