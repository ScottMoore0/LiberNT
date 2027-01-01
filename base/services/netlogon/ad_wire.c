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

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include "krb5_codec.h"

static int AdWinsockUdpExchange(const char *Host, uint16_t Port,
                                const uint8_t *Tx, size_t TxLen,
                                uint8_t *Rx, size_t RxCap, size_t *RxLenOut,
                                void *Context)
{
    SOCKET s;
    struct sockaddr_in a;
    DWORD to = 4000;
    int n;

    (void)Context;
    s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET)
        return 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof(to));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&to, sizeof(to));
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(Port);
    a.sin_addr.s_addr = inet_addr(Host);
    if (sendto(s, (const char *)Tx, (int)TxLen, 0, (struct sockaddr *)&a, sizeof(a)) != (int)TxLen)
    {
        closesocket(s);
        return 0;
    }
    n = recvfrom(s, (char *)Rx, (int)RxCap, 0, NULL, NULL);
    closesocket(s);
    if (n <= 0)
        return 0;
    *RxLenOut = (size_t)n;
    return 1;
}

static int AdWinsockTcpExchange(const char *Host, uint16_t Port,
                                const uint8_t *Tx, size_t TxLen,
                                uint8_t *Rx, size_t RxCap, size_t *RxLenOut,
                                void *Context)
{
    SOCKET s;
    struct sockaddr_in a;
    DWORD to = 4000;
    size_t sent = 0, got = 0;

    (void)Context;
    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET)
        return 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof(to));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&to, sizeof(to));
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(Port);
    a.sin_addr.s_addr = inet_addr(Host);
    if (connect(s, (struct sockaddr *)&a, sizeof(a)) != 0)
    {
        closesocket(s);
        return 0;
    }
    while (sent < TxLen)
    {
        int n = send(s, (const char *)(Tx + sent), (int)(TxLen - sent), 0);
        if (n <= 0) { closesocket(s); return 0; }
        sent += (size_t)n;
    }
    while (got < RxCap)
    {
        int n = recv(s, (char *)(Rx + got), (int)(RxCap - got), 0);
        if (n <= 0) break;
        got += (size_t)n;
        if (got >= 4U)
        {
            size_t need = 4U + (((size_t)Rx[0] << 24) | ((size_t)Rx[1] << 16) |
                                ((size_t)Rx[2] << 8)  | (size_t)Rx[3]);
            if (got >= need) break;
        }
    }
    closesocket(s);
    if (got < 5U)
        return 0;
    *RxLenOut = got;
    return 1;
}

DWORD WINAPI NlLiveAdProbeA(const char *DcHost, const char *Domain, const char *Principal,
                            DWORD *CldapFlagsOut, DWORD *KdcReplyTagOut, DWORD *KdcErrorCodeOut)
{
    WSADATA wsa;
    AD_JOIN_SESSION Session;
    AD_WIRE_TRANSPORT Transport;
    uint32_t Flags = 0;
    uint8_t AsReq[512], KdcReply[1024];
    size_t AsReqLen, KdcReplyLen = 0;
    KRB5_ERROR_INFO ErrInfo;

    if (!DcHost || !Domain || !Principal)
        return ERROR_INVALID_PARAMETER;

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return ERROR_NETWORK_UNREACHABLE;

    AdJoinSessionInit(&Session, Domain, Principal);
    Transport.UdpExchange = AdWinsockUdpExchange;
    Transport.TcpExchange = AdWinsockTcpExchange;
    Transport.Context = NULL;

    if (!AdWireExchangeCldapPing(&Session, &Transport, DcHost, &Flags))
    {
        WSACleanup();
        return ERROR_NO_SUCH_DOMAIN;
    }
    if (CldapFlagsOut) *CldapFlagsOut = (DWORD)Flags;

    AsReqLen = Krb5EncodeAsReq(Domain, Principal, 0x12345678U, AsReq, sizeof(AsReq));
    if (AsReqLen == 0U ||
        !AdWireExchangeKdcTcp(&Session, &Transport, DcHost, AsReq, AsReqLen,
                              KdcReply, sizeof(KdcReply), &KdcReplyLen))
    {
        WSACleanup();
        return ERROR_LOGON_FAILURE;
    }

    if (KdcReplyTagOut) *KdcReplyTagOut = (KdcReplyLen > 0U) ? (DWORD)KdcReply[0] : 0U;
    if (KdcErrorCodeOut)
    {
        *KdcErrorCodeOut = 0;
        memset(&ErrInfo, 0, sizeof(ErrInfo));
        if (Krb5DecodeKrbError(KdcReply, KdcReplyLen, &ErrInfo))
            *KdcErrorCodeOut = (DWORD)ErrInfo.ErrorCode;
    }

    WSACleanup();
    return ERROR_SUCCESS;
}
#endif
