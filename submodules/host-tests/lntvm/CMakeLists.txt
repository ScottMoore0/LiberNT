# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     Build lntvm ephemeral sandbox CoW overlay tests
# COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>

host_c_test(NAME lntvm.sandbox_cow SOURCE t_lntvm_sandbox_cow.c
    INCLUDES ${LIBERNT_HOST_SOURCE_ROOT} ${LIBERNT_HOST_SOURCE_ROOT}/base/applications/lntvm)
