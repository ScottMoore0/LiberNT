/*
 * PROJECT:     LiberNT NetLogon / Enterprise Identity
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     RFC 4120 / RFC 3962 Kerberos 5 ASN.1 DER AS-REQ & KRB-ERROR codec
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "krb5_codec.h"

static size_t DerTagLen(uint8_t Tag, size_t Len, uint8_t *Out, size_t Cap)
{
    size_t Hdr = (Len < 128) ? 2 : (Len < 256 ? 3 : 4);
    if (Cap < Hdr) return 0;
    Out[0] = Tag;
    if (Len < 128) { Out[1] = (uint8_t)Len; }
    else if (Len < 256) { Out[1] = 0x81; Out[2] = (uint8_t)Len; }
    else { Out[1] = 0x82; Out[2] = (uint8_t)(Len >> 8); Out[3] = (uint8_t)Len; }
    return Hdr;
}

static size_t DerWrap(uint8_t Tag, const uint8_t *Body, size_t BodyLen, uint8_t *Out, size_t Cap)
{
    size_t Hdr = (BodyLen < 128) ? 2 : (BodyLen < 256 ? 3 : 4);
    if (Hdr + BodyLen > Cap) return 0;
    if (BodyLen) memmove(Out + Hdr, Body, BodyLen);
    DerTagLen(Tag, BodyLen, Out, Hdr);
    return Hdr + BodyLen;
}

static size_t DerUInt(uint32_t Val, uint8_t *Out, size_t Cap)
{
    uint8_t Tmp[5];
    size_t n = 0;
    if (Val == 0) { Tmp[n++] = 0; }
    else
    {
        uint8_t Rev[4];
        size_t r = 0;
        while (Val) { Rev[r++] = (uint8_t)(Val & 0xFF); Val >>= 8; }
        if (Rev[r - 1] & 0x80) Tmp[n++] = 0;
        while (r) Tmp[n++] = Rev[--r];
    }
    return DerWrap(0x02, Tmp, n, Out, Cap);
}

static size_t DerGenStr(const char *Str, uint8_t *Out, size_t Cap)
{
    return DerWrap(0x1B, (const uint8_t *)Str, strlen(Str), Out, Cap);
}

static size_t DerReadTlv(const uint8_t *Buf, size_t Size, size_t *Pos,
                         uint8_t *TagOut, const uint8_t **ValOut, size_t *LenOut)
{
    size_t p = *Pos, Len = 0;
    uint8_t b;
    if (p + 2 > Size) return 0;
    *TagOut = Buf[p++];
    b = Buf[p++];
    if ((b & 0x80) == 0) { Len = b; }
    else
    {
        size_t n = b & 0x7F;
        if (n == 0 || n > 2 || p + n > Size) return 0;
        while (n--) Len = (Len << 8) | Buf[p++];
    }
    if (Len > Size - p) return 0;
    *ValOut = Buf + p;
    *LenOut = Len;
    *Pos = p + Len;
    return 1;
}

static int DerReadUIntVal(const uint8_t *Val, size_t Len, uint32_t *Out)
{
    uint32_t v = 0;
    size_t i;
    if (Len == 0 || Len > 5) return 0;
    for (i = 0; i < Len; ++i) v = (v << 8) | Val[i];
    *Out = v;
    return 1;
}

size_t Krb5EncodeAsReq(const char *Realm, const char *Principal, uint32_t Nonce,
                       uint8_t *Out, size_t OutCap)
{
    uint8_t Body[512], Seq[600], Tmp[128], Tmp2[160], Et[32];
    size_t bp = 0, sp = 0, l, l2, el = 0;

    if (!Realm || !Realm[0] || !Principal || !Principal[0] || !Out)
        return 0;

    /* [0] kdc-options (BIT STRING 32 bits = forwardable|renewable) */
    {
        const uint8_t Opts[5] = { 0x00, 0x40, 0x80, 0x00, 0x10 };
        l = DerWrap(0x03, Opts, sizeof(Opts), Tmp, sizeof(Tmp));
        l = DerWrap(0xA0, Tmp, l, Body + bp, sizeof(Body) - bp);
        if (!l) return 0; bp += l;
    }
    /* [1] cname (PrincipalName: name-type=1, name-string=[Principal]) */
    {
        size_t cp = 0;
        l = DerUInt(1, Tmp, sizeof(Tmp));
        l = DerWrap(0xA0, Tmp, l, Tmp2 + cp, sizeof(Tmp2) - cp); if (!l) return 0; cp += l;
        l = DerGenStr(Principal, Tmp, sizeof(Tmp));
        l = DerWrap(0x30, Tmp, l, Tmp, sizeof(Tmp));
        l = DerWrap(0xA1, Tmp, l, Tmp2 + cp, sizeof(Tmp2) - cp); if (!l) return 0; cp += l;
        l = DerWrap(0x30, Tmp2, cp, Tmp2, sizeof(Tmp2));
        l = DerWrap(0xA1, Tmp2, l, Body + bp, sizeof(Body) - bp); if (!l) return 0; bp += l;
    }
    /* [2] realm (GeneralString) */
    l = DerGenStr(Realm, Tmp, sizeof(Tmp));
    l = DerWrap(0xA2, Tmp, l, Body + bp, sizeof(Body) - bp); if (!l) return 0; bp += l;
    /* [7] nonce */
    l = DerUInt(Nonce, Tmp, sizeof(Tmp));
    l = DerWrap(0xA7, Tmp, l, Body + bp, sizeof(Body) - bp); if (!l) return 0; bp += l;
    /* [8] etype = [AES256-CTS-HMAC-SHA1-96 (18), AES128-CTS-HMAC-SHA1-96 (17)] */
    l = DerUInt(KRB5_ETYPE_AES256_CTS_HMAC_SHA1_96, Et + el, sizeof(Et) - el); if (!l) return 0; el += l;
    l = DerUInt(KRB5_ETYPE_AES128_CTS_HMAC_SHA1_96, Et + el, sizeof(Et) - el); if (!l) return 0; el += l;
    l = DerWrap(0x30, Et, el, Tmp, sizeof(Tmp));
    l = DerWrap(0xA8, Tmp, l, Body + bp, sizeof(Body) - bp); if (!l) return 0; bp += l;

    /* KDC-REQ SEQUENCE: [1] pvno=5, [2] msg-type=10, [4] req-body */
    l = DerUInt(KRB5_PVNO, Tmp, sizeof(Tmp));
    l = DerWrap(0xA1, Tmp, l, Seq + sp, sizeof(Seq) - sp); if (!l) return 0; sp += l;
    l = DerUInt(KRB5_MSG_AS_REQ, Tmp, sizeof(Tmp));
    l = DerWrap(0xA2, Tmp, l, Seq + sp, sizeof(Seq) - sp); if (!l) return 0; sp += l;
    l2 = DerWrap(0x30, Body, bp, Body, sizeof(Body));
    l = DerWrap(0xA4, Body, l2, Seq + sp, sizeof(Seq) - sp); if (!l) return 0; sp += l;

    l = DerWrap(0x30, Seq, sp, Seq, sizeof(Seq));
    /* APPLICATION 10 (0x6A) = AS-REQ */
    return DerWrap(0x6A, Seq, l, Out, OutCap);
}

int Krb5DecodeKrbError(const uint8_t *Der, size_t DerSize, KRB5_ERROR_INFO *InfoOut)
{
    size_t Pos = 0, SeqPos = 0, InnerPos = 0;
    uint8_t Tag = 0;
    const uint8_t *AppVal = NULL, *SeqVal = NULL;
    size_t AppLen = 0, SeqLen = 0;

    if (!Der || !InfoOut || DerSize < 6) return 0;
    memset(InfoOut, 0, sizeof(*InfoOut));

    /* APPLICATION 30 (0x7E) -> SEQUENCE (0x30) */
    if (!DerReadTlv(Der, DerSize, &Pos, &Tag, &AppVal, &AppLen) || Tag != 0x7E)
        return 0;
    if (!DerReadTlv(AppVal, AppLen, &SeqPos, &Tag, &SeqVal, &SeqLen) || Tag != 0x30)
        return 0;

    while (InnerPos < SeqLen)
    {
        const uint8_t *CtxVal = NULL, *PrimVal = NULL;
        size_t CtxLen = 0, PrimLen = 0, SubPos = 0;
        uint8_t CtxTag = 0, PrimTag = 0;

        if (!DerReadTlv(SeqVal, SeqLen, &InnerPos, &CtxTag, &CtxVal, &CtxLen))
            return 0;
        if (!DerReadTlv(CtxVal, CtxLen, &SubPos, &PrimTag, &PrimVal, &PrimLen))
            return 0;

        if (CtxTag == 0xA0 && PrimTag == 0x02)
            DerReadUIntVal(PrimVal, PrimLen, &InfoOut->Pvno);
        else if (CtxTag == 0xA1 && PrimTag == 0x02)
            DerReadUIntVal(PrimVal, PrimLen, &InfoOut->MsgType);
        else if (CtxTag == 0xA6 && PrimTag == 0x02)
            DerReadUIntVal(PrimVal, PrimLen, &InfoOut->ErrorCode);
        else if (CtxTag == 0xA9 && PrimTag == 0x1B)
        {
            size_t Copy = (PrimLen < sizeof(InfoOut->Realm) - 1) ? PrimLen : (sizeof(InfoOut->Realm) - 1);
            memcpy(InfoOut->Realm, PrimVal, Copy);
            InfoOut->Realm[Copy] = '\0';
        }
    }
    return (InfoOut->Pvno == KRB5_PVNO && InfoOut->MsgType == KRB5_MSG_KRB_ERROR);
}
