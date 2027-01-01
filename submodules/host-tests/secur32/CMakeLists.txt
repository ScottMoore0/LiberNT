# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Security support provider host-test build configuration
# COPYRIGHT:   Copyright 2026 LiberNT

host_c_test(NAME secur32.schannel_threads SOURCE t_schannel_threads.c COMPONENT secur32 LIBS pthread
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/libernt/libs/psa ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/libernt/libs/mbedtls)

host_c_test(NAME secur32.open_enterprise_identity SOURCE t_open_enterprise_identity.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/services/netlogon)

host_c_test(NAME secur32.krb5_rfc4120 SOURCE t_krb5_rfc4120.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/services/netlogon)

host_c_test(NAME secur32.ad_join SOURCE t_ad_join.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/services/netlogon)

host_c_test(NAME secur32.ad_wire_gpapi SOURCE t_ad_wire_gpapi.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/services/netlogon ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/gpapi)
