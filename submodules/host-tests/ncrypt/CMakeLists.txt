# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Key storage library tests
# COPYRIGHT:   Copyright 2026 LiberNT

host_c_test(NAME ncrypt.key_enumeration SOURCE t_key_enumeration.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/ncrypt)

host_c_test(NAME ncrypt.tpm2_ksp SOURCE t_tpm2_ksp.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/ncrypt)

host_c_test(NAME ncrypt.tpm2_policy_fido2 SOURCE t_tpm2_policy_fido2.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT} ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/ncrypt)
