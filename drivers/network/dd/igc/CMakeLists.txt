add_definitions(
    -DNDIS620_MINIPORT
    -DNDIS_MINIPORT_DRIVER)

add_library(igc MODULE igc.c hardware.c igc.h igc.rc)
set_module_type(igc kernelmodedriver)
add_importlibs(igc ndis ntoskrnl hal)
add_cd_file(TARGET igc DESTINATION libernt/system32/drivers NO_CAB FOR all)
add_driver_inf(igc netigc.inf)
