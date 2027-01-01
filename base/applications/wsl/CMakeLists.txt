add_executable(wsl
    wsl_parse.c
    main.c
    wsl.rc)

set_module_type(wsl win32cui UNICODE)
add_importlibs(wsl winhvplatform advapi32 msvcrt kernel32 ntdll)
add_cd_file(TARGET wsl DESTINATION libernt/system32 FOR all)
