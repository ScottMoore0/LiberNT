spec2def(fveapi.dll fveapi.spec ADD_IMPORTLIB)

add_library(fveapi MODULE
    fveapi.c
    ${LIBERNT_SOURCE_DIR}/drivers/storage/fvevol/xts.c
    ${LIBERNT_SOURCE_DIR}/drivers/storage/fvevol/metadata.c
    fveapi.rc
    ${CMAKE_CURRENT_BINARY_DIR}/fveapi.def)

set_module_type(fveapi win32dll UNICODE)
add_importlibs(fveapi msvcrt kernel32 ntdll)
add_cd_file(TARGET fveapi DESTINATION libernt/system32 FOR all)
