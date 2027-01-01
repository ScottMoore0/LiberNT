# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Per-Monitor DPI v2, Virtual Desktops, Clipboard History, and UIA tests
# COPYRIGHT:   Copyright 2026 LiberNT

add_executable(shell_dpi_vdesktop_clip_uia t_dpi_vdesktop_clip_uia.c)
target_include_directories(shell_dpi_vdesktop_clip_uia PRIVATE
    ${LIBERNT_HOST_SOURCE_ROOT}
    ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/uiautomationcore)
target_compile_definitions(shell_dpi_vdesktop_clip_uia PRIVATE __LIBERNT__=1)
target_compile_options(shell_dpi_vdesktop_clip_uia PRIVATE -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer)
target_link_options(shell_dpi_vdesktop_clip_uia PRIVATE -fsanitize=address,undefined)
add_test(NAME shell.dpi_vdesktop_clip_uia COMMAND shell_dpi_vdesktop_clip_uia)
