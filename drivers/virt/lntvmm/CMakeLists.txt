list(APPEND SOURCE
    vmm_core.c
    smp_apic.c
    npt_ept.c
    vmexit_emu.c
    runloop.c
    wx_guard.c
    vtl_guard.c
    lntvmm.c
    lntvmm.rc)

if(ARCH STREQUAL "amd64")
    list(APPEND SOURCE arch_amd64.c svm_vmx_asm.S)
else()
    list(APPEND SOURCE arch_stub.c)
endif()

add_library(lntvmm MODULE ${SOURCE})
set_module_type(lntvmm kernelmodedriver)
target_link_libraries(lntvmm ${PSEH_LIB})
add_importlibs(lntvmm ntoskrnl hal)
add_cd_file(TARGET lntvmm DESTINATION libernt/system32/drivers FOR all)
