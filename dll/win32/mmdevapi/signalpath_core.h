/*
 * PROJECT:     LiberNT Core Audio
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     DeviceTopology signal path BFS graph traversal core
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_MMDEVAPI_SIGNALPATH_CORE_H
#define LIBERNT_MMDEVAPI_SIGNALPATH_CORE_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MMDEVAPI_SP_PART_CONNECTOR  1U
#define MMDEVAPI_SP_PART_SUBUNIT    2U
#define MMDEVAPI_SP_MAKE_ID(kind, idx) ((((uint32_t)(kind)) << 16) | ((uint32_t)(idx) & 0xFFFFU))
#define MMDEVAPI_SP_KIND(id)        ((id) >> 16)
#define MMDEVAPI_SP_INDEX(id)       ((id) & 0xFFFFU)

#define MMDEVAPI_SP_KSFILTER_NODE   0xFFFFFFFFU

#define MMDEVAPI_SP_OK              0
#define MMDEVAPI_SP_INVALID_ARG     1
#define MMDEVAPI_SP_NOT_FOUND       2
#define MMDEVAPI_SP_OUT_OF_MEMORY   3

typedef struct _MMDEVAPI_SP_EDGE
{
    uint32_t FromNode;
    uint32_t FromNodePin;
    uint32_t ToNode;
    uint32_t ToNodePin;
} MMDEVAPI_SP_EDGE;

/*
 * Finds a shortest signal path between from_id and to_id over the topology
 * connection graph. On success, allocates *out_ids (caller frees with free())
 * containing *out_count local part IDs ordered from to_id (index 0) back to
 * from_id (index *out_count - 1), matching Windows 11 IDeviceTopology::GetSignalPath.
 *
 * node_is_mixed (optional, length node_count): non-zero marks SUM/MUX subunits
 * skipped as intermediate hops when reject_mixed != 0.
 */
int mmdevapi_find_signal_path(uint32_t pin_count,
                              uint32_t node_count,
                              const uint8_t *node_is_mixed,
                              const MMDEVAPI_SP_EDGE *edges,
                              uint32_t edge_count,
                              uint32_t from_id,
                              uint32_t to_id,
                              int reject_mixed,
                              uint32_t **out_ids,
                              uint32_t *out_count);

#ifdef __cplusplus
}
#endif

#endif /* LIBERNT_MMDEVAPI_SIGNALPATH_CORE_H */
