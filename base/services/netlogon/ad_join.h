/*
 * PROJECT:     LiberNT Netlogon Service (Open Enterprise Identity)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Samba 4 AD / FreeIPA CLDAP Netlogon ping, KDC TCP framing, and GPO apply state
 */

#ifndef _NETLOGON_AD_JOIN_H_
#define _NETLOGON_AD_JOIN_H_

#include <stdint.h>
#include <stddef.h>

#define AD_NETLOGON_SAM_LOGON_RESPONSE_EX 23U
#define AD_CLDAP_PORT                     389U
#define AD_KERBEROS_PORT                  88U

typedef enum _AD_JOIN_STAGE
{
    AD_JOIN_IDLE = 0,
    AD_JOIN_DC_DISCOVERED,
    AD_JOIN_CLDAP_VERIFIED,
    AD_JOIN_KRB5_AUTHENTICATED,
    AD_JOIN_GPO_APPLIED
} AD_JOIN_STAGE;

typedef struct _AD_JOIN_SESSION
{
    AD_JOIN_STAGE Stage;
    char Realm[128];
    char DcHost[128];
    char MachineAccount[64];
    uint32_t NtVersion;
    uint32_t GpoEntriesApplied;
} AD_JOIN_SESSION;

void AdJoinSessionInit(AD_JOIN_SESSION *Session, const char *Realm, const char *MachineName);
size_t AdBuildCldapNetlogonPing(const char *DnsDomain, uint32_t NtVersion, uint8_t *OutBuf, size_t OutCap);
int AdParseCldapSamLogonEx(const uint8_t *Resp, size_t RespLen, uint32_t *OpcodeOut, uint32_t *FlagsOut);
size_t AdFrameKrb5TcpRecord(const uint8_t *DerMsg, size_t DerLen, uint8_t *OutBuf, size_t OutCap);
int AdRecordAppliedGpoEntry(AD_JOIN_SESSION *Session, const char *KeyPath, const char *ValueName);

#endif /* _NETLOGON_AD_JOIN_H_ */
