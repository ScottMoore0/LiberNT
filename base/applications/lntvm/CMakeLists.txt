add_executable(lntvm
    virtio_dev.c
    sandbox_cow.c
    vq_uart.c
    linux_boot.c
    p9_runner.c
    main.c
    virtio_fs_net.c
    lntvm.rc)

set_module_type(lntvm win32cui UNICODE)
target_sources(lntvm PRIVATE virtio_balloon.c)
add_importlibs(lntvm winhvplatform msvcrt kernel32 ntdll)
add_cd_file(TARGET lntvm DESTINATION libernt/system32 FOR all)
target_sources(lntvm PRIVATE wslg_bridge.c)
