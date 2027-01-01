host_c_test(NAME lntvmm.core SOURCE t_lntvmm_core.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include)

host_c_test(NAME lntvmm.virtio_vmm SOURCE t_lntvm_virtio.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm)
