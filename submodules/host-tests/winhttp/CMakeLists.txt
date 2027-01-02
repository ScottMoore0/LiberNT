# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     WinHTTP URL and option conformance host tests
# COPYRIGHT:   Copyright 2026 LiberNT

host_c_test(NAME winhttp.url SOURCE t_url.c
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/winhttp ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
            DEFINES __WINESRC__ WINE_NO_TRACE_MSGS WINE_NO_DEBUG_MSGS
            OPTIONS -ffunction-sections -fdata-sections -fsanitize=address -fno-omit-frame-pointer
            LIBS -fsanitize=address -Wl,--gc-sections)

host_c_test(NAME winhttp.options SOURCE t_options.c
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/winhttp ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
            DEFINES __WINESRC__ WINE_NO_TRACE_MSGS WINE_NO_DEBUG_MSGS
            OPTIONS -ffunction-sections -fdata-sections -fsanitize=address -fno-omit-frame-pointer
            LIBS -fsanitize=address -Wl,--gc-sections)
