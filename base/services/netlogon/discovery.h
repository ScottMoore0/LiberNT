/*
 * PROJECT:     LiberNT NetLogon Service
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     RFC 2782 DNS SRV & MS-ADTS CLDAP DC discovery for Samba AD DC and FreeIPA
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _NETLOGON_DISCOVERY_H_
#define _NETLOGON_DISCOVERY_H_

#include <stdint.h>
#include <stddef.h>

#define NL_CLDAP_OPCODE_SAM_LOGON_RESPONSE_EX 23U
#define NL_MAX_DNS_NAME 256U

typedef struct _NL_SRV_RECORD
{
    uint16_t Priority;
    uint16_t Weight;
    uint16_t Port;
    char Target[NL_MAX_DNS_NAME];
} NL_SRV_RECORD;

typedef struct _NL_CLDAP_DC_INFO
{
    uint32_t Opcode;
    uint32_t Flags;
    uint8_t DomainGuid[16];
    char ForestName[NL_MAX_DNS_NAME];
    char DomainName[NL_MAX_DNS_NAME];
    char HostName[NL_MAX_DNS_NAME];
    char NetbiosDomain[64];
    char NetbiosHost[64];
    char DcSiteName[64];
    char ClientSiteName[64];
} NL_CLDAP_DC_INFO;

size_t NlBuildDcSrvQueryName(const char *DomainName, const char *SiteName, int KerberosOnly,
                             char *Out, size_t OutCapacity);
int NlSelectBestSrvRecord(const NL_SRV_RECORD *Records, size_t Count);
int NlParseCldapSamLogonEx(const uint8_t *Packet, size_t PacketSize, NL_CLDAP_DC_INFO *InfoOut);

#endif /* _NETLOGON_DISCOVERY_H_ */
