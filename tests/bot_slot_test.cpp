// Whose a server slot is (runtime/bot_slot.h): the one question the title's own
// kick is overruled by, in a match with bots. A bot this copy added is left
// alone, and nobody else is: not a player on another machine, not the host's own
// client, not a bot whose slot another one has taken, not a slot nobody added a
// bot to.
//
// It asserts rather than reporting, so ctest passes or fails.
#include "bot_slot.h"

#include <cstdint>
#include <cstdio>
#include <string>

namespace
{
    int g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        if (ok) return;
        g_failures++;
        std::printf("FAILED: %s\n", what.c_str());
    }

    // The address types the server keeps a client's address by: a bot's is 0
    // (nothing is addressed to it), the host's own client's is the loopback's,
    // and a player's is an address type of the network.
    constexpr uint32_t kBot = 0;
}

static_assert(bots::IsOurs(kBot, 1, 1), "the first port a bot is given");
static_assert(!bots::IsOurs(4, 1, 1), "a player is not a bot");

int main()
{
    Check(bots::IsOurs(kBot, 7, 7), "a bot in the slot with the port the table kept for it is ours");
    Check(bots::IsOurs(kBot, 1, 1), "the first port a bot is given");
    Check(bots::IsOurs(kBot, 0xFFFF, 0xFFFF), "the last port a bot is given");

    // Another bot in the slot than the one the table knows: the table is stale.
    Check(!bots::IsOurs(kBot, 8, 7), "a slot another bot took is not the table's bot");
    Check(!bots::IsOurs(kBot, 7, 8), "and not the other way round");

    // No bot of ours in the slot: the table holds port 0, which no bot is given,
    // and a client of type 0 whose port is 0 does not make one ours.
    Check(!bots::IsOurs(kBot, 0, 0), "an empty table entry never matches, whatever the client's port");
    Check(!bots::IsOurs(kBot, 7, 0), "a test client the title added itself, which the table has no port for");

    // Nobody addressable is ever ours, whatever port they send from.
    for (uint32_t type = 1; type < 256; type++) {
        Check(!bots::IsOurs(type, 7, 7), "a client of address type " + std::to_string(type) + " with a bot's port is not ours");
        Check(!bots::IsOurs(type, 0, 0), "a client of address type " + std::to_string(type) + " and no port is not ours");
    }
    Check(!bots::IsOurs(0xFFFFFFFFu, 3074, 3074), "a type no server has is not ours");
    Check(!bots::IsOurs(4, 3074, 3074), "a player on the usual port is not ours even when the table has that port");

    if (g_failures) {
        std::printf("%d checks failed\n", g_failures);
        return 1;
    }
    std::printf("bot-slot: all checks passed\n");
    return 0;
}
