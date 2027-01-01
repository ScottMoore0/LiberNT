/*
 * PROJECT:     LiberNT Netlogon Service (Open Enterprise Identity)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Live UDP CLDAP & TCP KDC wire transport helpers for Samba AD / FreeIPA
 */

#ifndef _NETLOGON_AD_WIRE_H_
#define _NETLOGON_AD_WIRE_H_

#include <stdint.h>
#include <stddef.h>
#include "ad_join.h"

typedef int (*AD_WIRE_SEND_RECV_FN)(const char *Host, uint16_t Port,
                                    const uint8_t *Tx, size_t TxLen,
                                    uint8_t *Rx, size_t RxCap, size_t *RxLenOut,
                                    void *Context);

typedef struct _AD_WIRE_TRANSPORT
{
    AD_WIRE_SEND_RECV_FN UdpExchange;
    AD_WIRE_SEND_RECV_FN TcpExchange;
    void *Context;
} AD_WIRE_TRANSPORT;

int AdWireParseKdcTcpResponse(const uint8_t *TcpBuf, size_t TcpLen,
                              const uint8_t **DerOut, size_t *DerLenOut);
int AdWireExchangeCldapPing(AD_JOIN_SESSION *Session, const AD_WIRE_TRANSPORT *Transport,
                            const char *DcHost, uint32_t *FlagsOut);
int AdWireExchangeKdcTcp(AD_JOIN_SESSION *Session, const AD_WIRE_TRANSPORT *Transport,
                         const char *KdcHost, const uint8_t *AsReqDer, size_t AsReqLen,
                         uint8_t *ReplyDerOut, size_t ReplyCap, size_t *ReplyLenOut);

#endif /* _NETLOGON_AD_WIRE_H_ */
