add_library(fvevol MODULE
    xts.c
    metadata.c
    boot_unlock.c
    sector_filter.c
    fvevol.c
    fvevol.rc)

set_module_type(fvevol kernelmodedriver)
add_importlibs(fvevol ntoskrnl hal)
add_cd_file(TARGET fvevol DESTINATION libernt/system32/drivers FOR all)
