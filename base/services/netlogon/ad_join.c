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

static size_t DerPutLen(uint8_t *Out, size_t Len)
{
    if (Len < 128U)
    {
        Out[0] = (uint8_t)Len;
        return 1U;
    }
    Out[0] = 0x81U;
    Out[1] = (uint8_t)Len;
    return 2U;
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
    /* RFC 4511 / MS-ADTS 6.3.3 LDAP SearchRequest:
     * baseObject="", scope=baseObject, filter=(&(DnsDomain=<DnsDomain>)(NtVer=<4-byte LE>)),
     * attributes=["Netlogon"]
     */
    uint8_t Filter[160];
    uint8_t Body[220];
    size_t DomLen, FPos = 0, BPos = 0, Pos = 0;

    if (!DnsDomain || !OutBuf)
        return 0;
    DomLen = strlen(DnsDomain);
    if (DomLen == 0 || DomLen > 96 || OutCap < DomLen + 80U)
        return 0;

    /* EqualityMatch (DnsDomain=<DnsDomain>) */
    Filter[FPos++] = 0xA3U;
    Filter[FPos++] = (uint8_t)(2U + 9U + 2U + DomLen);
    Filter[FPos++] = 0x04U; Filter[FPos++] = 9U;
    memcpy(Filter + FPos, "DnsDomain", 9); FPos += 9U;
    Filter[FPos++] = 0x04U; Filter[FPos++] = (uint8_t)DomLen;
    memcpy(Filter + FPos, DnsDomain, DomLen); FPos += DomLen;

    /* EqualityMatch (NtVer=<4-byte LE>) */
    Filter[FPos++] = 0xA3U;
    Filter[FPos++] = (uint8_t)(2U + 5U + 2U + 4U);
    Filter[FPos++] = 0x04U; Filter[FPos++] = 5U;
    memcpy(Filter + FPos, "NtVer", 5); FPos += 5U;
    Filter[FPos++] = 0x04U; Filter[FPos++] = 4U;
    Filter[FPos++] = (uint8_t)(NtVersion & 0xFFU);
    Filter[FPos++] = (uint8_t)((NtVersion >> 8) & 0xFFU);
    Filter[FPos++] = (uint8_t)((NtVersion >> 16) & 0xFFU);
    Filter[FPos++] = (uint8_t)((NtVersion >> 24) & 0xFFU);

    /* SearchRequest body */
    Body[BPos++] = 0x04U; Body[BPos++] = 0x00U; /* baseObject "" */
    Body[BPos++] = 0x0AU; Body[BPos++] = 0x01U; Body[BPos++] = 0x00U; /* scope = baseObject */
    Body[BPos++] = 0x0AU; Body[BPos++] = 0x01U; Body[BPos++] = 0x00U; /* derefAliases = never */
    Body[BPos++] = 0x02U; Body[BPos++] = 0x01U; Body[BPos++] = 0x00U; /* sizeLimit = 0 */
    Body[BPos++] = 0x02U; Body[BPos++] = 0x01U; Body[BPos++] = 0x00U; /* timeLimit = 0 */
    Body[BPos++] = 0x01U; Body[BPos++] = 0x01U; Body[BPos++] = 0x00U; /* typesOnly = FALSE */
    /* AND filter [0] */
    Body[BPos++] = 0xA0U;
    BPos += DerPutLen(Body + BPos, FPos);
    memcpy(Body + BPos, Filter, FPos); BPos += FPos;
    /* AttributeDescriptionList SEQUENCE { "Netlogon" } */
    Body[BPos++] = 0x30U; Body[BPos++] = 10U;
    Body[BPos++] = 0x04U; Body[BPos++] = 8U;
    memcpy(Body + BPos, "Netlogon", 8); BPos += 8U;

    /* LDAPMessage SEQUENCE { messageID=1, SearchRequest [APPLICATION 3] } */
    {
        uint8_t SrHdr[4];
        size_t SrHdrLen = 1U;
        size_t MsgContentLen;

        SrHdr[0] = 0x63U;
        SrHdrLen += DerPutLen(SrHdr + 1U, BPos);
        MsgContentLen = 3U + SrHdrLen + BPos;
        if (1U + 2U + MsgContentLen > OutCap)
            return 0;

        OutBuf[Pos++] = 0x30U;
        Pos += DerPutLen(OutBuf + Pos, MsgContentLen);
        OutBuf[Pos++] = 0x02U; OutBuf[Pos++] = 0x01U; OutBuf[Pos++] = 0x01U;
        memcpy(OutBuf + Pos, SrHdr, SrHdrLen); Pos += SrHdrLen;
        memcpy(OutBuf + Pos, Body, BPos); Pos += BPos;
    }
    return Pos;
}

static int FindNetlogonOctetValue(const uint8_t *Buf, size_t Len, const uint8_t **ValOut, size_t *ValLenOut)
{
    size_t i;
    /* Locate PartialAttribute "Netlogon" (case-insensitive) followed by SET (0x31) -> OCTET STRING (0x04) */
    for (i = 0; i + 14U < Len; ++i)
    {
        if (Buf[i] == 0x04U && Buf[i + 1U] == 8U &&
            (Buf[i + 2U] == 'N' || Buf[i + 2U] == 'n') &&
            (Buf[i + 3U] == 'e' || Buf[i + 3U] == 'E') &&
            (Buf[i + 4U] == 't' || Buf[i + 4U] == 'T') &&
            (Buf[i + 5U] == 'l' || Buf[i + 5U] == 'L') &&
            (Buf[i + 6U] == 'o' || Buf[i + 6U] == 'O') &&
            (Buf[i + 7U] == 'g' || Buf[i + 7U] == 'G') &&
            (Buf[i + 8U] == 'o' || Buf[i + 8U] == 'O') &&
            (Buf[i + 9U] == 'n' || Buf[i + 9U] == 'N'))
        {
            size_t p = i + 10U;
            size_t vlen = 0;
            if (p >= Len || Buf[p] != 0x31U)
                continue;
            p++;
            if (p >= Len) continue;
            if (Buf[p] & 0x80U)
                p += 1U + (size_t)(Buf[p] & 0x7FU);
            else
                p++;
            if (p >= Len || Buf[p] != 0x04U)
                continue;
            p++;
            if (p >= Len) continue;
            if ((Buf[p] & 0x80U) == 0U)
            {
                vlen = Buf[p++];
            }
            else
            {
                size_t nb = (size_t)(Buf[p++] & 0x7FU);
                size_t k;
                if (nb == 0U || nb > 2U || p + nb > Len)
                    continue;
                for (k = 0; k < nb; ++k)
                    vlen = (vlen << 8) | Buf[p++];
            }
            if (p + vlen <= Len && vlen >= 8U)
            {
                *ValOut = Buf + p;
                *ValLenOut = vlen;
                return 1;
            }
        }
    }
    return 0;
}

int AdParseCldapSamLogonEx(const uint8_t *Resp, size_t RespLen, uint32_t *OpcodeOut, uint32_t *FlagsOut)
{
    const uint8_t *Payload = Resp;
    size_t PayloadLen = RespLen;
    uint16_t Op;
    uint32_t Flags;

    if (!Resp || RespLen < 8U)
        return 0;

    /* Unwrap RFC 4511 SearchResultEntry if response is an LDAPMessage SEQUENCE */
    if (Resp[0] == 0x30U)
    {
        if (!FindNetlogonOctetValue(Resp, RespLen, &Payload, &PayloadLen))
            return 0;
    }

    /* MS-ADTS 6.3.1.8 NETLOGON_SAM_LOGON_RESPONSE_EX: 2-byte Opcode, 2-byte SbZ, 4-byte Flags */
    Op = (uint16_t)Payload[0] | ((uint16_t)Payload[1] << 8);
    Flags = (uint32_t)Payload[4] | ((uint32_t)Payload[5] << 8) |
            ((uint32_t)Payload[6] << 16) | ((uint32_t)Payload[7] << 24);
    if (Op != AD_NETLOGON_SAM_LOGON_RESPONSE_EX)
        return 0;
    if (OpcodeOut) *OpcodeOut = Op;
    if (FlagsOut)  *FlagsOut = Flags;
    return 1;
}

size_t AdFrameKrb5TcpRecord(const uint8_t *DerMsg, size_t DerLen, uint8_t *OutBuf, size_t OutCap)
{
    /* RFC 4120 7.2.2: 4-byte big-endian length prefix */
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
