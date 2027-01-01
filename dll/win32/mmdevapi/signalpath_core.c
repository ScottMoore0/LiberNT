/*
 * PROJECT:     LiberNT Core Audio
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     DeviceTopology signal path BFS graph traversal core
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <stdlib.h>
#include <string.h>
#include "signalpath_core.h"

static int sp_id_to_vertex(uint32_t pin_count, uint32_t node_count, uint32_t local_id, uint32_t *vertex_out)
{
    uint32_t kind = MMDEVAPI_SP_KIND(local_id);
    uint32_t index = MMDEVAPI_SP_INDEX(local_id);

    if (kind == MMDEVAPI_SP_PART_CONNECTOR)
    {
        if (index >= pin_count)
            return 0;
        *vertex_out = index;
        return 1;
    }
    if (kind == MMDEVAPI_SP_PART_SUBUNIT)
    {
        if (index >= node_count)
            return 0;
        *vertex_out = pin_count + index;
        return 1;
    }
    return 0;
}

static uint32_t sp_vertex_to_id(uint32_t pin_count, uint32_t vertex)
{
    if (vertex < pin_count)
        return MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_CONNECTOR, vertex);
    return MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_SUBUNIT, vertex - pin_count);
}

static int sp_edge_endpoint_vertex(uint32_t pin_count, uint32_t node_count,
                                   uint32_t node, uint32_t pin, uint32_t *vertex_out)
{
    if (node == MMDEVAPI_SP_KSFILTER_NODE)
    {
        if (pin >= pin_count)
            return 0;
        *vertex_out = pin;
        return 1;
    }
    if (node >= node_count)
        return 0;
    *vertex_out = pin_count + node;
    return 1;
}

static int sp_vertex_is_mixed(uint32_t pin_count, const uint8_t *node_is_mixed, uint32_t vertex)
{
    if (!node_is_mixed || vertex < pin_count)
        return 0;
    return node_is_mixed[vertex - pin_count] != 0U ? 1 : 0;
}

int mmdevapi_find_signal_path(uint32_t pin_count,
                              uint32_t node_count,
                              const uint8_t *node_is_mixed,
                              const MMDEVAPI_SP_EDGE *edges,
                              uint32_t edge_count,
                              uint32_t from_id,
                              uint32_t to_id,
                              int reject_mixed,
                              uint32_t **out_ids,
                              uint32_t *out_count)
{
    uint32_t total;
    uint32_t start_v = 0;
    uint32_t end_v = 0;
    uint32_t *queue = NULL;
    uint32_t *parent = NULL;
    uint8_t *visited = NULL;
    uint32_t *result = NULL;
    uint32_t qhead = 0, qtail = 0;
    uint32_t path_len = 0;
    uint32_t cur, i;
    int found = 0;

    if (!out_ids || !out_count)
        return MMDEVAPI_SP_INVALID_ARG;
    *out_ids = NULL;
    *out_count = 0U;

    if (pin_count > 65535U || node_count > 65535U)
        return MMDEVAPI_SP_INVALID_ARG;
    total = pin_count + node_count;
    if (total == 0U)
        return MMDEVAPI_SP_NOT_FOUND;

    if (!sp_id_to_vertex(pin_count, node_count, from_id, &start_v) ||
        !sp_id_to_vertex(pin_count, node_count, to_id, &end_v))
        return MMDEVAPI_SP_NOT_FOUND;

    /* Same-part trivial path: Windows 11 returns S_OK with 1-element list [to_id]. */
    if (start_v == end_v)
    {
        result = (uint32_t *)malloc(sizeof(uint32_t));
        if (!result)
            return MMDEVAPI_SP_OUT_OF_MEMORY;
        result[0] = to_id;
        *out_ids = result;
        *out_count = 1U;
        return MMDEVAPI_SP_OK;
    }

    if (!edges || edge_count == 0U)
        return MMDEVAPI_SP_NOT_FOUND;

    queue = (uint32_t *)malloc((size_t)total * sizeof(uint32_t));
    parent = (uint32_t *)malloc((size_t)total * sizeof(uint32_t));
    visited = (uint8_t *)calloc(total, sizeof(uint8_t));
    if (!queue || !parent || !visited)
    {
        free(queue);
        free(parent);
        free(visited);
        return MMDEVAPI_SP_OUT_OF_MEMORY;
    }

    for (i = 0; i < total; ++i)
        parent[i] = 0xFFFFFFFFU;

    visited[start_v] = 1U;
    queue[qtail++] = start_v;

    while (qhead < qtail)
    {
        cur = queue[qhead++];
        if (cur == end_v)
        {
            found = 1;
            break;
        }

        for (i = 0; i < edge_count; ++i)
        {
            uint32_t u = 0, v = 0, next;

            if (!sp_edge_endpoint_vertex(pin_count, node_count, edges[i].FromNode, edges[i].FromNodePin, &u) ||
                !sp_edge_endpoint_vertex(pin_count, node_count, edges[i].ToNode, edges[i].ToNodePin, &v))
                continue;

            if (u == cur)
                next = v;
            else if (v == cur)
                next = u;
            else
                continue;

            if (visited[next])
                continue;
            if (reject_mixed && next != end_v && sp_vertex_is_mixed(pin_count, node_is_mixed, next))
                continue;

            visited[next] = 1U;
            parent[next] = cur;
            queue[qtail++] = next;
        }
    }

    if (!found)
    {
        free(queue);
        free(parent);
        free(visited);
        return MMDEVAPI_SP_NOT_FOUND;
    }

    /* Count path length from end_v back to start_v */
    cur = end_v;
    while (cur != 0xFFFFFFFFU)
    {
        path_len++;
        if (cur == start_v)
            break;
        cur = parent[cur];
    }

    result = (uint32_t *)malloc((size_t)path_len * sizeof(uint32_t));
    if (!result)
    {
        free(queue);
        free(parent);
        free(visited);
        return MMDEVAPI_SP_OUT_OF_MEMORY;
    }

    /* Emit in Windows 11 order: result[0] = to_id ... result[path_len - 1] = from_id */
    cur = end_v;
    for (i = 0; i < path_len; ++i)
    {
        result[i] = sp_vertex_to_id(pin_count, cur);
        cur = parent[cur];
    }

    free(queue);
    free(parent);
    free(visited);
    *out_ids = result;
    *out_count = path_len;
    return MMDEVAPI_SP_OK;
}
