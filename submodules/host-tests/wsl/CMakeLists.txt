# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     Build WSLg surface bridge and wsl.exe M5.2 CLI tests
# COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>

host_c_test(NAME wsl.wslg_bridge SOURCE t_wslg_bridge.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT} ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/wsl)
