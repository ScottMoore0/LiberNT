/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     NetAdapterCx software RSC TCP/UDP coalescing and lossless uncoalescing tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/network/netadaptercx/inc/netcx_prelude.h"
#include "drivers/network/netadaptercx/lib/rsclib.cpp"
#include <hostrt.h>

struct TEST_PKT
{
    NET_BUFFER_LIST Nbl;
    NET_BUFFER Nb;
    MDL Mdl;
    UCHAR Data[128];
};

static VOID InitTcpV4Pkt(TEST_PKT *P, ULONG Seq, ULONG Ack, UCHAR Flags, const char *Payload)
{
    SIZE_T PayLen = strlen(Payload);
    ULONG Total = 14 + 20 + 20 + (ULONG)PayLen;
    RtlZeroMemory(P, sizeof(*P));
    /* Ethernet header */
    P->Data[12] = 0x08; P->Data[13] = 0x00;
    /* IPv4 header */
    UCHAR *Ip = P->Data + 14;
    Ip[0] = 0x45;
    RscWriteBe16(Ip + 2, (USHORT)(20 + 20 + PayLen));
    Ip[9] = RSCLIB_IPPROTO_TCP;
    Ip[12] = 10; Ip[13] = 0; Ip[14] = 0; Ip[15] = 1;
    Ip[16] = 10; Ip[17] = 0; Ip[18] = 0; Ip[19] = 2;
    /* TCP header */
    UCHAR *Tcp = Ip + 20;
    RscWriteBe16(Tcp + 0, 443);
    RscWriteBe16(Tcp + 2, 50000);
    Tcp[4] = (UCHAR)(Seq >> 24); Tcp[5] = (UCHAR)(Seq >> 16); Tcp[6] = (UCHAR)(Seq >> 8); Tcp[7] = (UCHAR)Seq;
    Tcp[8] = (UCHAR)(Ack >> 24); Tcp[9] = (UCHAR)(Ack >> 16); Tcp[10] = (UCHAR)(Ack >> 8); Tcp[11] = (UCHAR)Ack;
    Tcp[12] = 0x50;
    Tcp[13] = Flags;
    RtlCopyMemory(Tcp + 20, Payload, PayLen);

    P->Mdl.MappedSystemVa = P->Data;
    P->Mdl.MdlFlags = MDL_MAPPED_TO_SYSTEM_VA;
    P->Mdl.ByteCount = Total;
    P->Mdl.ByteOffset = 0;
    NET_BUFFER_CURRENT_MDL(&P->Nb) = &P->Mdl;
    NET_BUFFER_CURRENT_MDL_OFFSET(&P->Nb) = 0;
    NET_BUFFER_DATA_LENGTH(&P->Nb) = Total;
    NET_BUFFER_LIST_FIRST_NB(&P->Nbl) = &P->Nb;
}

static VOID InitUdpV4Pkt(TEST_PKT *P, const char *Payload)
{
    SIZE_T PayLen = strlen(Payload);
    ULONG Total = 14 + 20 + 8 + (ULONG)PayLen;
    RtlZeroMemory(P, sizeof(*P));
    P->Data[12] = 0x08; P->Data[13] = 0x00;
    UCHAR *Ip = P->Data + 14;
    Ip[0] = 0x45;
    RscWriteBe16(Ip + 2, (USHORT)(20 + 8 + PayLen));
    Ip[9] = RSCLIB_IPPROTO_UDP;
    Ip[12] = 10; Ip[13] = 0; Ip[14] = 0; Ip[15] = 3;
    Ip[16] = 10; Ip[17] = 0; Ip[18] = 0; Ip[19] = 4;
    UCHAR *Udp = Ip + 20;
    RscWriteBe16(Udp + 0, 5353);
    RscWriteBe16(Udp + 2, 5353);
    RscWriteBe16(Udp + 4, (USHORT)(8 + PayLen));
    RtlCopyMemory(Udp + 8, Payload, PayLen);

    P->Mdl.MappedSystemVa = P->Data;
    P->Mdl.MdlFlags = MDL_MAPPED_TO_SYSTEM_VA;
    P->Mdl.ByteCount = Total;
    P->Mdl.ByteOffset = 0;
    NET_BUFFER_CURRENT_MDL(&P->Nb) = &P->Mdl;
    NET_BUFFER_CURRENT_MDL_OFFSET(&P->Nb) = 0;
    NET_BUFFER_DATA_LENGTH(&P->Nb) = Total;
    NET_BUFFER_LIST_FIRST_NB(&P->Nbl) = &P->Nb;
}

int main()
{
    RSCLIB_SERIAL_COALESCING_CONTEXT Ctx;
    int CookieObj = 0x525343;
    RSCLIBInitializeContext(&CookieObj, &Ctx);

    /* 1. Coalesce 3 in-order TCP segments */
    TEST_PKT P1, P2, P3;
    InitTcpV4Pkt(&P1, 1000, 1, 0x10, "Hello");
    InitTcpV4Pkt(&P2, 1005, 1, 0x10, "World");
    InitTcpV4Pkt(&P3, 1010, 1, 0x18, "!");

    NET_BUFFER_LIST *Head = nullptr;
    NET_BUFFER_LIST **Tail = &Head;
    ULONG Count = 0;
    RSCLIBCoalesceNBL(&Ctx, 14, 0, 0, &P1.Nbl, &Tail, &Count);
    RSCLIBCoalesceNBL(&Ctx, 14, 0, 0, &P2.Nbl, &Tail, &Count);
    RSCLIBCoalesceNBL(&Ctx, 14, 0, 0, &P3.Nbl, &Tail, &Count);
    RSCLIBFlushContext(&Ctx, &Tail, &Count);

    HOST_CHECK(Count == 1 && Head == &P1.Nbl);
    HOST_CHECK(NET_BUFFER_LIST_COALESCED_SEG_COUNT(Head) == 3);
    HOST_CHECK(NET_BUFFER_DATA_LENGTH(&P1.Nb) == 14 + 20 + 20 + 11);
    HOST_CHECK(RscLibExUtilMatchCoalescedNBLCookie(Head, &CookieObj));
    HOST_CHECK(!RscLibExUtilMatchCoalescedNBLCookie(Head, nullptr));

    RSCLIB_STATS Stats;
    RSCLIBReadAndResetStats(&Ctx, &Stats);
    HOST_CHECK(Stats.CoalescedSegments == 3 && Stats.GeneratedSCUs == 1 && Stats.CoalescedTransportPayloadBytes == 11);

    /* 2. Lossless uncoalescing restores all 3 original NBLs and MDL byte counts */
    NET_BUFFER_LIST *Last = nullptr;
    ULONG UncCount = 0;
    RscLibExUncoalesceNBL(Head, &CookieObj, &Last, &UncCount);
    HOST_CHECK(UncCount == 3 && Last == &P3.Nbl && P1.Nbl.Next == &P2.Nbl && P2.Nbl.Next == &P3.Nbl && P3.Nbl.Next == nullptr);
    HOST_CHECK(NET_BUFFER_DATA_LENGTH(&P1.Nb) == 14 + 20 + 20 + 5);
    HOST_CHECK(P2.Mdl.ByteCount == 14 + 20 + 20 + 5 && P2.Mdl.ByteOffset == 0);
    HOST_CHECK(P3.Mdl.ByteCount == 14 + 20 + 20 + 1 && P3.Mdl.ByteOffset == 0);

    /* 3. UDP URO coalescing + uncoalescing */
    TEST_PKT U1, U2;
    InitUdpV4Pkt(&U1, "ABCD");
    InitUdpV4Pkt(&U2, "EF");
    Head = nullptr; Tail = &Head; Count = 0;
    RSCLIBCoalesceNBL(&Ctx, 14, 0, 0, &U1.Nbl, &Tail, &Count);
    RSCLIBCoalesceNBL(&Ctx, 14, 0, 0, &U2.Nbl, &Tail, &Count);
    RSCLIBFlushContext(&Ctx, &Tail, &Count);
    HOST_CHECK(Count == 1 && Head == &U1.Nbl);
    HOST_CHECK(NET_BUFFER_LIST_UDP_COALESCED_SEG_COUNT(Head) == 2);
    HOST_CHECK(NET_BUFFER_LIST_UDP_COALESCED_SEG_SIZE(Head) == 4);
    RscLibExUncoalesceNBL(Head, &CookieObj, &Last, &UncCount);
    HOST_CHECK(UncCount == 2 && Last == &U2.Nbl);

    return HOST_CHECK_DONE();
}
