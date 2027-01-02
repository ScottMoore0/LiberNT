add_executable(lntvm
    virtio_dev.c
    vq_uart.c
    linux_boot.c
    p9_runner.c
    main.c
    lntvm.rc)

set_module_type(lntvm win32cui UNICODE)
add_importlibs(lntvm winhvplatform msvcrt kernel32 ntdll)
add_cd_file(TARGET lntvm DESTINATION libernt/system32 FOR all)
target_sources(lntvm PRIVATE wslg_bridge.c)
