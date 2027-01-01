/*
 * PROJECT:     LiberNT NetLogon Service
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     RFC 2782 DNS SRV & MS-ADTS CLDAP DC discovery for Samba AD DC and FreeIPA
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "discovery.h"

static uint32_t NlReadLe32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static size_t AppendStr(char *Out, size_t Cap, size_t Pos, const char *Src)
{
    while (*Src && Pos + 1 < Cap)
        Out[Pos++] = *Src++;
    if (Pos < Cap)
        Out[Pos] = '\0';
    return Pos;
}

size_t NlBuildDcSrvQueryName(const char *DomainName, const char *SiteName, int KerberosOnly,
                             char *Out, size_t OutCapacity)
{
    size_t Pos = 0;

    if (!DomainName || !DomainName[0] || !Out || OutCapacity < 32)
        return 0;

    if (KerberosOnly)
    {
        Pos = AppendStr(Out, OutCapacity, Pos, "_kerberos._tcp.");
        if (SiteName && SiteName[0])
        {
            Pos = AppendStr(Out, OutCapacity, Pos, SiteName);
            Pos = AppendStr(Out, OutCapacity, Pos, "._sites.");
        }
        Pos = AppendStr(Out, OutCapacity, Pos, DomainName);
    }
    else
    {
        Pos = AppendStr(Out, OutCapacity, Pos, "_ldap._tcp.");
        if (SiteName && SiteName[0])
        {
            Pos = AppendStr(Out, OutCapacity, Pos, SiteName);
            Pos = AppendStr(Out, OutCapacity, Pos, "._sites.");
        }
        Pos = AppendStr(Out, OutCapacity, Pos, "dc._msdcs.");
        Pos = AppendStr(Out, OutCapacity, Pos, DomainName);
    }
    return (Pos + 1 < OutCapacity) ? Pos : 0;
}

int NlSelectBestSrvRecord(const NL_SRV_RECORD *Records, size_t Count)
{
    size_t i;
    int Best = -1;

    if (!Records || Count == 0)
        return -1;
    for (i = 0; i < Count; ++i)
    {
        if (Records[i].Target[0] == '\0' || Records[i].Port == 0)
            continue;
        if (Best < 0 ||
            Records[i].Priority < Records[Best].Priority ||
            (Records[i].Priority == Records[Best].Priority && Records[i].Weight > Records[Best].Weight))
        {
            Best = (int)i;
        }
    }
    return Best;
}

/* RFC 1035 compressed DNS label decoder with strict pointer-loop and bounds checks */
static int NlDecodeDnsName(const uint8_t *Packet, size_t PacketSize, size_t *Offset,
                           char *Out, size_t OutCap)
{
    size_t Cur = *Offset;
    size_t OutPos = 0;
    size_t Jumps = 0;
    int Jumped = 0;

    if (!Out || OutCap == 0)
        return 0;
    Out[0] = '\0';

    while (Cur < PacketSize)
    {
        uint8_t Len = Packet[Cur];
        if (Len == 0)
        {
            if (!Jumped)
                *Offset = Cur + 1;
            Out[OutPos] = '\0';
            return 1;
        }
        if ((Len & 0xC0) == 0xC0)
        {
            size_t Ptr;
            if (Cur + 1 >= PacketSize || ++Jumps > 16)
                return 0;
            Ptr = ((size_t)(Len & 0x3F) << 8) | Packet[Cur + 1];
            if (Ptr >= PacketSize)
                return 0;
            if (!Jumped)
            {
                *Offset = Cur + 2;
                Jumped = 1;
            }
            Cur = Ptr;
            continue;
        }
        if ((Len & 0xC0) != 0)
            return 0;
        ++Cur;
        if (Len > PacketSize - Cur)
            return 0;
        if (OutPos != 0)
        {
            if (OutPos + 1 >= OutCap)
                return 0;
            Out[OutPos++] = '.';
        }
        if (OutPos + Len >= OutCap)
            return 0;
        memcpy(Out + OutPos, Packet + Cur, Len);
        OutPos += Len;
        Cur += Len;
    }
    return 0;
}

int NlParseCldapSamLogonEx(const uint8_t *Packet, size_t PacketSize, NL_CLDAP_DC_INFO *InfoOut)
{
    size_t Off = 24;
    char UserUnused[64];

    if (!Packet || !InfoOut || PacketSize < 28)
        return 0;
    memset(InfoOut, 0, sizeof(*InfoOut));
    InfoOut->Opcode = NlReadLe32(Packet + 0);
    if (InfoOut->Opcode != NL_CLDAP_OPCODE_SAM_LOGON_RESPONSE_EX)
        return 0;
    /* Packet[4..7] = SbZ (must be 0), Packet[8..11] = Flags, Packet[12..27] = DomainGuid */
    InfoOut->Flags = NlReadLe32(Packet + 4);
    memcpy(InfoOut->DomainGuid, Packet + 8, 16);

    if (!NlDecodeDnsName(Packet, PacketSize, &Off, InfoOut->ForestName, sizeof(InfoOut->ForestName))) return 0;
    if (!NlDecodeDnsName(Packet, PacketSize, &Off, InfoOut->DomainName, sizeof(InfoOut->DomainName))) return 0;
    if (!NlDecodeDnsName(Packet, PacketSize, &Off, InfoOut->HostName, sizeof(InfoOut->HostName))) return 0;
    if (!NlDecodeDnsName(Packet, PacketSize, &Off, InfoOut->NetbiosDomain, sizeof(InfoOut->NetbiosDomain))) return 0;
    if (!NlDecodeDnsName(Packet, PacketSize, &Off, InfoOut->NetbiosHost, sizeof(InfoOut->NetbiosHost))) return 0;
    if (!NlDecodeDnsName(Packet, PacketSize, &Off, UserUnused, sizeof(UserUnused))) return 0;
    if (!NlDecodeDnsName(Packet, PacketSize, &Off, InfoOut->DcSiteName, sizeof(InfoOut->DcSiteName))) return 0;
    if (!NlDecodeDnsName(Packet, PacketSize, &Off, InfoOut->ClientSiteName, sizeof(InfoOut->ClientSiteName))) return 0;
    return 1;
}
