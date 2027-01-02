# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Deterministic ASan/UBSan corpus fuzzers over real kernel, NPFS, RTL, and DirectWrite sources
# COPYRIGHT:   Copyright 2026 LiberNT

host_c_test(NAME fuzz.npfs_ipc SOURCE t_fuzz_npfs_ipc.c COMPONENT npfs
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined)

host_c_test(NAME fuzz.ps_job_mitigation SOURCE t_fuzz_ps_job_mitigation.c COMPONENT ntoskrnl
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined)

host_c_test(NAME fuzz.rtl_acl_path SOURCE t_fuzz_rtl_acl_path.c COMPONENT rtl
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined)

host_c_test(NAME fuzz.dwrite_shaping_fallback SOURCE t_fuzz_dwrite_shaping_fallback.c
            DEFINES __WINESRC__ __LIBERNT__ _WINSOCK2API_ _WINSOCKAPI_
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/dwrite
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined m)
