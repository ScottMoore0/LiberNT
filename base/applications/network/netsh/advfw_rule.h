/*
 * PROJECT:     LiberNT Network Shell (netsh.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room netsh advfirewall rule syntax parser for WFP filter rules
 */

#ifndef _NETSH_ADVFW_RULE_H_
#define _NETSH_ADVFW_RULE_H_

#include <stdint.h>
#include <stddef.h>
#include "fwpkclnt_engine.h"

typedef struct _NETSH_ADVFW_PARSED_RULE
{
    char Name[64];
    FWP_FILTER_RULE Filter;
} NETSH_ADVFW_PARSED_RULE;

int NetshAdvFwParseIpv4Cidr(const char *Str, uint32_t *IpOut, uint8_t *PrefixOut);
int NetshAdvFwParseRule(int Argc, const char *const *Argv, NETSH_ADVFW_PARSED_RULE *Out);

#ifdef _WIN32
unsigned long NetshHandleAdvFirewall(int Argc, wchar_t **Argv);
#endif

#endif /* _NETSH_ADVFW_RULE_H_ */
