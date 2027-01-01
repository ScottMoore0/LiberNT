include(${LIBERNT_SOURCE_DIR}/sdk/lib/drivers/softgpu/softgpu.cmake)
spec2def(amdgpu.sys ${SOFTGPU_ENGINE_SPEC} ADD_IMPORTLIB)

remove_definitions(-D_WIN32_WINNT=${LIBERNT_TARGET_NT})
remove_definitions(-DWINVER=${LIBERNT_TARGET_NT})
add_definitions(-D_WIN32_WINNT=0x0603 -DWINVER=0x0603)
add_definitions(-DNTDDI_VERSION=0x06030000)

remove_definitions(-DDXGKDDI_INTERFACE_VERSION=0x1052)
add_definitions(-DDXGKDDI_INTERFACE_VERSION=0x11007)

add_library(amdgpu MODULE
    platform_amdgpu.c
    pm4_ring.c
    amdgpu.rc
    ${CMAKE_CURRENT_BINARY_DIR}/amdgpu.def)

set_module_type(amdgpu kernelmodedriver)
target_link_libraries(amdgpu softgpu_engine displib)
add_importlibs(amdgpu ntoskrnl hal)
add_cd_file(TARGET amdgpu DESTINATION libernt/system32/drivers FOR all)
add_driver_inf(amdgpu amdgpu.inf)
