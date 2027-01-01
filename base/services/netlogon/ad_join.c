/*
 * PROJECT:     LiberNT Netlogon Service (Open Enterprise Identity)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Samba 4 AD / FreeIPA CLDAP Netlogon ping, KDC TCP framing, and GPO apply state
 */

#include <string.h>
#include "ad_join.h"

static void CopyStr(char *Dst, size_t Cap, const char *Src)
{
    size_t Len;
    if (!Dst || Cap == 0)
        return;
    if (!Src)
    {
        Dst[0] = '\0';
        return;
    }
    Len = strlen(Src);
    if (Len >= Cap)
        Len = Cap - 1U;
    memcpy(Dst, Src, Len);
    Dst[Len] = '\0';
}

void AdJoinSessionInit(AD_JOIN_SESSION *Session, const char *Realm, const char *MachineName)
{
    if (!Session)
        return;
    memset(Session, 0, sizeof(*Session));
    Session->Stage = AD_JOIN_IDLE;
    Session->NtVersion = 0x00000006U; /* NETLOGON_NT_VERSION_5EX | 5 */
    CopyStr(Session->Realm, sizeof(Session->Realm), Realm);
    CopyStr(Session->MachineAccount, sizeof(Session->MachineAccount), MachineName);
}

size_t AdBuildCldapNetlogonPing(const char *DnsDomain, uint32_t NtVersion, uint8_t *OutBuf, size_t OutCap)
{
    /* Minimal RFC 4511 LDAP SearchRequest (baseObject="", scope=baseObject, filter=(DnsDomain=...)) */
    size_t DomLen;
    size_t Pos = 0;

    if (!DnsDomain || !OutBuf)
        return 0;
    DomLen = strlen(DnsDomain);
    if (DomLen == 0 || DomLen > 96 || OutCap < DomLen + 48U)
        return 0;

    OutBuf[Pos++] = 0x30U; /* LDAPMessage SEQUENCE */
    OutBuf[Pos++] = (uint8_t)(DomLen + 38U);
    OutBuf[Pos++] = 0x02U; OutBuf[Pos++] = 0x01U; OutBuf[Pos++] = 0x01U; /* messageID = 1 */
    OutBuf[Pos++] = 0x63U; /* SearchRequest [APPLICATION 3] */
    OutBuf[Pos++] = (uint8_t)(DomLen + 33U);
    OutBuf[Pos++] = 0x04U; OutBuf[Pos++] = 0x00U; /* baseObject "" */
    OutBuf[Pos++] = 0x0AU; OutBuf[Pos++] = 0x01U; OutBuf[Pos++] = 0x00U; /* baseObject */
    OutBuf[Pos++] = 0x0AU; OutBuf[Pos++] = 0x01U; OutBuf[Pos++] = 0x00U; /* neverDerefAliases */
    OutBuf[Pos++] = 0x02U; OutBuf[Pos++] = 0x01U; OutBuf[Pos++] = 0x00U; /* sizeLimit 0 */
    OutBuf[Pos++] = 0x02U; OutBuf[Pos++] = 0x01U; OutBuf[Pos++] = 0x00U; /* timeLimit 0 */
    OutBuf[Pos++] = 0x01U; OutBuf[Pos++] = 0x01U; OutBuf[Pos++] = 0x00U; /* typesOnly FALSE */
    /* EqualityMatch DnsDomain */
    OutBuf[Pos++] = 0xA3U;
    OutBuf[Pos++] = (uint8_t)(DomLen + 13U);
    OutBuf[Pos++] = 0x04U; OutBuf[Pos++] = 0x09U;
    memcpy(OutBuf + Pos, "DnsDomain", 9); Pos += 9;
    OutBuf[Pos++] = 0x04U; OutBuf[Pos++] = (uint8_t)DomLen;
    memcpy(OutBuf + Pos, DnsDomain, DomLen); Pos += DomLen;
    /* NtVer tag trailer */
    OutBuf[Pos++] = (uint8_t)(NtVersion & 0xFFU);
    OutBuf[Pos++] = (uint8_t)((NtVersion >> 8) & 0xFFU);
    return Pos;
}

int AdParseCldapSamLogonEx(const uint8_t *Resp, size_t RespLen, uint32_t *OpcodeOut, uint32_t *FlagsOut)
{
    uint16_t Op;
    uint32_t Flags;

    /* MS-ADTS §6.3.1.8 NETLOGON_SAM_LOGON_RESPONSE_EX starts with 2-byte Opcode, 2-byte SbZ, 4-byte Flags */
    if (!Resp || RespLen < 8U)
        return 0;
    Op = (uint16_t)Resp[0] | ((uint16_t)Resp[1] << 8);
    Flags = (uint32_t)Resp[4] | ((uint32_t)Resp[5] << 8) | ((uint32_t)Resp[6] << 16) | ((uint32_t)Resp[7] << 24);
    if (Op != AD_NETLOGON_SAM_LOGON_RESPONSE_EX)
        return 0;
    if (OpcodeOut) *OpcodeOut = Op;
    if (FlagsOut)  *FlagsOut = Flags;
    return 1;
}

size_t AdFrameKrb5TcpRecord(const uint8_t *DerMsg, size_t DerLen, uint8_t *OutBuf, size_t OutCap)
{
    /* RFC 4120 §7.2.2: 4-byte big-endian length prefix */
    if (!DerMsg || !OutBuf || DerLen == 0U || DerLen > 0x00FFFFFFU || OutCap < DerLen + 4U)
        return 0;
    OutBuf[0] = (uint8_t)((DerLen >> 24) & 0xFFU);
    OutBuf[1] = (uint8_t)((DerLen >> 16) & 0xFFU);
    OutBuf[2] = (uint8_t)((DerLen >> 8) & 0xFFU);
    OutBuf[3] = (uint8_t)(DerLen & 0xFFU);
    memcpy(OutBuf + 4U, DerMsg, DerLen);
    return DerLen + 4U;
}

int AdRecordAppliedGpoEntry(AD_JOIN_SESSION *Session, const char *KeyPath, const char *ValueName)
{
    if (!Session || !KeyPath || !KeyPath[0] || !ValueName)
        return 0;
    Session->GpoEntriesApplied++;
    Session->Stage = AD_JOIN_GPO_APPLIED;
    return 1;
}
