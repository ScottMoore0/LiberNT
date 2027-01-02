host_c_test(NAME lntvmm.core SOURCE t_lntvmm_core.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include)

host_c_test(NAME lntvmm.smp_apic SOURCE t_lntvmm_smp_apic.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT} ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include ${LIBERNT_HOST_SOURCE_ROOT}/drivers/virt/lntvmm)

host_c_test(NAME lntvmm.virtio_vmm SOURCE t_lntvm_virtio.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm)

host_c_test(NAME lntvm.virtio_fs_net SOURCE t_lntvm_virtio_fs_net.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT} ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm)

host_c_test(NAME lntvmm.wsl_cli SOURCE t_wsl_cli.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/wsl)

host_c_test(NAME lntvmm.npt_vmcb SOURCE t_lntvmm_npt_vmcb.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include ${LIBERNT_HOST_SOURCE_ROOT}/drivers/virt/lntvmm)

host_c_test(NAME lntvmm.dma_uart SOURCE t_lntvm_dma_uart.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm)

host_c_test(NAME lntvm.virtio_balloon SOURCE t_lntvm_virtio_balloon.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT} ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm)

host_c_test(NAME lntvmm.vmexit_emu SOURCE t_lntvmm_vmexit.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include ${LIBERNT_HOST_SOURCE_ROOT}/drivers/virt/lntvmm)

host_c_test(NAME lntvmm.linux_boot SOURCE t_lntvm_linux_boot.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm)

host_c_test(NAME lntvmm.wx_guard SOURCE t_lntvmm_wx_guard.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include ${LIBERNT_HOST_SOURCE_ROOT}/drivers/virt/lntvmm)

host_c_test(NAME lntvmm.runloop SOURCE t_lntvmm_runloop.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include ${LIBERNT_HOST_SOURCE_ROOT}/drivers/virt/lntvmm)

host_c_test(NAME lntvmm.9p_loop SOURCE t_lntvm_9p_loop.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm)

host_c_test(NAME lntvmm.vtl_guard SOURCE t_lntvmm_vtl_guard.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT} ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include ${LIBERNT_HOST_SOURCE_ROOT}/drivers/virt/lntvmm)
