# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     User32 Per-Monitor DPI v2 host tests
# COPYRIGHT:   Copyright 2026 LiberNT

host_c_test(NAME user32.dpi_context SOURCE t_dpi_context.c
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/subsystems/win/win32k/user/user32/include
            OPTIONS -ffunction-sections -fdata-sections -fsanitize=address -fno-omit-frame-pointer
            LIBS -fsanitize=address -Wl,--gc-sections)
