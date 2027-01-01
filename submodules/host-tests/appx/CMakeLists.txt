# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     MSIX/AppModel package identity and VFS deployment host tests
# COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>

host_c_test(NAME appx.package_identity SOURCE t_package_identity.c
            DEFINES __WINESRC__
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/windows.applicationmodel
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/winrt
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include/psdk
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined)

host_c_test(NAME appx.vfs_manifest SOURCE t_appx_vfs_manifest.c
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/base/services/appxsvc
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined)
