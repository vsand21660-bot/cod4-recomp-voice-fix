#pragma once
// The online service the title's network calls are served by: who the player
// is, and how datagrams reach other players.
//
// Nothing here is Xbox-shaped. The kernel side (kernel/net.cpp, kernel/xam.cpp)
// keeps everything the console's API is made of -- XNADDRs, session keys, the
// title's sockets and ports -- and asks this only for what a service does. A
// peer is a 64-bit id the backend chooses (an address, a SteamID, an account
// number); the kernel never looks inside it.
//
// Every build has every backend, and the player chooses one as the game starts
// (MW2_NETWORK, the launcher's NETWORK): none, the default, lan, server or
// steam, which is lan when Steam is not running. MW3's multiplayer has none,
// lan and server. A backend is a function that
// makes it, listed in service.cpp. With none, there is no service, and the
// title keeps its offline system link on this machine.
//
// The server's start needs a network that may not answer, so it runs beside
// the title (StartBeside, lookup.h, background_start.h) and is tried again until
// it works: Get() never waits for it, says null until it is up, and the kernel
// tells the title when it comes (kernel::OnlineArrived). lan and steam start
// where they always did, since neither waits on a name.
#include <optional>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace online
{
    struct Datagram
    {
        uint64_t from = 0;
        uint16_t fromPort = 0, toPort = 0;   // the title's own port numbers
        std::vector<uint8_t> bytes;
    };

    // A session a friend can join, opaque to the service: the console's
    // XSESSION_INFO (session id, host address, key), 60 bytes, plus the
    // slots and nonce the title's `connect` line carries beside them.
    constexpr size_t kSessionInfoSize = 60;
    struct Joinable
    {
        uint8_t session[kSessionInfoSize]{};
        uint8_t publicSlots = 0, privateSlots = 0;
        uint8_t nonce[8]{};
    };

    struct Invite
    {
        uint64_t inviter = 0;   // the host's Account()
        uint8_t session[kSessionInfoSize]{};
        bool fromInvite = false;   // an invitation, not the player choosing to join
    };

    // A session listed for matchmaking. Its numbers are the title's contexts and
    // properties, which a search compares; the service compares them without
    // knowing what they mean.
    struct SessionNumber
    {
        uint32_t id = 0, value = 0;
    };
    struct SessionListing
    {
        uint8_t session[kSessionInfoSize]{};
        uint32_t openPublic = 0, openPrivate = 0, filledPublic = 0, filledPrivate = 0;
        std::vector<SessionNumber> numbers;
    };
    struct SessionWant
    {
        uint32_t id = 0, value = 0;
        bool atLeast = false;   // no less than `value`, not equal to it
    };
    struct SessionSearch
    {
        uint32_t room = 0;      // open public slots a session must have
        uint32_t most = 0;
        std::vector<SessionWant> wants;
    };
    struct SessionFound
    {
        uint64_t host = 0;      // the service's id for the player listing it
        uint8_t session[kSessionInfoSize]{};
        uint32_t openPublic = 0, openPrivate = 0, filledPublic = 0, filledPrivate = 0;
        uint32_t lag = 0;       // the round trip between the two players, in ms
    };

    // A friend running this game, as the friends screen shows them.
    struct Friend
    {
        uint64_t id = 0;
        std::string name;
        bool withYou = false;          // already in this player's party or game
        std::string elsewhere;         // why they cannot join: "On another release"; empty if they can
        std::vector<uint8_t> avatar;   // RGBA, avatarSide pixels square; may be empty
        uint32_t avatarSide = 0;
    };
    struct FriendList
    {
        uint64_t version = 0;          // 0: not built yet
        std::vector<Friend> playing;   // by name
        int online = 0, offline = 0;   // the other friends, not running it
        bool strangers = false;        // not friends of an account: whoever the service hears, with no others to count
    };

    class Service
    {
    public:
        virtual ~Service() = default;

        // Logs in. False leaves the title offline, as if no backend were built.
        // The server's takes a name lookup and a handshake and runs on a thread
        // of its own (service.cpp): Start is called once on a service, and what
        // is called on it before it has returned true is nothing but Cancel.
        virtual bool Start() = 0;
        // From any thread: a Start that is waiting on the network ends now and
        // says no. For a start that is going away.
        virtual void Cancel() {}
        // After a Start that said no: whether the network coming back could
        // make it say yes (a name that did not answer, a server that did not
        // reply), against what the player has to change (no server set, a
        // password refused). Decides whether the start is tried again.
        virtual bool Retry() { return false; }

        // Where other players reach this one: unique among everyone it can
        // reach, and stable for the run.
        virtual uint64_t LocalId() = 0;
        // Who the player is, the same every run: the title keeps the player's
        // multiplayer rank and settings under it. The profile at the first
        // controller (signin.h), and unique among everyone in a match.
        virtual uint64_t Account() = 0;
        // The name the service has for the player, or empty: he then goes by
        // his profile's.
        // The title shows the first 15 characters.
        virtual std::string LocalName() = 0;

        // Unreliable and unordered, like the UDP the title thinks it has. Ports
        // are the title's: a datagram sent to port 1000 is received on 1000.
        virtual bool Send(uint64_t peer, uint16_t fromPort, uint16_t toPort,
                          const void* bytes, size_t size) = 0;
        // To everyone who could join this player's games: the title finds
        // system-link games by broadcasting for them. Never to this player.
        virtual bool Broadcast(uint16_t fromPort, uint16_t toPort,
                               const void* bytes, size_t size) = 0;
        // The next datagram that arrived for `port`, without waiting.
        virtual bool Receive(uint16_t port, Datagram& out) = 0;

        // Optional: invitations. A service that can bring a friend to this
        // player's game is told how to join it -- the console line the title's
        // own server browser types, or "" when there is nothing to join -- and
        // hands such a line back when this player accepts an invitation.
        virtual void Advertise(const std::string& connect) { (void)connect; }
        virtual bool NextJoin(std::string& connect) { (void)connect; return false; }
        // Diagnostics for the app: how many other copies this one hears on
        // the network right now. Zero while hosting alone is expected; zero
        // with a friend hosting beside it means discovery is not arriving.
        virtual size_t PeerCount() { return 0; }
        // How many of them come before this copy in an order every copy
        // agrees on (their ids): what breaks a tie between copies that do
        // the same thing at the same moment.
        virtual size_t PeersBefore() { return 0; }
        // Joinable peers for a picker UI, a line each: the peer's id in
        // hexadecimal, a tab, the name. A name is the player's to choose, so
        // two peers may have the same one; the id tells them apart.
        virtual std::string JoinablePeers() { return {}; }
        // Join a heard peer by its id (an explicit tap, so no accept flag is
        // needed): system-link sessions through the `connect` line, Live ones
        // through the invitation path. False when no such peer is heard.
        virtual bool JoinPeer(uint64_t id) { (void)id; return false; }

        // Optional: who can be invited, for the friends screen (friends.h):
        // an account's friends, or the players heard where there is no
        // account. False when the service has none. The list is copied into
        // `list` only when its version is not the one `list` holds; asking
        // keeps it fresh for a while, and a service builds it off the
        // caller's thread.
        virtual bool Friends(FriendList& list) { (void)list; return false; }
        // Invites one of them to this player's party or game.
        virtual bool InviteFriend(uint64_t id) { (void)id; return false; }

        // Optional: Xbox LIVE parties and private matches. A service that says
        // yes here has the player signed in to Live, which opens the title's
        // Xbox LIVE menu; one that says no leaves it refusing, as offline.
        virtual bool Lobbies() { return false; }
        // What a friend joins to be in this player's party or lobby: a session
        // the kernel describes in bytes the service only stores and hands back.
        // Null when there is nothing to join.
        virtual void SetJoinable(const Joinable* joinable) { (void)joinable; }
        // The party this player is in has moved to that player.
        virtual void HostMoved(uint64_t peer) { (void)peer; }
        // The next invitation this player accepted, or friend they chose to
        // join, without waiting. Polled once a frame on the title's main thread.
        virtual bool NextInvite(Invite& out) { (void)out; return false; }

        // Optional: matchmaking. Without it a search finds nothing, and the
        // title lists a lobby nobody will see and waits in it.
        virtual bool Matchmaking() { return false; }
        // What this player lists now; null when nothing.
        virtual void List(const SessionListing* listing) { (void)listing; }
        // Whether this player is in a Find Game game: its players reach each other
        // as well as their host, and any can be the next host.
        virtual void InGame(bool playing) { (void)playing; }
        // Starts a search, and gives what the results are asked by.
        virtual uint32_t Search(const SessionSearch& search) { (void)search; return 0; }
        // Its results once it has finished, without waiting. A search that
        // gets no answer finishes empty, as one that found nothing.
        virtual bool SearchResults(uint32_t search, std::vector<SessionFound>& out)
        {
            (void)search; (void)out;
            return false;
        }

        // Optional: a file of the title's the service holds for everyone, so
        // that all its players have the same bytes.
        virtual bool TitleFile(const std::string& name, std::vector<uint8_t>& out)
        {
            (void)name; (void)out;
            return false;
        }
    };

    // One per backend, in its file.
    std::unique_ptr<Service> MakeSteam();
    std::unique_ptr<Service> MakeLan();
    std::unique_ptr<Service> MakeServer();

    // Before any thread exists, with steam chosen. A Steam the Flatpak runs is
    // in a process namespace of its own, and tells its clients apart by process
    // id, so a client outside it has its connection dropped mid-call. With such a Steam
    // running, this process joins its namespaces and a child goes on as the
    // game (true); the parent waits for it and returns false with its exit
    // status. True and nothing done everywhere else.
    bool EnterServiceNamespace(int& exitCode);
    bool EnterSteamNamespace(int& exitCode);   // steam.cpp's

    // What the network has come to, for the screens and notices that say so.
    enum class Progress
    {
        None,       // no network is chosen
        Starting,   // chosen and not up yet: the relay server is looked up and asked to join beside the title
        Up,         // the service is there: Get() is not null
        Failed,     // chosen, and it will not start in this run
    };

    // Starts the chosen network: once, by whichever call comes first (Get() is
    // one). Steam and lan start in it, before it returns, as they always did.
    // A relay server does not: its name lookup and its handshake can take any
    // time the network takes (40 to 57 seconds for one lookup on a phone with
    // a dead Wi-Fi), so they run on a thread of their own, tried again every
    // few seconds to a minute while the network stays away, and Begin returns
    // at once. The title is offline until it is up, and is told when it is
    // (kernel::OnlineArrived).
    void Begin();
    // Begin for the relay server alone, for the start of the process, once the
    // working directory is settled: what its start reads from the process
    // (Inputs) is read here, on this thread, and its lookup then runs beside
    // the executable being read and the renderer coming up. Steam and lan
    // start where they always did.
    void StartBeside();
    // Before the title's own code runs: waits for a start that is still going
    // on -- for the first second of it (MW2_DEBUG_ONLINE_WAIT_MS, 0 for none,
    // 10 s at most) and, when the server's name has been found by then, for
    // the end of its first try, which is at most 11 s of the handshake's own (a
    // Welcome within 5 s, the playlists within 5 s, a second of margin). A name
    // that has not been found -- a dead resolver -- holds the title for that
    // first second and no longer. A start still out goes on beside the title,
    // which starts offline. Settles what the title is to see for the whole run:
    // Live() and the player's number. Returns at once with nothing starting.
    void Settle();
    // The run is ending: no more tries, and a start that is waiting on the
    // network ends. Does not wait for a lookup that is out.
    void Stop();

    // The service, once it is up: null when there is none, none could start,
    // or it has not yet. Never waits for the network (Begin).
    Service* Get();
    // The same without starting anything: for a caller that is not the
    // title's (the app's thread).
    Service* Started();
    // Its backend's name, "steam", "lan" or "server"; null while there is no
    // service.
    const char* Name();
    // Where the start has got to.
    Progress Status();

    // Once a frame on the title's main thread: types an accepted invitation's
    // console line, or hands an accepted Live invitation to the title.
    void Frame();

    // The service can carry Xbox LIVE lobbies, and the player is signed in to
    // it. Asked once, when the title starts (Settle), and kept for the run: a
    // service that comes up later brings System Link over the relay, the link
    // and the relay's lists, and Xbox LIVE waits for the next start, because the
    // sign-in, the online player ids and the stats file they select must not
    // change under a title that is running (LiveMayArriveLate).
    bool Live();
    // Whether a title may be told that Xbox LIVE came up while it runs. False
    // for every title, until a phone run has shown that it takes a sign-in
    // changing under it (arrival.h).
    constexpr bool LiveMayArriveLate() { return false; }
    // True when the title started without the relay server it was still
    // waiting for: Xbox LIVE is not carried in this run, whatever the network
    // does now.
    bool StartedWithoutService();
    // Why the player is not on Xbox LIVE, in lines for the player; empty when
    // he is. Said when the title asks the first controller to sign in to it
    // (signin.h): a mode that cannot go online in this run, a network that is
    // not up yet, or one that came back after the game started.
    std::string WhyNotLive();

    // What the relay server's start and the player's number read from the
    // process: the environment, the saves folder and the profile there. Taken
    // once, on the first call, which the start of the run makes on its main
    // thread (StartBeside, Settle) after the working directory is settled and
    // before another thread can call setenv (Android's GPU start does), and
    // handed to the thread the start runs on, which reads nothing of the
    // process itself.
    struct StartInputs
    {
        std::string server, password, dns;         // MW2_SERVER, MW2_SERVER_PASSWORD, MW2_DEBUG_DNS
        std::optional<std::string> name, lanJoin;  // MW2_NAME, MW2_LAN_JOIN
        bool lanAccept = false;                    // MW2_LAN_ACCEPT
        uint64_t profile = 0;                      // the profile at the first controller (signin.h), 48 bits
        std::string profileName;
        uint32_t copy = 0;                         // which running copy of the save folder this is (copy_lock.h): 0 for the only one
        uint64_t account = 0;                      // profile + copy: the player as the title knows him
        std::shared_ptr<void> held;                // the copy's lock, held for the run
    };
    const StartInputs& Inputs();
    // The player's account number (48 bits): the same before the service is up
    // and after, and the same for the whole run.
    uint64_t Account();

    // What copies must share to meet: the disc's title id, and the title's
    // protocol number, the release in its high half (network_version.cpp).
    uint32_t TitleId();
    uint32_t NetworkVersion();

    // MW2_TRACE_NET=1: the log says what the title asks of its sessions and
    // sockets, and what the service does with each datagram ("net-trace:").
    // In every build, unlike MW2_TRACE_ONLINE.
    bool Trace();
}
