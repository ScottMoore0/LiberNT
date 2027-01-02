
include(${LIBERNT_SOURCE_DIR}/sdk/lib/drivers/softgpu/softgpu.cmake)
spec2def(viogpu3d.sys ${SOFTGPU_ENGINE_SPEC} ADD_IMPORTLIB)

remove_definitions(-D_WIN32_WINNT=${LIBERNT_TARGET_NT})
remove_definitions(-DWINVER=${LIBERNT_TARGET_NT})
add_definitions(-D_WIN32_WINNT=0x0603 -DWINVER=0x0603)
add_definitions(-DNTDDI_VERSION=0x06030000)

remove_definitions(-DDXGKDDI_INTERFACE_VERSION=0x1052)
add_definitions(-DDXGKDDI_INTERFACE_VERSION=0x11007)

add_library(viogpu3d MODULE
    platform_viogpu3d.c
    viogpu3d_cmd.c
    virtio_pci.c
    virtio_mmio_hw.c
    virgl_escape.c
    viogpu3d.rc
    ${CMAKE_CURRENT_BINARY_DIR}/viogpu3d.def)

set_module_type(viogpu3d kernelmodedriver)
add_softgpu_engine(viogpu3d_engine
    DEFINITIONS
    SOFTGPU_PLATFORM_PRIVATE_ESCAPE=1)
target_link_libraries(viogpu3d viogpu3d_engine displib)
add_importlibs(viogpu3d ntoskrnl hal)
add_cd_file(TARGET viogpu3d DESTINATION libernt/system32/drivers FOR all)
add_driver_inf(viogpu3d viogpu3d.inf)
