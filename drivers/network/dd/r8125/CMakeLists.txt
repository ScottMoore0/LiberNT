#
# PROJECT:     LiberNT Realtek PCIe 2.5GbE/GbE NDIS 6.20 Miniport
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     RTL8125/RTL8126/RTL8168 PCIe NIC build rules
# COPYRIGHT:   Copyright 2026 LiberNT
#

add_definitions(
    -DNDIS620_MINIPORT
    -DNDIS_MINIPORT_DRIVER)

add_library(r8125 MODULE r8125.c hardware.c r8125.h r8125.rc)
set_module_type(r8125 kernelmodedriver)
add_importlibs(r8125 ndis ntoskrnl hal)
add_cd_file(TARGET r8125 DESTINATION libernt/system32/drivers NO_CAB FOR all)
add_driver_inf(r8125 netr8125.inf)
