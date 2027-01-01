list(APPEND SOURCE
    vmm_core.c
    lntvmm.c
    lntvmm.rc)

if(ARCH STREQUAL "amd64")
    list(APPEND SOURCE arch_amd64.c)
else()
    list(APPEND SOURCE arch_stub.c)
endif()

add_library(lntvmm MODULE ${SOURCE})
set_module_type(lntvmm kernelmodedriver)
add_importlibs(lntvmm ntoskrnl hal)
add_cd_file(TARGET lntvmm DESTINATION libernt/system32/drivers FOR all)
