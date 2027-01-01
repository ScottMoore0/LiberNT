/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     ntdll Windows 11 24H2 persisted state location resolver tests
 */

#include <hostcheck.h>
#include <string.h>
#include "win11_state.c"

int main(void)
{
    const uint16_t DefPath[] = { 'S','y','s','t','e','m','\\','S','t','a','t','e', 0 };
    uint16_t Out[32];
    uint32_t Needed = 0;

    HOST_CHECK(RtlResolvePersistedStatePath16(NULL, Out, sizeof(Out), &Needed) == RTL_PERSISTED_STATE_INVALID_PARAM);
    HOST_CHECK(RtlResolvePersistedStatePath16(DefPath, NULL, 0U, &Needed) == RTL_PERSISTED_STATE_BUFFER_TOO_SMALL);
    HOST_CHECK(Needed == sizeof(DefPath));

    HOST_CHECK(RtlResolvePersistedStatePath16(DefPath, Out, Needed - 2U, &Needed) == RTL_PERSISTED_STATE_BUFFER_TOO_SMALL);
    HOST_CHECK(RtlResolvePersistedStatePath16(DefPath, Out, sizeof(Out), &Needed) == RTL_PERSISTED_STATE_OK);
    HOST_CHECK(Needed == sizeof(DefPath));
    HOST_CHECK(memcmp(Out, DefPath, sizeof(DefPath)) == 0);

    HOST_CHECK_DONE();
}
