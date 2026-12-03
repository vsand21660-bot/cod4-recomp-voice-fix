#pragma once
#include <cstdint>

// Whose a server slot is, for the one place the title's own code is overruled
// about a bot (bots.cpp, "the script's kick").
namespace bots
{
    // The client in a slot is a bot this copy added when its address is of type
    // 0 (nothing is ever addressed to it: a player's, remote or on this machine,
    // is never of that type, whatever its port) and its port is the one Join
    // gave that bot, which the table of bots keeps (0 when no bot of ours holds
    // the slot, and no bot is ever given port 0).
    constexpr bool IsOurs(uint32_t addressType, uint16_t port, uint16_t ownPort)
    {
        return addressType == 0 && ownPort != 0 && port == ownPort;
    }
}
