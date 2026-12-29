// The sessions that this console is in: the group in the lobby, and the players of a match.

#pragma once

#include "objects/object_reads.h"
#include "types/variables_network.h"

#include <cstdint>

namespace h3::native::game::open_sessions
{
    // One of the sessions (vars::kPartySession, vars::kThirdSession ..), or 0 if it isn't open.
    // +424440 of a session is its state: 0 not open, 4 to 9 it is established or about to end
    inline uint32_t OpenSession(uint32_t which)
    {
        const uint32_t session = objects::Load8(vars::kLifeCycle) != 0 ? objects::Load32(which) : 0;
        return session != 0 && objects::Load32(session + 424440) != 0 ? session : 0;
    }
}
