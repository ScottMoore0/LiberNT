/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify RFC 4120 Kerberos 5 AS-REQ encoding and KRB-ERROR decoding
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "base/services/netlogon/krb5_codec.c"
#include <hostcheck.h>

int main(void)
{
    uint8_t Buf[512];
    size_t Len;

    /* 1. Encode RFC 4120 AS-REQ with AES-256/AES-128 etypes */
    Len = Krb5EncodeAsReq("CORP.EXAMPLE", "host/workstation", 0x12345678U, Buf, sizeof(Buf));
    HOST_CHECK(Len > 40 && Buf[0] == 0x6A); /* APPLICATION 10 */
    HOST_CHECK(Krb5EncodeAsReq("", "u", 1, Buf, sizeof(Buf)) == 0);

    /* 2. Decode RFC 4120 KRB-ERROR (PREAUTH_REQUIRED = 25) */
    {
        uint8_t Seq[128], ErrDer[160], Tmp[64];
        size_t sp = 0, l;
        KRB5_ERROR_INFO Info;

        l = DerUInt(5, Tmp, sizeof(Tmp)); sp += DerWrap(0xA0, Tmp, l, Seq + sp, sizeof(Seq) - sp);
        l = DerUInt(30, Tmp, sizeof(Tmp)); sp += DerWrap(0xA1, Tmp, l, Seq + sp, sizeof(Seq) - sp);
        l = DerUInt(KRB5_ERR_PREAUTH_REQUIRED, Tmp, sizeof(Tmp)); sp += DerWrap(0xA6, Tmp, l, Seq + sp, sizeof(Seq) - sp);
        l = DerGenStr("CORP.EXAMPLE", Tmp, sizeof(Tmp)); sp += DerWrap(0xA9, Tmp, l, Seq + sp, sizeof(Seq) - sp);
        l = DerWrap(0x30, Seq, sp, Seq, sizeof(Seq));
        l = DerWrap(0x7E, Seq, l, ErrDer, sizeof(ErrDer));

        HOST_CHECK(Krb5DecodeKrbError(ErrDer, l, &Info) == 1);
        HOST_CHECK(Info.Pvno == 5 && Info.MsgType == 30 && Info.ErrorCode == KRB5_ERR_PREAUTH_REQUIRED);
        HOST_CHECK(strcmp(Info.Realm, "CORP.EXAMPLE") == 0);
        /* Truncated DER rejected */
        HOST_CHECK(Krb5DecodeKrbError(ErrDer, l - 4, &Info) == 0);
    }

    return HOST_CHECK_DONE();
}
