/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     9P2000.L /mnt/c filesystem protocol handler & full VM event loop dispatcher
 */

#include <string.h>
#include "p9_runner.h"

static uint16_t P9Rd16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t P9Rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t P9Rd64(const uint8_t *p)
{
    return (uint64_t)P9Rd32(p) | ((uint64_t)P9Rd32(p + 4) << 32);
}

static void P9Wr16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)(v >> 8);
}

static void P9Wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void P9Wr64(uint8_t *p, uint64_t v)
{
    P9Wr32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    P9Wr32(p + 4, (uint32_t)(v >> 32));
}

static void WrQid(uint8_t *p, uint8_t Type, uint32_t Ver, uint64_t Path)
{
    p[0] = Type;
    P9Wr32(p + 1, Ver);
    P9Wr64(p + 5, Path);
}

static size_t MakeError(uint8_t *Resp, size_t Cap, uint16_t Tag, uint32_t Ecode)
{
    if (Cap < 11U)
        return 0;
    P9Wr32(Resp, 11U);
    Resp[4] = P9L_RLERROR;
    P9Wr16(Resp + 5, Tag);
    P9Wr32(Resp + 7, Ecode);
    return 11U;
}

static P9L_FID *FindFid(P9L_SERVER *Srv, uint32_t Fid)
{
    uint32_t i;
    for (i = 0; i < P9L_MAX_FIDS; ++i)
    {
        if (Srv->Fids[i].InUse && Srv->Fids[i].Fid == Fid)
            return &Srv->Fids[i];
    }
    return NULL;
}

static P9L_FID *AllocFid(P9L_SERVER *Srv, uint32_t Fid, uint32_t FileIndex)
{
    uint32_t i;
    if (FindFid(Srv, Fid) != NULL)
        return NULL;
    for (i = 0; i < P9L_MAX_FIDS; ++i)
    {
        if (!Srv->Fids[i].InUse)
        {
            Srv->Fids[i].InUse = 1U;
            Srv->Fids[i].Fid = Fid;
            Srv->Fids[i].FileIndex = FileIndex;
            Srv->Fids[i].Opened = 0U;
            return &Srv->Fids[i];
        }
    }
    return NULL;
}

void LntVmP9Init(P9L_SERVER *Srv, const char *MountTag)
{
    size_t Len;
    if (!Srv)
        return;
    memset(Srv, 0, sizeof(*Srv));
    Srv->Msize = 8192U;
    if (MountTag)
    {
        Len = strlen(MountTag);
        if (Len >= sizeof(Srv->MountTag))
            Len = sizeof(Srv->MountTag) - 1U;
        memcpy(Srv->MountTag, MountTag, Len);
    }
    /* Slot 0 is always the mount root directory */
    Srv->Files[0].InUse = 1U;
    Srv->Files[0].IsDir = 1U;
    Srv->Files[0].QidPath = 1ULL;
    Srv->Files[0].Name[0] = '/';
    Srv->Files[0].Name[1] = '\0';
}

int LntVmP9AddFile(P9L_SERVER *Srv, const char *RelPath, const uint8_t *Data, uint32_t Size)
{
    uint32_t i;
    size_t Len;
    if (!Srv || !RelPath || RelPath[0] == '\0' || Size > P9L_MAX_FILE_BYTES)
        return 0;
    Len = strlen(RelPath);
    if (Len >= P9L_MAX_PATH)
        return 0;
    for (i = 1U; i < P9L_MAX_FILES; ++i)
    {
        if (!Srv->Files[i].InUse)
        {
            Srv->Files[i].InUse = 1U;
            Srv->Files[i].IsDir = 0U;
            Srv->Files[i].QidPath = (uint64_t)(i + 1U);
            memcpy(Srv->Files[i].Name, RelPath, Len + 1U);
            if (Data && Size > 0U)
                memcpy(Srv->Files[i].Data, Data, Size);
            Srv->Files[i].Size = Size;
            return 1;
        }
    }
    return 0;
}

size_t LntVmP9Dispatch(P9L_SERVER *Srv, const uint8_t *Req, size_t ReqLen,
                       uint8_t *Resp, size_t RespCap)
{
    uint32_t MsgSize;
    uint8_t Type;
    uint16_t Tag;

    if (!Srv || !Req || !Resp || ReqLen < 7U || RespCap < 16U)
        return 0;

    MsgSize = P9Rd32(Req);
    if (MsgSize < 7U || MsgSize > ReqLen)
        return 0;

    Type = Req[4];
    Tag = P9Rd16(Req + 5);

    switch (Type)
    {
        case P9L_TVERSION:
        {
            const char Ver[] = "9P2000.L";
            uint32_t ReqMsize;
            uint32_t OutLen = 7U + 4U + 2U + 8U;
            if (MsgSize < 13U || RespCap < OutLen)
                return 0;
            ReqMsize = P9Rd32(Req + 7);
            if (ReqMsize < Srv->Msize && ReqMsize >= 256U)
                Srv->Msize = ReqMsize;
            P9Wr32(Resp, OutLen);
            Resp[4] = P9L_RVERSION;
            P9Wr16(Resp + 5, Tag);
            P9Wr32(Resp + 7, Srv->Msize);
            P9Wr16(Resp + 11, 8U);
            memcpy(Resp + 13, Ver, 8U);
            return OutLen;
        }
        case P9L_TATTACH:
        {
            uint32_t Fid;
            if (MsgSize < 15U || RespCap < 20U)
                return 0;
            Fid = P9Rd32(Req + 7);
            if (!AllocFid(Srv, Fid, 0U))
                return MakeError(Resp, RespCap, Tag, 22U); /* EINVAL */
            P9Wr32(Resp, 20U);
            Resp[4] = P9L_RATTACH;
            P9Wr16(Resp + 5, Tag);
            WrQid(Resp + 7, P9L_QTDIR, 0U, Srv->Files[0].QidPath);
            return 20U;
        }
        case P9L_TWALK:
        {
            uint32_t Fid, NewFid;
            uint16_t Nwname, w;
            size_t Pos = 17U;
            P9L_FID *Base;
            uint32_t TargetIdx;
            char PathBuf[P9L_MAX_PATH];
            size_t PathLen = 0;

            if (MsgSize < 17U)
                return 0;
            Fid = P9Rd32(Req + 7);
            NewFid = P9Rd32(Req + 11);
            Nwname = P9Rd16(Req + 15);
            Base = FindFid(Srv, Fid);
            if (!Base)
                return MakeError(Resp, RespCap, Tag, 9U); /* EBADF */
            TargetIdx = Base->FileIndex;

            if (Nwname == 0U)
            {
                if (NewFid != Fid && !AllocFid(Srv, NewFid, TargetIdx))
                    return MakeError(Resp, RespCap, Tag, 22U);
                P9Wr32(Resp, 9U);
                Resp[4] = P9L_RWALK;
                P9Wr16(Resp + 5, Tag);
                P9Wr16(Resp + 7, 0U);
                return 9U;
            }

            PathBuf[0] = '\0';
            for (w = 0; w < Nwname; ++w)
            {
                uint16_t SLen;
                if (Pos + 2U > MsgSize)
                    return MakeError(Resp, RespCap, Tag, 22U);
                SLen = P9Rd16(Req + Pos);
                Pos += 2U;
                if (Pos + SLen > MsgSize || SLen == 0U)
                    return MakeError(Resp, RespCap, Tag, 22U);
                /* Reject parent traversal escaping mount root */
                if ((SLen == 2U && Req[Pos] == '.' && Req[Pos + 1] == '.') ||
                    memchr(Req + Pos, '/', SLen) != NULL ||
                    memchr(Req + Pos, '\\', SLen) != NULL)
                    return MakeError(Resp, RespCap, Tag, 13U); /* EACCES */
                if (PathLen + (PathLen ? 1U : 0U) + SLen >= sizeof(PathBuf))
                    return MakeError(Resp, RespCap, Tag, 36U); /* ENAMETOOLONG */
                if (PathLen > 0U)
                    PathBuf[PathLen++] = '/';
                memcpy(PathBuf + PathLen, Req + Pos, SLen);
                PathLen += SLen;
                PathBuf[PathLen] = '\0';
                Pos += SLen;
            }

            {
                uint32_t Found = 0U;
                uint32_t i;
                for (i = 1U; i < P9L_MAX_FILES; ++i)
                {
                    if (Srv->Files[i].InUse && strcmp(Srv->Files[i].Name, PathBuf) == 0)
                    {
                        TargetIdx = i;
                        Found = 1U;
                        break;
                    }
                }
                if (!Found)
                    return MakeError(Resp, RespCap, Tag, 2U); /* ENOENT */
            }

            if (NewFid != Fid)
            {
                if (!AllocFid(Srv, NewFid, TargetIdx))
                    return MakeError(Resp, RespCap, Tag, 22U);
            }
            else
            {
                Base->FileIndex = TargetIdx;
            }

            if (RespCap < 22U)
                return 0;
            P9Wr32(Resp, 22U);
            Resp[4] = P9L_RWALK;
            P9Wr16(Resp + 5, Tag);
            P9Wr16(Resp + 7, 1U);
            WrQid(Resp + 9,
                  Srv->Files[TargetIdx].IsDir ? P9L_QTDIR : P9L_QTFILE,
                  0U, Srv->Files[TargetIdx].QidPath);
            return 22U;
        }
        case P9L_TLOPEN:
        case P9L_TOPEN:
        {
            uint32_t Fid;
            P9L_FID *F;
            if (MsgSize < 12U || RespCap < 24U)
                return 0;
            Fid = P9Rd32(Req + 7);
            F = FindFid(Srv, Fid);
            if (!F)
                return MakeError(Resp, RespCap, Tag, 9U);
            F->Opened = 1U;
            P9Wr32(Resp, 24U);
            Resp[4] = (Type == P9L_TLOPEN) ? P9L_RLOPEN : P9L_ROPEN;
            P9Wr16(Resp + 5, Tag);
            WrQid(Resp + 7,
                  Srv->Files[F->FileIndex].IsDir ? P9L_QTDIR : P9L_QTFILE,
                  0U, Srv->Files[F->FileIndex].QidPath);
            P9Wr32(Resp + 20, Srv->Msize - 24U);
            return 24U;
        }
        case P9L_TREAD:
        {
            uint32_t Fid, Count, ToRead;
            uint64_t Offset;
            P9L_FID *F;
            P9L_FILE *File;

            if (MsgSize < 23U)
                return 0;
            Fid = P9Rd32(Req + 7);
            Offset = P9Rd64(Req + 11);
            Count = P9Rd32(Req + 19);
            F = FindFid(Srv, Fid);
            if (!F || !F->Opened)
                return MakeError(Resp, RespCap, Tag, 9U);
            File = &Srv->Files[F->FileIndex];
            if (Offset >= File->Size)
                ToRead = 0U;
            else
            {
                uint32_t Rem = File->Size - (uint32_t)Offset;
                ToRead = (Count < Rem) ? Count : Rem;
            }
            if (11U + ToRead > RespCap)
                ToRead = (uint32_t)(RespCap - 11U);
            P9Wr32(Resp, 11U + ToRead);
            Resp[4] = P9L_RREAD;
            P9Wr16(Resp + 5, Tag);
            P9Wr32(Resp + 7, ToRead);
            if (ToRead > 0U)
                memcpy(Resp + 11, File->Data + Offset, ToRead);
            return 11U + ToRead;
        }
        case P9L_TWRITE:
        {
            uint32_t Fid, Count;
            uint64_t Offset;
            P9L_FID *F;
            P9L_FILE *File;

            if (MsgSize < 23U || RespCap < 11U)
                return 0;
            Fid = P9Rd32(Req + 7);
            Offset = P9Rd64(Req + 11);
            Count = P9Rd32(Req + 19);
            if (23U + Count > MsgSize)
                return MakeError(Resp, RespCap, Tag, 22U);
            F = FindFid(Srv, Fid);
            if (!F || !F->Opened)
                return MakeError(Resp, RespCap, Tag, 9U);
            File = &Srv->Files[F->FileIndex];
            if (File->IsDir || Offset > P9L_MAX_FILE_BYTES || Count > P9L_MAX_FILE_BYTES - (uint32_t)Offset)
                return MakeError(Resp, RespCap, Tag, 28U); /* ENOSPC */
            memcpy(File->Data + Offset, Req + 23, Count);
            if ((uint32_t)Offset + Count > File->Size)
                File->Size = (uint32_t)Offset + Count;
            P9Wr32(Resp, 11U);
            Resp[4] = P9L_RWRITE;
            P9Wr16(Resp + 5, Tag);
            P9Wr32(Resp + 7, Count);
            return 11U;
        }
        case P9L_TCLUNK:
        {
            uint32_t Fid;
            P9L_FID *F;
            if (MsgSize < 11U || RespCap < 7U)
                return 0;
            Fid = P9Rd32(Req + 7);
            F = FindFid(Srv, Fid);
            if (!F)
                return MakeError(Resp, RespCap, Tag, 9U);
            memset(F, 0, sizeof(*F));
            P9Wr32(Resp, 7U);
            Resp[4] = P9L_RCLUNK;
            P9Wr16(Resp + 5, Tag);
            return 7U;
        }
        default:
            return MakeError(Resp, RespCap, Tag, 95U); /* EOPNOTSUPP */
    }
}

void LntVmLoopInit(LNTVM_VM_LOOP *Loop, const char *MountTag, uint8_t *DiskImage, size_t DiskBytes)
{
    if (!Loop)
        return;
    memset(Loop, 0, sizeof(*Loop));
    LntVmUartInit(&Loop->Uart);
    LntVmP9Init(&Loop->P9, MountTag ? MountTag : "mnt_c");
    Loop->DiskImage = DiskImage;
    Loop->DiskBytes = DiskBytes;
}

int LntVmLoopHandlePio(LNTVM_VM_LOOP *Loop, uint16_t Port, uint8_t IsWrite, uint8_t *Value)
{
    if (!Loop || !Value)
        return 0;
    if (Port < 0x3F8U || Port > 0x3FFU)
        return 0;
    if (IsWrite)
        LntVmUartWrite(&Loop->Uart, (uint16_t)(Port - 0x3F8U), *Value);
    else
        *Value = LntVmUartRead(&Loop->Uart, (uint16_t)(Port - 0x3F8U));
    Loop->UartOps++;
    return 1;
}

int LntVmLoopHandleBlk(LNTVM_VM_LOOP *Loop, const VIRTIO_BLK_REQ_HDR *Req,
                       uint8_t *DataBuf, size_t DataLen, uint8_t *StatusOut)
{
    uint8_t St;
    if (!Loop || !Req || !StatusOut)
        return 0;
    St = LntVmVirtioBlkExecute(Loop->DiskImage, Loop->DiskBytes, Req, DataBuf, DataLen);
    *StatusOut = St;
    Loop->BlkOps++;
    return (St == VIRTIO_BLK_S_OK) ? 1 : 0;
}

int LntVmLoopHandleVsock(LNTVM_VM_LOOP *Loop, const VIRTIO_VSOCK_HDR *Rx, VIRTIO_VSOCK_HDR *Tx)
{
    int Ok;
    if (!Loop || !Rx || !Tx)
        return 0;
    Ok = LntVmVirtioVsockHandle(Rx, Tx);
    if (Ok)
        Loop->VsockOps++;
    return Ok;
}

size_t LntVmLoopHandle9p(LNTVM_VM_LOOP *Loop, const uint8_t *Req, size_t ReqLen,
                         uint8_t *Resp, size_t RespCap)
{
    size_t N;
    if (!Loop)
        return 0;
    N = LntVmP9Dispatch(&Loop->P9, Req, ReqLen, Resp, RespCap);
    if (N > 0U)
        Loop->P9Ops++;
    return N;
}
