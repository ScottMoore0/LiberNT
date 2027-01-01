spec2def(winhvplatform.dll winhvplatform.spec ADD_IMPORTLIB)

add_library(winhvplatform MODULE
    winhvplatform.c
    winhvplatform.rc
    ${CMAKE_CURRENT_BINARY_DIR}/winhvplatform.def)

set_module_type(winhvplatform win32dll UNICODE)
add_importlibs(winhvplatform msvcrt kernel32 ntdll)
add_cd_file(TARGET winhvplatform DESTINATION libernt/system32 FOR all)
