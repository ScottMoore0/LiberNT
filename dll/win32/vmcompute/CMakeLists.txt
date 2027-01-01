spec2def(vmcompute.dll vmcompute.spec ADD_IMPORTLIB)

add_library(vmcompute MODULE
    vmcompute.c
    vmcompute.rc
    ${CMAKE_CURRENT_BINARY_DIR}/vmcompute.def)

set_module_type(vmcompute win32dll UNICODE)
add_importlibs(vmcompute msvcrt kernel32 ntdll)
add_cd_file(TARGET vmcompute DESTINATION libernt/system32 FOR all)
