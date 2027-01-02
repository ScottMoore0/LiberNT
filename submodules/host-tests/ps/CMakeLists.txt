# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Process and job object kernel host-native tests
# COPYRIGHT:   Copyright 2026 LiberNT

host_c_test(NAME ps.job_cpu_rate_control SOURCE t_job_cpu_rate_control.c COMPONENT ntoskrnl)
host_c_test(NAME ps.job_notification_limits SOURCE t_job_notification_limits.c COMPONENT ntoskrnl)
host_c_test(NAME ps.mitigation_policy SOURCE t_mitigation_policy.c COMPONENT ntoskrnl)
