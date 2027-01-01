add_definitions(
    -DNDIS620_MINIPORT
    -DNDIS_MINIPORT_DRIVER)

add_library(iwlwifi MODULE iwlwifi.c fw_tlv.c iwlwifi.h iwlwifi.rc)
set_module_type(iwlwifi kernelmodedriver)
add_importlibs(iwlwifi ndis ntoskrnl hal)
add_cd_file(TARGET iwlwifi DESTINATION libernt/system32/drivers NO_CAB FOR all)
add_driver_inf(iwlwifi netiwlwifi.inf)
