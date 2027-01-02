/*
 * PROJECT:     LiberNT WireGuard Virtual TUN Adapter (wintun.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     WireGuard Type 4 ChaCha20-Poly1305 transport framing and 64-bit anti-replay window
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_WINTUN_WG_H
#define LIBERNT_WINTUN_WG_H

#include <stdint.h>
#include <stddef.h>
#include "wintun_ring.h"

#define WINTUN_WG_MSG_TRANSPORT     4U
#define WINTUN_WG_HDR_SIZE          16U
#define WINTUN_WG_TAG_SIZE          16U
#define WINTUN_WG_KEY_SIZE          32U
#define WINTUN_WG_NONCE_SIZE        12U
#define WINTUN_WG_PAD_ALIGN         16U

#define WINTUN_WG_OK                0
#define WINTUN_WG_ERR_INVALID       (-1)
#define WINTUN_WG_ERR_BUFFER_SMALL  (-2)
#define WINTUN_WG_ERR_BAD_HEADER    (-3)
#define WINTUN_WG_ERR_BAD_INDEX     (-4)
#define WINTUN_WG_ERR_AUTH_FAILED   (-5)
#define WINTUN_WG_ERR_REPLAY        (-6)

#define IOCTL_WINTUN_SET_SESSION    0x00122400U
#define IOCTL_WINTUN_TX_ENQUEUE     0x00122404U
#define IOCTL_WINTUN_TX_SEAL        0x00122408U
#define IOCTL_WINTUN_RX_OPEN        0x0012240CU
#define IOCTL_WINTUN_RX_DEQUEUE     0x00122410U
#define IOCTL_WINTUN_GET_STATS      0x00122414U

typedef struct _WINTUN_REPLAY_WINDOW
{
    uint64_t MaxCounter;
    uint64_t Bitmap;
    int      Initialized;
} WINTUN_REPLAY_WINDOW;

typedef struct _WINTUN_WG_SESSION_CONFIG
{
    uint32_t LocalIndex;
    uint32_t RemoteIndex;
    uint8_t  SendKey[WINTUN_WG_KEY_SIZE];
    uint8_t  RecvKey[WINTUN_WG_KEY_SIZE];
} WINTUN_WG_SESSION_CONFIG;

typedef struct _WINTUN_WG_SESSION
{
    uint32_t Active;
    uint32_t LocalIndex;
    uint32_t RemoteIndex;
    uint8_t  SendKey[WINTUN_WG_KEY_SIZE];
    uint8_t  RecvKey[WINTUN_WG_KEY_SIZE];
    uint64_t SendCounter;
    WINTUN_REPLAY_WINDOW Replay;
    uint64_t PacketsSealed;
    uint64_t PacketsOpened;
    uint64_t AuthFailures;
    uint64_t ReplayDrops;
} WINTUN_WG_SESSION;

typedef struct _WINTUN_DRV_STATS
{
    WINTUN_RING_STATS TxRing;
    WINTUN_RING_STATS RxRing;
    uint64_t PacketsSealed;
    uint64_t PacketsOpened;
    uint64_t AuthFailures;
    uint64_t ReplayDrops;
    uint32_t SessionActive;
    uint32_t Reserved;
} WINTUN_DRV_STATS;

void WintunChaCha20Poly1305Seal(const uint8_t Key[32],
                                const uint8_t Nonce[12],
                                const uint8_t *Aad,
                                size_t AadLen,
                                const uint8_t *Plain,
                                size_t PlainLen,
                                uint8_t *CipherOut,
                                uint8_t TagOut[16]);

int WintunChaCha20Poly1305Open(const uint8_t Key[32],
                               const uint8_t Nonce[12],
                               const uint8_t *Aad,
                               size_t AadLen,
                               const uint8_t *Cipher,
                               size_t CipherLen,
                               const uint8_t Tag[16],
                               uint8_t *PlainOut);

void WintunReplayInit(WINTUN_REPLAY_WINDOW *Win);
int WintunReplayCheckAndUpdate(WINTUN_REPLAY_WINDOW *Win, uint64_t Counter);

int WintunWgSessionInit(WINTUN_WG_SESSION *Session, const WINTUN_WG_SESSION_CONFIG *Config);

int WintunWgSealTransport(WINTUN_WG_SESSION *Session,
                          const uint8_t *IpPacket,
                          uint32_t IpLen,
                          uint8_t *OutFrame,
                          uint32_t OutCap,
                          uint32_t *OutLen);

int WintunWgOpenTransport(WINTUN_WG_SESSION *Session,
                          const uint8_t *Frame,
                          uint32_t FrameLen,
                          uint8_t *OutIp,
                          uint32_t OutCap,
                          uint32_t *OutIpLen);

#endif /* LIBERNT_WINTUN_WG_H */
