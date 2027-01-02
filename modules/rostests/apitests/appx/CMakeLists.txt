list(APPEND SOURCE
    PackageIdentity.c
    testlist.c)

add_executable(appx_apitest ${SOURCE})
set_module_type(appx_apitest win32cui)
target_link_libraries(appx_apitest uuid)
add_importlibs(appx_apitest combase ole32 msvcrt kernel32 ntdll)
add_rostests_file(TARGET appx_apitest)
