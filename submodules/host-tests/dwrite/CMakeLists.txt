# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     DirectWrite font fallback host-native tests
# COPYRIGHT:   Copyright 2026 LiberNT

host_c_test(NAME dwrite.fallback_priority SOURCE t_fallback_priority.c
            DEFINES __WINESRC__ __LIBERNT__ _WINSOCK2API_ _WINSOCKAPI_
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/dwrite
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined m)

host_c_test(NAME d2d1.world_bounds SOURCE t_d2d1_world_bounds.c
            DEFINES __WINESRC__ __LIBERNT__ _WINSOCK2API_ _WINSOCKAPI_
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/directx/d2d1
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined m)
