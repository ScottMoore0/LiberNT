# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Build kernel security AppContainer / LowBox SeAccessCheck tests
# COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>

host_c_test(NAME se.appcontainer_access SOURCE t_se_appcontainer_access.c COMPONENT ntoskrnl)
