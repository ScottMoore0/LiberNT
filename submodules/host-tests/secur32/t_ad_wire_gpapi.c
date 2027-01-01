/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     netlogon AD UDP/TCP wire transport + gpapi live Registry.pol applier tests
 */

#include <hostcheck.h>
#include <string.h>
#include "ad_join.c"
#include "ad_wire.c"
#include "polparse.c"
#include "gpapi_apply.c"

static int MockUdpCldap(const char *Host, uint16_t Port, const uint8_t *Tx, size_t TxLen,
                        uint8_t *Rx, size_t RxCap, size_t *RxLenOut, void *Ctx)
{
    const uint8_t SamEx[8] = { 23, 0, 0, 0, 0xFD, 0x03, 0x00, 0x00 };
    (void)Ctx;
    if (strcmp(Host, "dc01.corp.example.org") != 0 || Port != 389U || TxLen == 0U || RxCap < 8U)
        return 0;
    memcpy(Rx, SamEx, 8U);
    *RxLenOut = 8U;
    return 1;
}

static int MockTcpKdc(const char *Host, uint16_t Port, const uint8_t *Tx, size_t TxLen,
                      uint8_t *Rx, size_t RxCap, size_t *RxLenOut, void *Ctx)
{
    const uint8_t MockAsRep[6] = { 0x6B, 0x04, 0x30, 0x02, 0x05, 0x00 };
    (void)Ctx;
    if (strcmp(Host, "dc01.corp.example.org") != 0 || Port != 88U || TxLen < 5U || RxCap < 10U)
        return 0;
    Rx[0] = 0; Rx[1] = 0; Rx[2] = 0; Rx[3] = 6;
    memcpy(Rx + 4, MockAsRep, 6U);
    *RxLenOut = 10U;
    return 1;
}

static size_t AppendU16Str(uint8_t *Buf, size_t Pos, const char *Ascii)
{
    size_t i = 0;
    for (; Ascii[i]; ++i)
    {
        Buf[Pos++] = (uint8_t)Ascii[i];
        Buf[Pos++] = 0;
    }
    Buf[Pos++] = 0;
    Buf[Pos++] = 0;
    return Pos;
}

static size_t AppendU16Char(uint8_t *Buf, size_t Pos, char C)
{
    Buf[Pos++] = (uint8_t)C;
    Buf[Pos++] = 0;
    return Pos;
}

static size_t AppendU32(uint8_t *Buf, size_t Pos, uint32_t V)
{
    Buf[Pos++] = (uint8_t)(V & 0xFFU);
    Buf[Pos++] = (uint8_t)((V >> 8) & 0xFFU);
    Buf[Pos++] = (uint8_t)((V >> 16) & 0xFFU);
    Buf[Pos++] = (uint8_t)((V >> 24) & 0xFFU);
    return Pos;
}

typedef struct _MOCK_REG
{
    uint32_t LastDword;
    uint32_t BinLen;
    uint32_t StrBytes;
} MOCK_REG;

static int MockSetValue(void *Ctx, const uint16_t *Key, size_t KeyChars,
                        const uint16_t *Val, size_t ValChars,
                        uint32_t RegType, const uint8_t *Data, uint32_t DataSize)
{
    MOCK_REG *R = (MOCK_REG *)Ctx;
    (void)Key; (void)KeyChars; (void)Val; (void)ValChars;
    if (RegType == GP_REG_DWORD && DataSize == 4U)
        R->LastDword = (uint32_t)Data[0] | ((uint32_t)Data[1] << 8) | ((uint32_t)Data[2] << 16) | ((uint32_t)Data[3] << 24);
    else if (RegType == GP_REG_SZ)
        R->StrBytes = DataSize;
    else if (RegType == GP_REG_BINARY)
        R->BinLen = DataSize;
    return 1;
}

static int MockDeleteValue(void *Ctx, const uint16_t *Key, size_t KeyChars, const uint16_t *Val, size_t ValChars)
{
    (void)Ctx; (void)Key; (void)KeyChars; (void)Val; (void)ValChars;
    return 1;
}

int main(void)
{
    AD_JOIN_SESSION Sess;
    AD_WIRE_TRANSPORT Tx = { MockUdpCldap, MockTcpKdc, NULL };
    uint32_t Flags = 0;
    const uint8_t FakeAsReq[4] = { 0x6A, 0x02, 0x05, 0x00 };
    uint8_t Reply[32];
    size_t ReplyLen = 0;

    uint8_t Pol[512];
    size_t P = 0;
    MOCK_REG Reg = { 0, 0, 0 };
    GP_REG_APPLY_OPS Ops = { MockSetValue, MockDeleteValue, NULL, NULL };
    GP_APPLY_STATS Stats;

    AdJoinSessionInit(&Sess, "CORP.EXAMPLE.ORG", "WS01$");
    HOST_CHECK(AdWireExchangeCldapPing(&Sess, &Tx, "dc01.corp.example.org", &Flags) == 1);
    HOST_CHECK(Sess.Stage == AD_JOIN_CLDAP_VERIFIED && Flags == 0x03FDU);

    HOST_CHECK(AdWireExchangeKdcTcp(&Sess, &Tx, "dc01.corp.example.org",
                                    FakeAsReq, sizeof(FakeAsReq),
                                    Reply, sizeof(Reply), &ReplyLen) == 1);
    HOST_CHECK(Sess.Stage == AD_JOIN_KRB5_AUTHENTICATED && ReplyLen == 6U && Reply[0] == 0x6BU);

    /* Build a valid Registry.pol with REG_DWORD, REG_SZ, REG_BINARY, plus an invalid REG_DWORD */
    P = AppendU32(Pol, P, GP_PREG_SIGNATURE);
    P = AppendU32(Pol, P, GP_PREG_VERSION);

    /* Entry 1: REG_DWORD = 1 */
    P = AppendU16Char(Pol, P, '[');
    P = AppendU16Str(Pol, P, "Software\\Policies\\LiberNT");
    P = AppendU16Char(Pol, P, ';');
    P = AppendU16Str(Pol, P, "EnforceTls");
    P = AppendU16Char(Pol, P, ';');
    P = AppendU32(Pol, P, GP_REG_DWORD);
    P = AppendU16Char(Pol, P, ';');
    P = AppendU32(Pol, P, 4U);
    P = AppendU16Char(Pol, P, ';');
    P = AppendU32(Pol, P, 1U);
    P = AppendU16Char(Pol, P, ']');

    /* Entry 2: REG_SZ = "corp" */
    P = AppendU16Char(Pol, P, '[');
    P = AppendU16Str(Pol, P, "Software\\Policies\\LiberNT");
    P = AppendU16Char(Pol, P, ';');
    P = AppendU16Str(Pol, P, "Domain");
    P = AppendU16Char(Pol, P, ';');
    P = AppendU32(Pol, P, GP_REG_SZ);
    P = AppendU16Char(Pol, P, ';');
    P = AppendU32(Pol, P, 10U);
    P = AppendU16Char(Pol, P, ';');
    P = AppendU16Str(Pol, P, "corp");
    P = AppendU16Char(Pol, P, ']');

    /* Entry 3: REG_BINARY = { 0xDE, 0xAD, 0xBE, 0xEF } */
    P = AppendU16Char(Pol, P, '[');
    P = AppendU16Str(Pol, P, "Software\\Policies\\LiberNT");
    P = AppendU16Char(Pol, P, ';');
    P = AppendU16Str(Pol, P, "CertHash");
    P = AppendU16Char(Pol, P, ';');
    P = AppendU32(Pol, P, GP_REG_BINARY);
    P = AppendU16Char(Pol, P, ';');
    P = AppendU32(Pol, P, 4U);
    P = AppendU16Char(Pol, P, ';');
    Pol[P++] = 0xDE; Pol[P++] = 0xAD; Pol[P++] = 0xBE; Pol[P++] = 0xEF;
    P = AppendU16Char(Pol, P, ']');

    /* Entry 4: malformed REG_DWORD (size 2 instead of 4) -> rejected cleanly */
    P = AppendU16Char(Pol, P, '[');
    P = AppendU16Str(Pol, P, "Software\\Policies\\LiberNT");
    P = AppendU16Char(Pol, P, ';');
    P = AppendU16Str(Pol, P, "BadDword");
    P = AppendU16Char(Pol, P, ';');
    P = AppendU32(Pol, P, GP_REG_DWORD);
    P = AppendU16Char(Pol, P, ';');
    P = AppendU32(Pol, P, 2U);
    P = AppendU16Char(Pol, P, ';');
    Pol[P++] = 0x01; Pol[P++] = 0x00;
    P = AppendU16Char(Pol, P, ']');

    HOST_CHECK(GpApplyRegistryPolBuffer(Pol, P, &Ops, &Reg, &Stats) == 1);
    HOST_CHECK(Stats.SetCount == 3U && Stats.RejectedCount == 1U);
    HOST_CHECK(Reg.LastDword == 1U && Reg.StrBytes == 10U && Reg.BinLen == 4U);

    HOST_CHECK_DONE();
}
