# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     WinUI 3, FrameworkUDK, and CoreTextInput host tests
# COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>

host_c_test(NAME frameworkudk.core_text_input SOURCE t_core_text_input.c
            DEFINES __WINESRC__
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/windows.ui.core.textinput
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/winrt
                     ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include/wine
                     ${LIBERNT_BINARY_DIR}/sdk/include/psdk
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined)

host_c_test(NAME frameworkudk.xaml_controls SOURCE t_xaml_controls.c
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/windows.ui.xaml
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined)

host_c_test(NAME frameworkudk.xaml_islands SOURCE t_xaml_islands.c
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/windows.ui.xaml
                     ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/microsoft.internal.frameworkudk.system
            OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer
            LIBS -fsanitize=address,undefined)
