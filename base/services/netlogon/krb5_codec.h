/*
 * PROJECT:     LiberNT NetLogon / Enterprise Identity
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     RFC 4120 / RFC 3962 Kerberos 5 ASN.1 DER AS-REQ & KRB-ERROR codec for Samba AD / FreeIPA
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _NETLOGON_KRB5_CODEC_H_
#define _NETLOGON_KRB5_CODEC_H_

#include <stdint.h>
#include <stddef.h>

#define KRB5_PVNO                     5U
#define KRB5_MSG_AS_REQ               10U
#define KRB5_MSG_AS_REP               11U
#define KRB5_MSG_TGS_REQ              12U
#define KRB5_MSG_KRB_ERROR            30U

/* RFC 3962 modern AES encryption types (no DES/RC4 required) */
#define KRB5_ETYPE_AES128_CTS_HMAC_SHA1_96 17
#define KRB5_ETYPE_AES256_CTS_HMAC_SHA1_96 18

#define KRB5_ERR_PREAUTH_REQUIRED     25U
#define KRB5_ERR_SKEW                 37U

typedef struct _KRB5_ERROR_INFO
{
    uint32_t Pvno;
    uint32_t MsgType;
    uint32_t ErrorCode;
    char Realm[128];
} KRB5_ERROR_INFO;

size_t Krb5EncodeAsReq(const char *Realm, const char *Principal, uint32_t Nonce,
                       uint8_t *Out, size_t OutCap);
int Krb5DecodeKrbError(const uint8_t *Der, size_t DerSize, KRB5_ERROR_INFO *InfoOut);

#endif /* _NETLOGON_KRB5_CODEC_H_ */
