# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     CNG bcrypt host tests
# COPYRIGHT:   Copyright 2026 LiberNT

host_c_test(NAME bcrypt.aes_gcm SOURCE t_aes_gcm.c
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/bcrypt
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/lib/3rdparty/symcrypt/inc
            DEFINES __WINESRC__ WINE_NO_TRACE_MSGS WINE_NO_DEBUG_MSGS
            OPTIONS -ffunction-sections -fdata-sections -fsanitize=address -fno-omit-frame-pointer
            LIBS -fsanitize=address -Wl,--gc-sections)

host_c_test(NAME bcrypt.pkcs7_padding SOURCE t_pkcs7_padding.c
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/bcrypt
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/lib/3rdparty/symcrypt/inc
            DEFINES __WINESRC__ WINE_NO_TRACE_MSGS WINE_NO_DEBUG_MSGS
            OPTIONS -ffunction-sections -fdata-sections -fsanitize=address -fno-omit-frame-pointer
            LIBS -fsanitize=address -Wl,--gc-sections)

host_c_test(NAME bcrypt.pbkdf2_setprop SOURCE t_pbkdf2_setprop.c
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/bcrypt
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/lib/3rdparty/symcrypt/inc
            DEFINES __WINESRC__ WINE_NO_TRACE_MSGS WINE_NO_DEBUG_MSGS
            OPTIONS -ffunction-sections -fdata-sections -fsanitize=address -fno-omit-frame-pointer
            LIBS -fsanitize=address -Wl,--gc-sections)
