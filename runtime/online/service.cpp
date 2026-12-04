#include "service.h"
#include "arrival.h"
#include "background_start.h"
#include "copy_lock.h"
#include "lookup.h"
#include "transport.h"
#include "../console.h"
#include "../diagnostics.h"
#include "../env.h"
#include "../kernel/kernel.h"
#include "../log.h"
#include "../signin.h"
#include "../title.h"
#include "../version.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <mutex>

namespace
{
    // A backend and those tried after it when it does not start.
    struct Backend
    {
        const char* name;
        std::unique_ptr<online::Service> (*make)();
    };
    constexpr Backend kLan[] = { { "lan", online::MakeLan }, { nullptr, nullptr } };
    constexpr Backend kServer[] = { { "server", online::MakeServer }, { nullptr, nullptr } };
    constexpr Backend kSteam[] = { { "steam", online::MakeSteam }, { "lan", online::MakeLan }, { nullptr, nullptr } };
    constexpr Backend kNone[] = { { nullptr, nullptr } };

    // MW2_NETWORK: what the player chose; none when unset or unknown.
    // MW3's multiplayer and Advanced Warfare's have lan and server only:
    // MW3's hardening (docs/security.md) was read against what those two let
    // through, Advanced Warfare's network code has had no such reading, and
    // with none the kernel keeps their sockets on the loopback (kernel/net.cpp).
    const Backend* Chosen()
    {
        const char* network = env::Text("MW2_NETWORK");
        if (!network || !*network || std::strcmp(network, "none") == 0) return kNone;
        if (std::strcmp(network, "lan") == 0) return kLan;
        if (std::strcmp(network, "server") == 0) return kServer;
#if defined(MW3_TITLE_MP) || defined(AW_TITLE_MP)
        LOGW("online: MW2_NETWORK=%s is none of none, lan, server; playing without a network", network);
#else
        if (std::strcmp(network, "steam") == 0) return kSteam;
        LOGW("online: MW2_NETWORK=%s is none of none, lan, server, steam; playing without a network", network);
#endif
        return kNone;
    }
}

bool online::EnterServiceNamespace(int& exitCode)
{
    if (Chosen() != kSteam) return true;
    return EnterSteamNamespace(exitCode);
}

namespace
{
    using Clock = std::chrono::steady_clock;

    std::atomic<const char*> g_name{ nullptr };   // the backend that started
    std::atomic<online::Service*> g_started{ nullptr };
    std::atomic<online::Progress> g_progress{ online::Progress::None };
    std::once_flag g_begun;
    Clock::time_point g_beganAt;
    std::atomic<bool> g_titleStarted{ false };
    online::LiveOnce g_live;                          // what Live() said when the title started
    std::atomic<bool> g_withoutService{ false };      // the title started without the relay server it was waiting for
    // The most the title waits for the first try of the relay server's start once
    // its name has been found: server.cpp's Welcome within 5 s, its playlists
    // within 5 s, and a second of margin.
    constexpr auto kHandshakeWorst = std::chrono::seconds(11);
    bool LiveNow();                                   // below, with Live()

    // What publishing and stopping take turns at: a service that came up as
    // the run ended is not kept, and nobody is told of it.
    std::mutex g_publishLock;
    bool g_stopping = false;
    std::shared_ptr<online::Service> g_service;   // what g_started points at
    // The relay server's start, while it goes on beside the title.
    std::unique_ptr<online::BackgroundStart> g_beside;

    double SinceBegan() { return std::chrono::duration<double>(Clock::now() - g_beganAt).count(); }

    // The service came up: Get() has it from here. `beside`: it came up on the
    // start's own thread, which the title may have outrun, so the kernel is
    // told to tell the title.
    void Publish(std::shared_ptr<online::Service> service, const char* name, bool beside)
    {
        {
            std::lock_guard lock(g_publishLock);
            if (g_stopping) return;
            g_service = std::move(service);
            g_name.store(name, std::memory_order_relaxed);
            g_started.store(g_service.get(), std::memory_order_release);
            g_progress.store(online::Progress::Up, std::memory_order_release);
            LOGI("online: the service is %s", name);
        }
        // A title that has not started asks for the state when it does, and
        // finds this one; one that has may have asked already.
        if (!beside || !g_titleStarted.load())
        {
            if (beside) LOGI("online: the network service came up %.1f s into the run, before the title started", SinceBegan());
            return;
        }
        LOGI("online: the network service came up %.1f s into the run, after the title had started: it is told", SinceBegan());
        kernel::OnlineArrived();
    }

    // What a try of the relay server's start hands the thread that is trying
    // it, so that Stop reaches a Start that is waiting on the network.
    struct Trying
    {
        std::mutex lock;
        std::shared_ptr<online::Service> service;
        void Cancel()
        {
            std::lock_guard guard(lock);
            if (service) service->Cancel();
        }
    };

    online::Attempt TryServer(Trying& trying, const Backend& backend, const std::atomic<bool>& stop,
                              std::chrono::milliseconds retryIn)
    {
        std::shared_ptr<online::Service> made = backend.make();
        {
            std::lock_guard guard(trying.lock);
            if (stop) return online::Attempt::Later;
            trying.service = made;
        }
        const bool up = made->Start();
        {
            std::lock_guard guard(trying.lock);
            trying.service.reset();
        }
        if (stop) return online::Attempt::Later;   // the run is ending
        if (up)
        {
            Publish(std::move(made), backend.name, true);
            return online::Attempt::Up;
        }
        LOGW("online: %s did not start", backend.name);
        if (made->Retry())
        {
            LOGW("online: the title is offline for now; the network service is tried again in %lld s",
                 static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(retryIn).count()));
            return online::Attempt::Later;
        }
        LOGW("online: no service started; the title stays offline");
        g_progress.store(online::Progress::Failed, std::memory_order_release);
        return online::Attempt::Never;
    }

    // The relay server, beside the title: its lookup and its handshake take as
    // long as the network does, and the title's start was held for all of it.
    void StartServerBeside(const Backend& backend)
    {
        g_progress.store(online::Progress::Starting, std::memory_order_release);
        const std::string& where = online::Inputs().server;
        LOGI("online: server %s is looked up and joined beside the title, which does not wait for it",
             where.empty() ? "(none set)" : where.c_str());
        auto trying = std::make_shared<Trying>();
        g_beside = std::make_unique<online::BackgroundStart>(
            [trying, backend](const std::atomic<bool>& stop, std::chrono::milliseconds retryIn) {
                return TryServer(*trying, backend, stop, retryIn);
            },
            online::Pace{}, [trying] { trying->Cancel(); });
    }
}

void online::Begin()
{
    std::call_once(g_begun, [] {
        g_beganAt = Clock::now();
        const Backend* const chosen = Chosen();
        if (!chosen->make)
        {
            LOGI("online: no network chosen; system link stays on this machine");
            return;
        }
        if (chosen == kServer)
        {
            StartServerBeside(*chosen);
            return;
        }
        // Steam and lan are where they were: before anything else runs, on
        // this thread, as Steam reads the app id from the environment the
        // service sets.
        g_progress.store(Progress::Starting, std::memory_order_release);
        for (const Backend* backend = chosen; backend->make; backend++)
        {
            std::shared_ptr<Service> made = backend->make();
            if (made->Start())
            {
                Publish(std::move(made), backend->name, false);
                return;
            }
            LOGW("online: %s did not start", backend->name);
        }
        LOGW("online: no service started; the title stays offline");
        g_progress.store(Progress::Failed, std::memory_order_release);
    });
}

void online::StartBeside()
{
    if (Chosen() != kServer) return;
    // What the start reads from the process is read here, on this thread, and
    // the lookup's resolver is made here: nothing the start's own thread does
    // reads the environment or the saves folder.
    Inputs();
    ServerLookup();
    Begin();
}

void online::Settle()
{
    Inputs();   // for every choice, here and on this thread: the run's player is settled before the title can ask
    const BackgroundStart* start = g_beside.get();
    if (start && start->state() == BackgroundStart::State::Starting)
    {
        // A network that answers does so in a fraction of a second (0.3 s on a
        // phone's Wi-Fi), so the title waits for what is left of the first
        // second of the start, and the start has had the executable's reading
        // and the renderer's coming up to run beside: on a PC nothing is left
        // to wait for. A name that has not been found by then -- a resolver
        // that is dead -- holds the title for no more than that. A name that
        // has been found is a network that works and is distant: the title
        // waits for the handshake that follows, whose own limits end it
        // (kHandshakeWorst), because a title that started without the service
        // has no Xbox LIVE for the run.
        const double wanted = double(diag::Number("MW2_DEBUG_ONLINE_WAIT_MS", 1000));
        const auto grace = std::chrono::milliseconds(wanted > 0 ? int64_t(std::min(wanted, 10000.0)) : 0);
        const Wait waited = WaitForStart(*start, [] { return ServerLookup().Found(); }, grace, kHandshakeWorst);
        const double at = SinceBegan();
        const bool up = start->state() == BackgroundStart::State::Up;
        switch (waited)
        {
        case Wait::Off:
            break;
        case Wait::InGrace:
            if (!up) LOGW("online: the first try of the network service ended without one %.1f s into the run; the title starts offline", at);
            break;
        case Wait::InHandshake:
            if (up)
                LOGI("online: the server's name was found inside the first second and the handshake ended %.1f s into the run: the title waited for it", at);
            else
                LOGW("online: the handshake with the server ended without a service %.1f s into the run; the title starts offline", at);
            break;
        case Wait::NoAnswer:
            LOGW("online: the server's name has not been found %.1f s into the run; the title starts offline and the service is tried again beside it", at);
            break;
        case Wait::Overran:
            LOGW("online: the handshake with the server has not ended %.1f s into the run; the title starts offline and it goes on beside the title", at);
            break;
        }
    }
    const bool without = start && start->state() != BackgroundStart::State::Up;
    g_withoutService.store(without, std::memory_order_release);
    // What Live() says is settled here, for the run.
    g_live.Settle(LiveNow());
    if (without)
        LOGW("online: Xbox LIVE is not carried in this run, whenever the network service comes up: it needs the game started again; "
             "System Link over the relay and the relay's lists come with the service");
    // From here a service that comes up is news to the title (Publish).
    g_titleStarted.store(true);
}

void online::Stop()
{
    std::lock_guard lock(g_publishLock);
    g_stopping = true;
    if (g_beside) g_beside->Stop();
}

const online::StartInputs& online::Inputs()
{
    static const StartInputs inputs = [] {
        StartInputs in;
        if (const char* value = env::Text("MW2_SERVER")) in.server = value;
        if (const char* value = env::Text("MW2_SERVER_PASSWORD")) in.password = value;
        if (const char* value = diag::Text("MW2_DEBUG_DNS")) in.dns = value;
        if (const char* value = env::Text("MW2_NAME")) in.name = value;
        if (const char* value = env::Text("MW2_LAN_JOIN")) in.lanJoin = value;
        in.lanAccept = env::Flag("MW2_LAN_ACCEPT");
        const signin::Player first = signin::First();
        in.profile = first.id;
        in.profileName = first.name;
        if (Chosen()->make)
        {
            // Which copy of the save folder this is, is settled here and kept
            // for the run, whether the service is up or not: the player the
            // title sees is the same before the service comes up and after, and
            // a second copy of the folder is a second player from its first
            // moment (copy_lock.h).
            auto lock = std::make_shared<CopyLock>(kernel::SaveRoot());
            in.copy = lock->Number();
            in.held = lock;
        }
        in.account = in.profile + in.copy;
        return in;
    }();
    return inputs;
}

uint64_t online::Account() { return Inputs().account; }

online::Service* online::Get()
{
    Begin();
    return Started();
}

online::Service* online::Started() { return g_started.load(std::memory_order_acquire); }

const char* online::Name()
{
    Begin();
    return g_name.load(std::memory_order_relaxed);
}

online::Progress online::Status()
{
    Begin();
    return g_progress.load(std::memory_order_acquire);
}

// MW3's multiplayer is signed in to Live on a relay ("server"), where its
// Xbox LIVE menu finds the playlists and other players' games, and its
// DemonWare lobby is answered here (demonware.h). On lan it is not, unless
// asked (MW2_LIVE=1): its players meet in System Link, which either service
// carries to everyone it reaches. MW2_LIVE=0 keeps it signed out on a relay.
// Advanced Warfare's multiplayer is signed in on the same terms: its logon
// to the publisher's servers and its matchmaking are answered there too.
// So is Black Ops III, both its executables: Play Online's title storage,
// logon, statistics, playlists and matchmaking are answered there
// (demonware.cpp), and Play Local in its menu still leads to Find LAN Game.
namespace
{
    // What Live() says now: the service carries Xbox LIVE lobbies for this title
    // and the player is signed in to it. Live() asks this once, when the title
    // starts (Settle).
    bool LiveNow()
    {
        auto* service = online::Get();
        if (!service) return false;
#if defined(MW3_TITLE_MP) || defined(AW_TITLE_MP) || defined(BO3_TITLE)
        static const bool asked = env::Text("MW2_LIVE") != nullptr, forced = env::Flag("MW2_LIVE");
        const char* name = g_name.load(std::memory_order_relaxed);
        const bool wanted = asked ? forced : name && std::strcmp(name, "server") == 0;
        if (!wanted) return false;
#endif
        return service->Lobbies();
    }
}

bool online::Live()
{
    // Asked once and kept for the run (arrival.h): with the relay server the
    // service may come up after the title has started, and the sign-in, the
    // online player ids and the stats file they select must not change under a
    // title that is running. Before the title starts (Settle) it is what it is.
    return g_live.Get([] { return LiveNow(); }, LiveMayArriveLate());
}

bool online::StartedWithoutService() { return g_withoutService.load(std::memory_order_acquire); }

std::string online::WhyNotLive()
{
    if (Live()) return {};
    if (Get())
    {
        // The service is up and the player is not on Xbox LIVE: the title
        // started without the network service and it came back (Live was
        // settled then), or this network does not carry Live for this title.
        if (StartedWithoutService() && LiveNow())
            return "The network is back, but this run\n"
                   "started without it: Xbox LIVE needs the\n"
                   "game started again. SYSTEM LINK works\n"
                   "over the network now.";
        return "Xbox LIVE is not carried for this game on\n"
               "this network. Other players are found\n"
               "under SYSTEM LINK (FIND LAN GAME).";
    }
    switch (Status())
    {
    case Progress::Starting:
        return "The network is not up yet: the server has\n"
               "not answered, so this run is offline.\n"
               "SYSTEM LINK works when it answers; Xbox\n"
               "LIVE needs the game started again.";
    case Progress::Failed:
        return "The network did not start, so this run is\n"
               "offline. Check the connection and the\n"
               "server's address, then start the game again.";
    default:
        break;
    }
    return "This run has no network, so it cannot go\n"
           "online. Multiplayer, and the Zombies and\n"
           "co-op of World at War and Black Ops: choose\n"
           "NETWORK > SERVER in the launcher (Settings >\n"
           "Network > Online on Android) and start again.\n"
           "Other campaigns' co-op is not online yet.";
}

uint32_t online::TitleId() { return T_TITLE_ID; }

uint32_t online::NetworkVersion() { return (uint32_t(version::Network()) << 16) | T_PROTOCOL_LOW; }

bool online::Trace()
{
    static const bool trace = env::Flag("MW2_TRACE_NET");
    return trace;
}

// What the System Link menu runs when the player opens it, before its server
// list types the host's connect line. Connect loads the player's stats if they
// are not loaded, but only once it is connecting, which the title refuses.
//
// A player signed in to Live has the Live stats loaded from the start, and the
// title asks such a player which stats to play system link with. The answer
// here is the Live ones: they are there already, and the rank is then the same
// in a private match and in system link.
namespace
{
    constexpr const char* kSystemLinkMenu[] = {
        "xblive_rankedmatch 0", "xblive_privatematch 0", "exec default_systemlink.cfg",
        "exec default_720p.cfg", "exec dvar_defaults.cfg", "xrequiresignin",
    };
    constexpr const char* kUseLiveStats = "set useonlinestats 1";

    // Whether a line a service hands over is the one a host advertises
    // (kernel's AdvertiseHosted): "connect", the XNADDR, key and session id in
    // hex, the two slot counts, the nonce in hex, a space between each and
    // nothing else. The line goes to the title's console, which runs whatever
    // follows a ';' or a newline as a command of its own, and on Steam it is
    // lobby data the lobby's owner wrote: anything of another shape is refused.
    bool IsConnectLine(const std::string& line)
    {
        // hex digits wanted per token; 0 is a decimal number of up to ten digits
        constexpr size_t kTokens[] = { 72, 32, 16, 0, 0, 16 };
        constexpr char kCommand[] = "connect";
        if (line.compare(0, sizeof kCommand - 1, kCommand) != 0) return false;
        size_t at = sizeof kCommand - 1;
        for (const size_t hex : kTokens)
        {
            if (at >= line.size() || line[at++] != ' ') return false;
            size_t digits = 0;
            for (; at < line.size() && line[at] != ' '; at++, digits++)
            {
                const char c = line[at];
                const bool decimal = c >= '0' && c <= '9';
                if (!decimal && !(hex && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))) return false;
            }
            if (hex ? digits != hex : (digits < 1 || digits > 10)) return false;
        }
        return at == line.size();
    }
}

void online::Frame()
{
    auto* service = Get();
    if (!service) return;
    kernel::FinishSearches();
    kernel::AnswerQos();
    if (Trace())
    {
        // That the title's main thread still runs, as when the app is behind
        // another, and who is heard.
        static auto said = std::chrono::steady_clock::time_point{};
        static uint64_t frames = 0;
        frames++;
        if (const auto now = std::chrono::steady_clock::now(); now - said >= std::chrono::seconds(5))
        {
            said = now;
            LOGI("net-trace: alive, frame %llu, %zu players heard", static_cast<unsigned long long>(frames),
                 service->PeerCount());
        }
    }
    Invite invite;
    if (service->NextInvite(invite))
    {
        LOGI("online: joining a friend's Xbox LIVE %s", invite.fromInvite ? "invitation" : "session");
        kernel::AcceptInvite(invite.inviter, invite.session, invite.fromInvite);
    }
    std::string connect;
    if (!service->NextJoin(connect)) return;
    if (!IsConnectLine(connect))
    {
        LOGW("online: a friend's game was advertised with a line that is not a connect command; not joining it");
        return;
    }
    LOGI("online: joining a friend's game");
    if (Live()) console::RunNow(kUseLiveStats);
    for (const char* command : kSystemLinkMenu) console::RunNow(command);
    console::RunNow(connect.c_str());
}
