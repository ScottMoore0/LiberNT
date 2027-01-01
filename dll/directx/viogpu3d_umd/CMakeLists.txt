
spec2def(viogpu3d_umd.dll viogpu3d_umd.spec)

include_directories(${LIBERNT_SOURCE_DIR}/drivers/directx/viogpu3d)

add_library(viogpu3d_umd MODULE
    viogpu3d_umd_core.c
    viogpu3d_umd.c
    ${LIBERNT_SOURCE_DIR}/drivers/directx/viogpu3d/viogpu3d_cmd.c
    ${LIBERNT_SOURCE_DIR}/drivers/directx/viogpu3d/virgl_escape.c
    ${CMAKE_CURRENT_BINARY_DIR}/viogpu3d_umd.def)

set_module_type(viogpu3d_umd win32dll ENTRYPOINT DllMain 12)
add_importlibs(viogpu3d_umd msvcrt kernel32 ntdll)
add_dependencies(viogpu3d_umd psdk)
add_cd_file(TARGET viogpu3d_umd DESTINATION libernt/system32 FOR all)
