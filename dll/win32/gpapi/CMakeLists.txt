spec2def(gpapi.dll gpapi.spec ADD_IMPORTLIB)

add_library(gpapi MODULE
    polparse.c
    gpapi_apply.c
    gpapi.c
    gpapi.rc
    ${CMAKE_CURRENT_BINARY_DIR}/gpapi.def)

set_module_type(gpapi win32dll UNICODE)
add_importlibs(gpapi advapi32 msvcrt kernel32 ntdll)
add_cd_file(TARGET gpapi DESTINATION libernt/system32 FOR all)
