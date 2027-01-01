/*
 * PROJECT:     LiberNT NetAdapterCx
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Software receive segment coalescing
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif193.001@gmail.com>
 */

#include <ntosp.h>
#include <ndis.h>
#include <rsclib.h>

#define RSCLIB_IPPROTO_TCP 6
#define RSCLIB_IPPROTO_UDP 17
#define RSCLIB_MAX_IP_LEN  65535U

struct RSCLIB_FLOW_KEY
{
    UCHAR SrcAddr[16];
    UCHAR DstAddr[16];
    USHORT SrcPort;
    USHORT DstPort;
    UCHAR IpVersion;
    UCHAR Protocol;
    UCHAR IpHeaderOffset;
    UCHAR IpHeaderLength;
    UCHAR TcpHeaderLength;
    UCHAR Reserved[3];
};

struct RSCLIB_ACTIVE_SCU
{
    NET_BUFFER_LIST * HeadNbl;
    NET_BUFFER_LIST * LastCoalescedNbl;
    MDL * LastPayloadMdl;
    RSCLIB_FLOW_KEY Flow;
    ULONG NextTcpSeq;
    ULONG TcpAck;
    ULONG TotalPayloadBytes;
    USHORT SegmentCount;
    USHORT UdpSegmentSize;
    USHORT OriginalHeadDataLength;
    USHORT OriginalHeadIpLength;
    USHORT OriginalHeadUdpLength;
    UCHAR OriginalHeadTcpFlags;
    BOOLEAN Active;
};

struct RSCLIB_CONTEXT_INTERNAL
{
    void const * ClientCookie;
    RSCLIB_STATS Stats;
    RSCLIB_ACTIVE_SCU Scu;
};

C_ASSERT(sizeof(RSCLIB_CONTEXT_INTERNAL) <= sizeof(RSCLIB_SERIAL_COALESCING_CONTEXT));

static
USHORT
RscReadBe16(
    _In_reads_bytes_(2) UCHAR const * Data)
{
    return static_cast<USHORT>((Data[0] << 8) | Data[1]);
}

static
ULONG
RscReadBe32(
    _In_reads_bytes_(4) UCHAR const * Data)
{
    return (static_cast<ULONG>(Data[0]) << 24) |
           (static_cast<ULONG>(Data[1]) << 16) |
           (static_cast<ULONG>(Data[2]) << 8) |
           Data[3];
}

static
void
RscWriteBe16(
    _Out_writes_bytes_(2) UCHAR * Data,
    _In_ USHORT Value)
{
    Data[0] = static_cast<UCHAR>(Value >> 8);
    Data[1] = static_cast<UCHAR>(Value);
}

static
UCHAR *
RscGetContiguousHeader(
    _In_ NET_BUFFER const * NetBuffer,
    _In_ ULONG RequiredLength)
{
    MDL * const mdl = NET_BUFFER_CURRENT_MDL(NetBuffer);
    ULONG const offset = NET_BUFFER_CURRENT_MDL_OFFSET(NetBuffer);

    if (mdl == nullptr || NET_BUFFER_DATA_LENGTH(NetBuffer) < RequiredLength)
        return nullptr;

    ULONG const byteCount = MmGetMdlByteCount(mdl);
    if (offset > byteCount || byteCount - offset < RequiredLength)
        return nullptr;

    UCHAR * const base = static_cast<UCHAR *>(MmGetSystemAddressForMdlSafe(mdl, LowPagePriority | MdlMappingNoExecute));
    return base ? (base + offset) : nullptr;
}

static
BOOLEAN
RscParseSegment(
    _In_ NET_BUFFER_LIST const * Nbl,
    _In_ UCHAR IpHeaderOffset,
    _In_ UCHAR Flags,
    _Out_ RSCLIB_FLOW_KEY * Key,
    _Out_ ULONG * TcpSeq,
    _Out_ ULONG * TcpAck,
    _Out_ UCHAR * TcpFlags,
    _Out_ ULONG * PayloadOffset,
    _Out_ ULONG * PayloadLength,
    _Out_ USHORT * IpLengthField,
    _Out_ USHORT * UdpLengthField)
{
    RtlZeroMemory(Key, sizeof(*Key));
    *TcpSeq = 0;
    *TcpAck = 0;
    *TcpFlags = 0;
    *PayloadOffset = 0;
    *PayloadLength = 0;
    *IpLengthField = 0;
    *UdpLengthField = 0;

    NET_BUFFER * const nb = NET_BUFFER_LIST_FIRST_NB(Nbl);
    if (nb == nullptr || NET_BUFFER_NEXT_NB(nb) != nullptr)
        return FALSE;

    /* Single-MDL segments only for fast, allocation-free splice/uncoalesce. */
    MDL * const mdl = NET_BUFFER_CURRENT_MDL(nb);
    if (mdl == nullptr || mdl->Next != nullptr)
        return FALSE;

    ULONG const totalLen = NET_BUFFER_DATA_LENGTH(nb);
    if (totalLen < static_cast<ULONG>(IpHeaderOffset) + 20)
        return FALSE;

    UCHAR * const frame = RscGetContiguousHeader(nb, totalLen);
    if (frame == nullptr)
        return FALSE;

    UCHAR const * const ip = frame + IpHeaderOffset;
    UCHAR const version = ip[0] >> 4;
    ULONG ipHdrLen = 0;
    ULONG ipTotalLen = 0;
    UCHAR proto = 0;

    if (version == 4)
    {
        ipHdrLen = (ip[0] & 0x0F) * 4;
        if (ipHdrLen != 20)
            return FALSE;
        USHORT const frag = RscReadBe16(ip + 6);
        if ((frag & 0x3FFF) != 0)
            return FALSE;
        ipTotalLen = RscReadBe16(ip + 2);
        if (ipTotalLen < ipHdrLen || IpHeaderOffset + ipTotalLen > totalLen)
            return FALSE;
        proto = ip[9];
        RtlCopyMemory(Key->SrcAddr, ip + 12, 4);
        RtlCopyMemory(Key->DstAddr, ip + 16, 4);
        *IpLengthField = static_cast<USHORT>(ipTotalLen);
    }
    else if (version == 6)
    {
        ipHdrLen = 40;
        if (totalLen < static_cast<ULONG>(IpHeaderOffset) + ipHdrLen)
            return FALSE;
        ULONG const payloadLen6 = RscReadBe16(ip + 4);
        ipTotalLen = ipHdrLen + payloadLen6;
        if (IpHeaderOffset + ipTotalLen > totalLen)
            return FALSE;
        proto = ip[6];
        RtlCopyMemory(Key->SrcAddr, ip + 8, 16);
        RtlCopyMemory(Key->DstAddr, ip + 24, 16);
        *IpLengthField = static_cast<USHORT>(payloadLen6);
    }
    else
    {
        return FALSE;
    }

    ULONG const l4Off = IpHeaderOffset + ipHdrLen;
    ULONG const l4Len = ipTotalLen - ipHdrLen;
    UCHAR const * const l4 = frame + l4Off;

    if (proto == RSCLIB_IPPROTO_TCP)
    {
        if ((Flags & RSCLIB_FLAG_SKIP_TCP) != 0 || l4Len < 20)
            return FALSE;
        ULONG const tcpHdrLen = (l4[12] >> 4) * 4;
        if (tcpHdrLen < 20 || tcpHdrLen > l4Len)
            return FALSE;
        UCHAR const tcpFlags = l4[13];
        /* Disallow SYN, FIN, RST, URG, CWR, ECE; require ACK and non-empty payload. */
        if ((tcpFlags & 0xE7) != 0 || (tcpFlags & 0x10) == 0)
            return FALSE;
        ULONG const segPayload = l4Len - tcpHdrLen;
        if (segPayload == 0)
            return FALSE;

        Key->SrcPort = RscReadBe16(l4);
        Key->DstPort = RscReadBe16(l4 + 2);
        Key->IpVersion = version;
        Key->Protocol = proto;
        Key->IpHeaderOffset = IpHeaderOffset;
        Key->IpHeaderLength = static_cast<UCHAR>(ipHdrLen);
        Key->TcpHeaderLength = static_cast<UCHAR>(tcpHdrLen);
        *TcpSeq = RscReadBe32(l4 + 4);
        *TcpAck = RscReadBe32(l4 + 8);
        *TcpFlags = tcpFlags;
        *PayloadOffset = l4Off + tcpHdrLen;
        *PayloadLength = segPayload;
        return TRUE;
    }
    else if (proto == RSCLIB_IPPROTO_UDP)
    {
        if ((Flags & RSCLIB_FLAG_SKIP_UDP) != 0 || l4Len < 8)
            return FALSE;
        USHORT const udpLen = RscReadBe16(l4 + 4);
        if (udpLen < 8 || udpLen > l4Len)
            return FALSE;
        ULONG const segPayload = udpLen - 8;
        if (segPayload == 0)
            return FALSE;

        Key->SrcPort = RscReadBe16(l4);
        Key->DstPort = RscReadBe16(l4 + 2);
        Key->IpVersion = version;
        Key->Protocol = proto;
        Key->IpHeaderOffset = IpHeaderOffset;
        Key->IpHeaderLength = static_cast<UCHAR>(ipHdrLen);
        Key->TcpHeaderLength = 8;
        *PayloadOffset = l4Off + 8;
        *PayloadLength = segPayload;
        *UdpLengthField = udpLen;
        return TRUE;
    }

    return FALSE;
}

static
void
RscEmitActiveScu(
    _Inout_ RSCLIB_CONTEXT_INTERNAL * Context,
    _Inout_ NET_BUFFER_LIST *** TailOfNblChain,
    _Inout_ ULONG * NumberOfNbls)
{
    RSCLIB_ACTIVE_SCU * const scu = &Context->Scu;
    if (!scu->Active || scu->HeadNbl == nullptr)
        return;

    NET_BUFFER_LIST * const head = scu->HeadNbl;

    if (scu->SegmentCount > 1)
    {
        if (scu->Flow.Protocol == RSCLIB_IPPROTO_TCP)
        {
            NET_BUFFER_LIST_COALESCED_SEG_COUNT(head) = scu->SegmentCount;
        }
        else
        {
            NET_BUFFER_LIST_UDP_COALESCED_SEG_COUNT(head) = scu->SegmentCount;
            NET_BUFFER_LIST_UDP_COALESCED_SEG_SIZE(head) = scu->UdpSegmentSize;
        }

        head->NdisReserved[0] = const_cast<void *>(Context->ClientCookie);
        /* NdisReserved[1] already points to the first coalesced child NBL chain. */
        Context->Stats.CoalescedSegments = static_cast<USHORT>(Context->Stats.CoalescedSegments + scu->SegmentCount);
        Context->Stats.GeneratedSCUs++;
        Context->Stats.CoalescedTransportPayloadBytes += scu->TotalPayloadBytes;
    }

    head->Next = nullptr;
    **TailOfNblChain = head;
    *TailOfNblChain = &head->Next;
    ++*NumberOfNbls;

    RtlZeroMemory(scu, sizeof(*scu));
}

_Use_decl_annotations_
VOID
RSCLIBInitializeContext(
    void const * ClientCookie,
    RSCLIB_SERIAL_COALESCING_CONTEXT * Context)
{
    RtlZeroMemory(Context, sizeof(*Context));

    auto context = reinterpret_cast<RSCLIB_CONTEXT_INTERNAL *>(Context);
    context->ClientCookie = ClientCookie;
}

_Use_decl_annotations_
VOID
RSCLIBReadAndResetStats(
    RSCLIB_SERIAL_COALESCING_CONTEXT * Context,
    RSCLIB_STATS * Stats)
{
    auto context = reinterpret_cast<RSCLIB_CONTEXT_INTERNAL *>(Context);

    *Stats = context->Stats;
    RtlZeroMemory(&context->Stats, sizeof(context->Stats));
}

_Use_decl_annotations_
VOID
RSCLIBCoalesceNBL(
    RSCLIB_SERIAL_COALESCING_CONTEXT * Context,
    UCHAR IpHeaderOffset,
    UCHAR Flags,
    USHORT Reserved,
    NET_BUFFER_LIST * NetBufferList,
    NET_BUFFER_LIST *** TailOfNblChain,
    ULONG * NumberOfNbls)
{
    UNREFERENCED_PARAMETER(Reserved);

    auto context = reinterpret_cast<RSCLIB_CONTEXT_INTERNAL *>(Context);
    RSCLIB_ACTIVE_SCU * const scu = &context->Scu;

    RSCLIB_FLOW_KEY key;
    ULONG tcpSeq, tcpAck, payloadOff, payloadLen;
    USHORT ipLenField, udpLenField;
    UCHAR tcpFlags;

    if (!RscParseSegment(NetBufferList, IpHeaderOffset, Flags, &key, &tcpSeq, &tcpAck, &tcpFlags,
                         &payloadOff, &payloadLen, &ipLenField, &udpLenField))
    {
        RscEmitActiveScu(context, TailOfNblChain, NumberOfNbls);
        NetBufferList->Next = nullptr;
        **TailOfNblChain = NetBufferList;
        *TailOfNblChain = &NetBufferList->Next;
        ++*NumberOfNbls;
        return;
    }

    if (scu->Active &&
        RtlEqualMemory(&scu->Flow, &key, sizeof(key)))
    {
        BOOLEAN canMerge = FALSE;
        ULONG const newTotalPayload = scu->TotalPayloadBytes + payloadLen;
        ULONG const newIpPayload = (key.IpVersion == 4 ? key.IpHeaderLength : 0) + key.TcpHeaderLength + newTotalPayload;

        if (newIpPayload <= RSCLIB_MAX_IP_LEN)
        {
            if (key.Protocol == RSCLIB_IPPROTO_TCP)
            {
                canMerge = (tcpSeq == scu->NextTcpSeq) && (tcpAck == scu->TcpAck);
            }
            else if (key.Protocol == RSCLIB_IPPROTO_UDP)
            {
                /* URO requires all segments except possibly the last to share the first segment's size. */
                canMerge = (payloadLen <= scu->UdpSegmentSize);
            }
        }

        if (canMerge)
        {
            NET_BUFFER * const headNb = NET_BUFFER_LIST_FIRST_NB(scu->HeadNbl);
            NET_BUFFER * const curNb = NET_BUFFER_LIST_FIRST_NB(NetBufferList);
            MDL * const curMdl = NET_BUFFER_CURRENT_MDL(curNb);
            UCHAR * const headFrame = RscGetContiguousHeader(headNb, scu->Flow.IpHeaderOffset + scu->Flow.IpHeaderLength + scu->Flow.TcpHeaderLength);

            if (headFrame != nullptr && curMdl != nullptr)
            {
                /* Save original child MDL state in child's NdisReserved[0..1] for lossless uncoalescing. */
                ULONG const origMdlOffset = NET_BUFFER_CURRENT_MDL_OFFSET(curNb);
                ULONG const origMdlByteOffset = curMdl->ByteOffset;
                ULONG const origMdlByteCount = curMdl->ByteCount;
                ULONG const stripBytes = origMdlOffset + payloadOff;

                if (stripBytes < origMdlByteCount && (origMdlByteCount - stripBytes) >= payloadLen)
                {
                    NetBufferList->NdisReserved[0] = reinterpret_cast<void *>(static_cast<ULONG_PTR>(origMdlByteOffset));
                    NetBufferList->NdisReserved[1] = reinterpret_cast<void *>(static_cast<ULONG_PTR>(origMdlByteCount));

                    curMdl->ByteOffset = origMdlByteOffset + stripBytes;
                    curMdl->ByteCount = payloadLen;
                    curMdl->Next = nullptr;

                    if (scu->SegmentCount == 1)
                    {
                        scu->HeadNbl->NdisReserved[1] = NetBufferList;
                    }
                    else
                    {
                        scu->LastCoalescedNbl->Next = NetBufferList;
                    }
                    NetBufferList->Next = nullptr;
                    scu->LastCoalescedNbl = NetBufferList;

                    scu->LastPayloadMdl->Next = curMdl;
                    scu->LastPayloadMdl = curMdl;

                    NET_BUFFER_DATA_LENGTH(headNb) += payloadLen;
                    scu->TotalPayloadBytes = newTotalPayload;
                    scu->SegmentCount++;

                    UCHAR * const headIp = headFrame + scu->Flow.IpHeaderOffset;
                    if (key.IpVersion == 4)
                    {
                        RscWriteBe16(headIp + 2, static_cast<USHORT>(newIpPayload));
                    }
                    else
                    {
                        RscWriteBe16(headIp + 4, static_cast<USHORT>(newIpPayload));
                    }

                    if (key.Protocol == RSCLIB_IPPROTO_TCP)
                    {
                        UCHAR * const headTcp = headIp + scu->Flow.IpHeaderLength;
                        scu->NextTcpSeq = tcpSeq + payloadLen;
                        if ((tcpFlags & 0x08) != 0)
                        {
                            /* Propagate PSH and flush the SCU immediately. */
                            headTcp[13] |= 0x08;
                            RscEmitActiveScu(context, TailOfNblChain, NumberOfNbls);
                        }
                    }
                    else
                    {
                        UCHAR * const headUdp = headIp + scu->Flow.IpHeaderLength;
                        RscWriteBe16(headUdp + 4, static_cast<USHORT>(8 + newTotalPayload));
                        if (payloadLen < scu->UdpSegmentSize)
                        {
                            /* Trailing smaller UDP datagram ends the URO run. */
                            RscEmitActiveScu(context, TailOfNblChain, NumberOfNbls);
                        }
                    }
                    return;
                }
            }
        }
    }

    /* Start a new active SCU from this segment. */
    RscEmitActiveScu(context, TailOfNblChain, NumberOfNbls);

    NET_BUFFER * const nb = NET_BUFFER_LIST_FIRST_NB(NetBufferList);
    scu->Active = TRUE;
    scu->HeadNbl = NetBufferList;
    scu->LastCoalescedNbl = NetBufferList;
    scu->LastPayloadMdl = NET_BUFFER_CURRENT_MDL(nb);
    scu->Flow = key;
    scu->NextTcpSeq = tcpSeq + payloadLen;
    scu->TcpAck = tcpAck;
    scu->TotalPayloadBytes = payloadLen;
    scu->SegmentCount = 1;
    scu->UdpSegmentSize = static_cast<USHORT>(payloadLen);
    scu->OriginalHeadDataLength = static_cast<USHORT>(NET_BUFFER_DATA_LENGTH(nb));
    scu->OriginalHeadIpLength = ipLenField;
    scu->OriginalHeadUdpLength = udpLenField;
    scu->OriginalHeadTcpFlags = tcpFlags;
    NetBufferList->NdisReserved[0] = nullptr;
    NetBufferList->NdisReserved[1] = nullptr;

    /* A segment with PSH already set flushes immediately without holding. */
    if (key.Protocol == RSCLIB_IPPROTO_TCP && (tcpFlags & 0x08) != 0)
    {
        RscEmitActiveScu(context, TailOfNblChain, NumberOfNbls);
    }
}

_Use_decl_annotations_
VOID
RSCLIBFlushContext(
    RSCLIB_SERIAL_COALESCING_CONTEXT * Context,
    NET_BUFFER_LIST *** TailOfNblChain,
    ULONG * NumberOfNbls)
{
    auto context = reinterpret_cast<RSCLIB_CONTEXT_INTERNAL *>(Context);
    RscEmitActiveScu(context, TailOfNblChain, NumberOfNbls);
}

_Use_decl_annotations_
BOOLEAN
RscLibExUtilMatchCoalescedNBLCookie(
    NET_BUFFER_LIST const * NetBufferList,
    void const * ClientCookie)
{
    if (NetBufferList == nullptr || ClientCookie == nullptr)
        return FALSE;

    return NetBufferList->NdisReserved[0] == ClientCookie &&
           NetBufferList->NdisReserved[1] != nullptr;
}

_Use_decl_annotations_
VOID
RscLibExUncoalesceNBL(
    NET_BUFFER_LIST * NetBufferList,
    void const * ClientCookie,
    NET_BUFFER_LIST ** LastNetBufferList,
    ULONG * NumberOfNbls)
{
    if (!RscLibExUtilMatchCoalescedNBLCookie(NetBufferList, ClientCookie))
    {
        *LastNetBufferList = NetBufferList;
        *NumberOfNbls = 1;
        return;
    }

    NET_BUFFER_LIST * const savedNext = NetBufferList->Next;
    NET_BUFFER_LIST * child = static_cast<NET_BUFFER_LIST *>(NetBufferList->NdisReserved[1]);
    NET_BUFFER * const headNb = NET_BUFFER_LIST_FIRST_NB(NetBufferList);
    MDL * const headMdl = NET_BUFFER_CURRENT_MDL(headNb);

    /* Detach child MDLs from head NBL and restore head data length. */
    if (headMdl != nullptr)
        headMdl->Next = nullptr;

    ULONG removedBytes = 0;
    ULONG count = 1;
    NET_BUFFER_LIST * tail = NetBufferList;
    NetBufferList->Next = child;

    while (child != nullptr)
    {
        NET_BUFFER * const cnb = NET_BUFFER_LIST_FIRST_NB(child);
        MDL * const cmdl = NET_BUFFER_CURRENT_MDL(cnb);
        if (cmdl != nullptr)
        {
            removedBytes += cmdl->ByteCount;
            cmdl->ByteOffset = static_cast<ULONG>(reinterpret_cast<ULONG_PTR>(child->NdisReserved[0]));
            cmdl->ByteCount = static_cast<ULONG>(reinterpret_cast<ULONG_PTR>(child->NdisReserved[1]));
            cmdl->Next = nullptr;
        }
        child->NdisReserved[0] = nullptr;
        child->NdisReserved[1] = nullptr;
        tail = child;
        count++;
        child = child->Next;
    }

    if (headNb != nullptr && NET_BUFFER_DATA_LENGTH(headNb) >= removedBytes)
        NET_BUFFER_DATA_LENGTH(headNb) -= removedBytes;

    NET_BUFFER_LIST_COALESCED_SEG_COUNT(NetBufferList) = 0;
    NET_BUFFER_LIST_UDP_COALESCED_SEG_COUNT(NetBufferList) = 0;
    NET_BUFFER_LIST_UDP_COALESCED_SEG_SIZE(NetBufferList) = 0;
    NetBufferList->NdisReserved[0] = nullptr;
    NetBufferList->NdisReserved[1] = nullptr;

    tail->Next = savedNext;
    *LastNetBufferList = tail;
    *NumberOfNbls = count;
}
