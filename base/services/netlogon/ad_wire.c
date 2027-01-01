/*
 * PROJECT:     LiberNT Netlogon Service (Open Enterprise Identity)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Live UDP CLDAP & TCP KDC wire transport helpers for Samba AD / FreeIPA
 */

#include <string.h>
#include "ad_wire.h"

int AdWireParseKdcTcpResponse(const uint8_t *TcpBuf, size_t TcpLen,
                              const uint8_t **DerOut, size_t *DerLenOut)
{
    uint32_t FrameLen;
    if (!TcpBuf || !DerOut || !DerLenOut || TcpLen < 4U)
        return 0;

    FrameLen = ((uint32_t)TcpBuf[0] << 24) |
               ((uint32_t)TcpBuf[1] << 16) |
               ((uint32_t)TcpBuf[2] << 8) |
               (uint32_t)TcpBuf[3];
    if (FrameLen == 0U || (size_t)FrameLen > TcpLen - 4U)
        return 0;

    *DerOut = TcpBuf + 4U;
    *DerLenOut = (size_t)FrameLen;
    return 1;
}

int AdWireExchangeCldapPing(AD_JOIN_SESSION *Session, const AD_WIRE_TRANSPORT *Transport,
                            const char *DcHost, uint32_t *FlagsOut)
{
    uint8_t Req[256];
    uint8_t Resp[512];
    size_t ReqLen, RespLen = 0;
    uint32_t Opcode = 0, Flags = 0;
    size_t HostLen;

    if (!Session || !Transport || !Transport->UdpExchange || !DcHost || !DcHost[0])
        return 0;

    ReqLen = AdBuildCldapNetlogonPing(Session->Realm, Session->NtVersion, Req, sizeof(Req));
    if (ReqLen == 0U)
        return 0;

    if (!Transport->UdpExchange(DcHost, AD_CLDAP_PORT, Req, ReqLen,
                                Resp, sizeof(Resp), &RespLen, Transport->Context))
        return 0;

    if (!AdParseCldapSamLogonEx(Resp, RespLen, &Opcode, &Flags))
        return 0;
    if (Opcode != AD_NETLOGON_SAM_LOGON_RESPONSE_EX)
        return 0;

    HostLen = strlen(DcHost);
    if (HostLen >= sizeof(Session->DcHost))
        HostLen = sizeof(Session->DcHost) - 1U;
    memcpy(Session->DcHost, DcHost, HostLen);
    Session->DcHost[HostLen] = '\0';
    Session->Stage = AD_JOIN_CLDAP_VERIFIED;
    if (FlagsOut)
        *FlagsOut = Flags;
    return 1;
}

int AdWireExchangeKdcTcp(AD_JOIN_SESSION *Session, const AD_WIRE_TRANSPORT *Transport,
                         const char *KdcHost, const uint8_t *AsReqDer, size_t AsReqLen,
                         uint8_t *ReplyDerOut, size_t ReplyCap, size_t *ReplyLenOut)
{
    uint8_t TxBuf[1024];
    uint8_t RxBuf[1024];
    size_t TxLen, RxLen = 0, DerLen = 0;
    const uint8_t *DerPtr = NULL;

    if (!Session || !Transport || !Transport->TcpExchange || !KdcHost || !KdcHost[0] ||
        !AsReqDer || AsReqLen == 0U || !ReplyDerOut || !ReplyLenOut)
        return 0;

    TxLen = AdFrameKrb5TcpRecord(AsReqDer, AsReqLen, TxBuf, sizeof(TxBuf));
    if (TxLen == 0U)
        return 0;

    if (!Transport->TcpExchange(KdcHost, AD_KERBEROS_PORT, TxBuf, TxLen,
                                RxBuf, sizeof(RxBuf), &RxLen, Transport->Context))
        return 0;

    if (!AdWireParseKdcTcpResponse(RxBuf, RxLen, &DerPtr, &DerLen))
        return 0;
    if (DerLen > ReplyCap)
        return 0;

    memcpy(ReplyDerOut, DerPtr, DerLen);
    *ReplyLenOut = DerLen;
    Session->Stage = AD_JOIN_KRB5_AUTHENTICATED;
    return 1;
}
