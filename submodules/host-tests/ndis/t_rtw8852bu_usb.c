/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     RTL8852BU/8832BU USB vendor framing, pipe classification, TX/RX desc, and Wi-Fi 6 OID tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/network/dd/rtw8852bu/usb.c"
#include "drivers/network/dd/rtw8852bu/oid.c"
#include <hostrt.h>

int main(void)
{
    USHORT Val = 0, Idx = 0;
    UCHAR TxDesc[RTWU_TXD_BODY_LEN];
    UCHAR RxBuf[64];
    RTWU_RX_DESC_INFO RxInfo;
    RTWU_ADAPTER Adapter;
    NDIS_OID_REQUEST Req;
    DOT11_EXTSTA_CAPABILITY ExtSta;
    struct
    {
        ULONG uNumOfEntries;
        ULONG uTotalNumOfEntries;
        DOT11_PHY_TYPE dot11PHYType[5];
    } Phys;

    /* 1. USB vendor register address encoding */
    RtwuEncodeVendorRegAddress(0x00180610UL, &Val, &Idx);
    HOST_CHECK(Val == 0x0610 && Idx == 0x0018);

    /* 2. USB bulk endpoint classification */
    HOST_CHECK(RtwuClassifyEndpoint(0x84, USB_ENDPOINT_TYPE_BULK, 0) == RtwuPipeRxIn);
    HOST_CHECK(RtwuClassifyEndpoint(0x05, USB_ENDPOINT_TYPE_BULK, 0) == RtwuPipeTxBe);
    HOST_CHECK(RtwuClassifyEndpoint(0x06, USB_ENDPOINT_TYPE_BULK, 5) == RtwuPipeTxH2c);
    HOST_CHECK(RtwuClassifyEndpoint(0x81, USB_ENDPOINT_TYPE_INTERRUPT, 0) == RtwuPipeUnknown);

    /* 3. TX descriptor framing */
    RtwuBuildTxDesc(TxDesc, 1480, RTWU_DMA_CH12, TRUE);
    ULONG Dw0 = (ULONG)TxDesc[0] | ((ULONG)TxDesc[1] << 8) | ((ULONG)TxDesc[2] << 16) | ((ULONG)TxDesc[3] << 24);
    HOST_CHECK((Dw0 & RTWU_TXD_DW0_PKT_SIZE_MASK) == 1480);
    HOST_CHECK(((Dw0 & RTWU_TXD_DW0_CH_DMA_MASK) >> RTWU_TXD_DW0_CH_DMA_SHIFT) == RTWU_DMA_CH12);
    HOST_CHECK((Dw0 & RTWU_TXD_DW0_WDINFO_EN) != 0);
    HOST_CHECK((Dw0 & RTWU_TXD_DW0_WD_PAGE) != 0);

    /* 4. RX descriptor parsing & bounds checking */
    RtlZeroMemory(RxBuf, sizeof(RxBuf));
    ULONG RxDw0 = 20 | (2UL << RTWU_RXD_DW0_SHIFT_SHIFT) | (1UL << RTWU_RXD_DW0_DRV_INFO_SHIFT) |
                  ((ULONG)RTWU_RX_PKT_TYPE_WIFI << RTWU_RXD_DW0_PKT_TYPE_SHIFT);
    RxBuf[0] = (UCHAR)(RxDw0 & 0xFF);
    RxBuf[1] = (UCHAR)((RxDw0 >> 8) & 0xFF);
    RxBuf[2] = (UCHAR)((RxDw0 >> 16) & 0xFF);
    RxBuf[3] = (UCHAR)((RxDw0 >> 24) & 0xFF);
    HOST_CHECK(RtwuParseRxDesc(RxBuf, sizeof(RxBuf), &RxInfo));
    HOST_CHECK(RxInfo.PacketLength == 20 && RxInfo.ShiftBytes == 2 && RxInfo.DrvInfoBytes == 8);
    HOST_CHECK(RxInfo.PayloadOffset == RTWU_RXD_BODY_LEN + 10 && RxInfo.PacketType == RTWU_RX_PKT_TYPE_WIFI);
    HOST_CHECK(!RtwuParseRxDesc(RxBuf, 16, &RxInfo));

    /* 5. Native 802.11 ExtSTA capability & Wi-Fi 6 PHY list OIDs */
    RtlZeroMemory(&Adapter, sizeof(Adapter));
    Adapter.HardwareReady = TRUE;
    Adapter.RadioOn = TRUE;
    Adapter.CurrentPhyType = dot11_phy_type_he;

    RtlZeroMemory(&Req, sizeof(Req));
    Req.RequestType = NdisRequestQueryInformation;
    Req.DATA.QUERY_INFORMATION.Oid = OID_DOT11_EXTSTA_CAPABILITY;
    Req.DATA.QUERY_INFORMATION.InformationBuffer = &ExtSta;
    Req.DATA.QUERY_INFORMATION.InformationBufferLength = sizeof(ExtSta);
    HOST_CHECK(RtwuOidRequest(&Adapter, &Req) == NDIS_STATUS_SUCCESS);
    HOST_CHECK(ExtSta.Header.Revision == DOT11_EXTSTA_CAPABILITY_REVISION_1 && ExtSta.uKeyMappingTableSize == 4);

    RtlZeroMemory(&Req, sizeof(Req));
    Req.RequestType = NdisRequestQueryInformation;
    Req.DATA.QUERY_INFORMATION.Oid = OID_DOT11_SUPPORTED_PHY_TYPES;
    Req.DATA.QUERY_INFORMATION.InformationBuffer = &Phys;
    Req.DATA.QUERY_INFORMATION.InformationBufferLength = sizeof(Phys);
    HOST_CHECK(RtwuOidRequest(&Adapter, &Req) == NDIS_STATUS_SUCCESS);
    HOST_CHECK(Phys.uNumOfEntries == 5 && Phys.dot11PHYType[4] == dot11_phy_type_he);

    return HOST_CHECK_DONE();
}
