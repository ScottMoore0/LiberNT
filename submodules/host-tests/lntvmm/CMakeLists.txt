host_c_test(NAME lntvmm.core SOURCE t_lntvmm_core.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include)

host_c_test(NAME lntvmm.virtio_vmm SOURCE t_lntvm_virtio.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm)

host_c_test(NAME lntvmm.wsl_cli SOURCE t_wsl_cli.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/wsl)
