host_c_test(NAME fvevol.xts_metadata SOURCE t_fvevol_xts.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/drivers/storage/fvevol)

host_c_test(NAME fvevol.boot_handoff SOURCE t_fvevol_boot_handoff.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/drivers/storage/fvevol)

host_c_test(NAME fvevol.boot_unlock SOURCE t_fvevol_boot_unlock.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/drivers/storage/fvevol)

host_c_test(NAME fvevol.sector_filter SOURCE t_fvevol_sector_filter.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/drivers/storage/fvevol)
