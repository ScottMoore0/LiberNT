add_library(wintun_ring STATIC
    wintun_ring.c
    wintun_ring.h
    wintun_wg.c
    wintun_wg.h)

add_library(wintun MODULE
    wintun_drv.c
    wintun_ring.c
    wintun_wg.c)
set_module_type(wintun kernelmodedriver)
add_importlibs(wintun ntoskrnl hal)
add_cd_file(TARGET wintun DESTINATION libernt/system32/drivers FOR all)
