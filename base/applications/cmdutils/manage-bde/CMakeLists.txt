add_executable(manage-bde
    manage_bde.c
    manage_bde.rc)

set_module_type(manage-bde win32cui UNICODE)
add_importlibs(manage-bde fveapi msvcrt kernel32 ntdll)
add_cd_file(TARGET manage-bde DESTINATION libernt/system32 FOR all)
