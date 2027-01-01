/*
 * PROJECT:     LiberNT Network Shell (netsh.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room netsh advfirewall rule syntax parser for WFP filter rules
 */

#include <string.h>
#include "advfw_rule.h"

static int AsciiEqI(const char *A, const char *B)
{
    while (*A && *B)
    {
        char ca = (*A >= 'A' && *A <= 'Z') ? (char)(*A + 32) : *A;
        char cb = (*B >= 'A' && *B <= 'Z') ? (char)(*B + 32) : *B;
        if (ca != cb)
            return 0;
        A++;
        B++;
    }
    return (*A == '\0' && *B == '\0') ? 1 : 0;
}

static int ParseU32(const char *S, uint32_t *Out)
{
    uint32_t Val = 0;
    if (!S || !*S)
        return 0;
    while (*S)
    {
        if (*S < '0' || *S > '9')
            return 0;
        if (Val > 429496729U)
            return 0;
        Val = Val * 10U + (uint32_t)(*S - '0');
        S++;
    }
    *Out = Val;
    return 1;
}

int NetshAdvFwParseIpv4Cidr(const char *Str, uint32_t *IpOut, uint8_t *PrefixOut)
{
    uint32_t Octets[4];
    uint32_t Prefix = 32U;
    const char *P = Str;
    int i;

    if (!Str || !IpOut || !PrefixOut)
        return 0;
    if (AsciiEqI(Str, "any"))
    {
        *IpOut = 0U;
        *PrefixOut = 0U;
        return 1;
    }

    for (i = 0; i < 4; ++i)
    {
        uint32_t Val = 0;
        int Digits = 0;
        while (*P >= '0' && *P <= '9')
        {
            Val = Val * 10U + (uint32_t)(*P - '0');
            if (Val > 255U)
                return 0;
            P++;
            Digits++;
        }
        if (Digits == 0)
            return 0;
        Octets[i] = Val;
        if (i < 3)
        {
            if (*P != '.')
                return 0;
            P++;
        }
    }

    if (*P == '/')
    {
        P++;
        if (!ParseU32(P, &Prefix) || Prefix > 32U)
            return 0;
    }
    else if (*P != '\0')
    {
        return 0;
    }

    *IpOut = (Octets[0] << 24) | (Octets[1] << 16) | (Octets[2] << 8) | Octets[3];
    *PrefixOut = (uint8_t)Prefix;
    return 1;
}

int NetshAdvFwParseRule(int Argc, const char *const *Argv, NETSH_ADVFW_PARSED_RULE *Out)
{
    int i;
    int HasDir = 0, HasAction = 0;

    if (!Out || Argc <= 0 || !Argv)
        return 0;

    memset(Out, 0, sizeof(*Out));
    Out->Filter.Weight = 100ULL;

    for (i = 0; i < Argc; ++i)
    {
        const char *Arg = Argv[i];
        const char *Eq;
        char Key[24];
        size_t KeyLen;
        const char *Val;

        if (!Arg)
            return 0;
        Eq = strchr(Arg, '=');
        if (!Eq || Eq == Arg)
            return 0;
        KeyLen = (size_t)(Eq - Arg);
        if (KeyLen >= sizeof(Key))
            return 0;
        memcpy(Key, Arg, KeyLen);
        Key[KeyLen] = '\0';
        Val = Eq + 1;

        if (AsciiEqI(Key, "name"))
        {
            size_t NLen = strlen(Val);
            if (NLen == 0U || NLen >= sizeof(Out->Name))
                return 0;
            memcpy(Out->Name, Val, NLen + 1U);
        }
        else if (AsciiEqI(Key, "dir"))
        {
            if (AsciiEqI(Val, "in"))
                Out->Filter.Direction = FWP_DIR_INBOUND;
            else if (AsciiEqI(Val, "out"))
                Out->Filter.Direction = FWP_DIR_OUTBOUND;
            else
                return 0;
            HasDir = 1;
        }
        else if (AsciiEqI(Key, "action"))
        {
            if (AsciiEqI(Val, "allow"))
                Out->Filter.Action = FWP_ACTION_PERMIT;
            else if (AsciiEqI(Val, "block"))
                Out->Filter.Action = FWP_ACTION_BLOCK;
            else
                return 0;
            HasAction = 1;
        }
        else if (AsciiEqI(Key, "protocol"))
        {
            if (AsciiEqI(Val, "TCP"))
                Out->Filter.Protocol = 6U;
            else if (AsciiEqI(Val, "UDP"))
                Out->Filter.Protocol = 17U;
            else if (AsciiEqI(Val, "ICMP") || AsciiEqI(Val, "ICMPV4"))
                Out->Filter.Protocol = 1U;
            else if (AsciiEqI(Val, "ANY"))
                Out->Filter.Protocol = 0U;
            else
                return 0;
        }
        else if (AsciiEqI(Key, "localport") || AsciiEqI(Key, "remoteport"))
        {
            const char *Dash;
            if (AsciiEqI(Val, "any"))
            {
                Out->Filter.DstPortMin = 0U;
                Out->Filter.DstPortMax = 0U;
            }
            else if ((Dash = strchr(Val, '-')) != NULL)
            {
                char Lo[16];
                size_t LoLen = (size_t)(Dash - Val);
                uint32_t P1 = 0, P2 = 0;
                if (LoLen == 0U || LoLen >= sizeof(Lo))
                    return 0;
                memcpy(Lo, Val, LoLen);
                Lo[LoLen] = '\0';
                if (!ParseU32(Lo, &P1) || !ParseU32(Dash + 1, &P2) ||
                    P1 == 0U || P1 > 65535U || P2 > 65535U || P1 > P2)
                    return 0;
                Out->Filter.DstPortMin = (uint16_t)P1;
                Out->Filter.DstPortMax = (uint16_t)P2;
            }
            else
            {
                uint32_t Port = 0;
                if (!ParseU32(Val, &Port) || Port == 0U || Port > 65535U)
                    return 0;
                Out->Filter.DstPortMin = (uint16_t)Port;
                Out->Filter.DstPortMax = (uint16_t)Port;
            }
        }
        else if (AsciiEqI(Key, "remoteip"))
        {
            uint32_t Ip = 0;
            uint8_t Pref = 0;
            if (!NetshAdvFwParseIpv4Cidr(Val, &Ip, &Pref))
                return 0;
            if (Out->Filter.Direction == FWP_DIR_OUTBOUND)
            {
                Out->Filter.DstIpv4 = Ip;
                Out->Filter.DstPrefixLen = Pref;
            }
            else
            {
                Out->Filter.SrcIpv4 = Ip;
                Out->Filter.SrcPrefixLen = Pref;
            }
        }
        else
        {
            return 0;
        }
    }

    return (Out->Name[0] != '\0' && HasDir && HasAction) ? 1 : 0;
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

static HANDLE OpenFwpDevice(void)
{
    return CreateFileW(L"\\\\.\\Tcp", GENERIC_READ | GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
}

unsigned long NetshHandleAdvFirewall(int Argc, wchar_t **Argv)
{
    HANDLE hDev;
    DWORD Bytes = 0;

    if (Argc < 4 || _wcsicmp(Argv[1], L"firewall") != 0)
    {
        wprintf(L"Usage: netsh advfirewall firewall <add|delete|show> rule ...\n");
        return ERROR_INVALID_PARAMETER;
    }

    hDev = OpenFwpDevice();
    if (hDev == INVALID_HANDLE_VALUE)
    {
        DWORD Err = GetLastError();
        wprintf(L"Failed to open WFP kernel device (err=%lu).\n", Err);
        return Err;
    }

    if (_wcsicmp(Argv[2], L"add") == 0 && _wcsicmp(Argv[3], L"rule") == 0)
    {
        char ArgBufs[24][128];
        const char *AsciiArgs[24];
        int Count = 0, i;
        NETSH_ADVFW_PARSED_RULE Parsed;
        uint32_t FilterId = 0;

        for (i = 4; i < Argc && Count < 24; ++i)
        {
            int n = WideCharToMultiByte(CP_ACP, 0, Argv[i], -1, ArgBufs[Count], (int)sizeof(ArgBufs[Count]), NULL, NULL);
            if (n > 0)
                { AsciiArgs[Count] = ArgBufs[Count]; Count++; }
        }
        if (!NetshAdvFwParseRule(Count, AsciiArgs, &Parsed))
        {
            CloseHandle(hDev);
            wprintf(L"Invalid advfirewall add rule syntax.\n");
            return ERROR_INVALID_PARAMETER;
        }
        memcpy(Parsed.Filter.Name, Parsed.Name, sizeof(Parsed.Filter.Name));
        if (!DeviceIoControl(hDev, IOCTL_FWPKCLNT_ADD_RULE, &Parsed.Filter, sizeof(Parsed.Filter),
                             &FilterId, sizeof(FilterId), &Bytes, NULL))
        {
            DWORD Err = GetLastError();
            CloseHandle(hDev);
            wprintf(L"Failed to install WFP rule (err=%lu).\n", Err);
            return Err;
        }
        CloseHandle(hDev);
        wprintf(L"Ok. Installed WFP filter id=%lu\n", (unsigned long)FilterId);
        return ERROR_SUCCESS;
    }
    else if (_wcsicmp(Argv[2], L"delete") == 0 && _wcsicmp(Argv[3], L"rule") == 0)
    {
        char NameBuf[FWP_RULE_NAME_MAX] = {0};
        int i;
        for (i = 4; i < Argc; ++i)
        {
            if (_wcsnicmp(Argv[i], L"name=", 5) == 0)
            {
                WideCharToMultiByte(CP_ACP, 0, Argv[i] + 5, -1, NameBuf, sizeof(NameBuf), NULL, NULL);
                break;
            }
        }
        if (!NameBuf[0])
        {
            CloseHandle(hDev);
            return ERROR_INVALID_PARAMETER;
        }
        if (AsciiEqI(NameBuf, "all"))
        {
            BOOL Ok = DeviceIoControl(hDev, IOCTL_FWPKCLNT_CLEAR_RULES, NULL, 0, NULL, 0, &Bytes, NULL);
            DWORD Err = Ok ? ERROR_SUCCESS : GetLastError();
            CloseHandle(hDev);
            if (Ok) wprintf(L"Ok. Cleared all WFP filters.\n");
            return Err;
        }
        else
        {
            uint32_t Removed = 0;
            BOOL Ok = DeviceIoControl(hDev, IOCTL_FWPKCLNT_DEL_RULE_NAME, NameBuf, (DWORD)(strlen(NameBuf) + 1),
                                      &Removed, sizeof(Removed), &Bytes, NULL);
            DWORD Err = Ok ? ERROR_SUCCESS : GetLastError();
            CloseHandle(hDev);
            if (Ok) wprintf(L"Ok. Deleted %lu rule(s).\n", (unsigned long)Removed);
            return Err;
        }
    }
    else if (_wcsicmp(Argv[2], L"show") == 0 && _wcsicmp(Argv[3], L"rule") == 0)
    {
        FWP_FILTER_STATS Stats;
        memset(&Stats, 0, sizeof(Stats));
        if (!DeviceIoControl(hDev, IOCTL_FWPKCLNT_GET_STATS, NULL, 0,
                             &Stats, sizeof(Stats), &Bytes, NULL))
        {
            DWORD Err = GetLastError();
            CloseHandle(hDev);
            return Err;
        }
        CloseHandle(hDev);
        wprintf(L"WFP ActiveRules=%lu PacketsEvaluated=%llu PacketsBlocked=%llu PacketsPermitted=%llu\n",
                (unsigned long)Stats.ActiveRules,
                (unsigned long long)Stats.PacketsEvaluated,
                (unsigned long long)Stats.PacketsBlocked,
                (unsigned long long)Stats.PacketsPermitted);
        return ERROR_SUCCESS;
    }

    CloseHandle(hDev);
    return ERROR_INVALID_PARAMETER;
}
#endif
