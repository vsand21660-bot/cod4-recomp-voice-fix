// The relay server's transport (runtime/online/server.cpp) against a relay of
// the test's own on the loopback and a resolver the test controls: what its Open
// does when the name of the server answers at once, answers late, says no, or
// does not come back, and when the relay does not answer, refuses, or is far
// away; and what the title's start does with it (background_start.h).
//
//   * the name answers at once and the relay welcomes the copy: Open says yes,
//     the copy's id is the one the relay gave, and it says Bye when it goes;
//   * the name answers late: Open waits for it, on the thread it is called on
//     (the start's, service.cpp), and then goes on to the handshake;
//   * the name fails: Open says no, and Retry says the network may be what was
//     wrong; the relay is never spoken to;
//   * the name does not come back: Cancel ends Open at once, the lookup stays
//     where it is, and the relay is never spoken to;
//   * the relay refuses the copy: Open says no, and Retry says that no waiting
//     helps; the relay says nothing: Cancel ends the wait for it;
//   * a relay 400 ms away that loses the first Hello: the name is found inside
//     the first second, the handshake takes longer, and the title's wait
//     (WaitForStart) covers it, so the start is up when the title would start:
//     the normal path, not the late one;
//   * with `exit` as its argument: the process ends while the start waits for a
//     Welcome that does not come, the way a game that hands over to its launcher
//     or ends at a bug check does, with the start's owner a static. Run under
//     the address sanitizer it shows that the cancelling that ends the start
//     does not touch what the process has already destroyed.
//
// Synthetic only: the relay here speaks just enough of relay/protocol.h.
#include "online/background_start.h"
#include "online/lookup.h"
#include "online/service.h"
#include "online/transport.h"
#include "online/udp.h"
#include "relay/protocol.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// What server.cpp asks of the service it is part of.
uint32_t online::TitleId() { return 0x415608CB; }
uint32_t online::NetworkVersion() { return 0x00010001; }
std::unique_ptr<online::Service> online::MakePlayers(std::unique_ptr<online::Transport>) { return nullptr; }
// What the start reads from the process (service.h): the server's name and nothing
// else here. Read each time, so that a case can name its own relay.
const online::StartInputs& online::Inputs()
{
    static thread_local online::StartInputs inputs;
    inputs = online::StartInputs{};
    if (const char* server = std::getenv("MW2_SERVER")) inputs.server = server;
    return inputs;
}

namespace
{
    using Clock = std::chrono::steady_clock;
    using std::chrono::milliseconds;

    int g_failures = 0;
    int g_checks = 0;

    void Check(bool ok, const std::string& what)
    {
        g_checks++;
        if (ok) return;
        g_failures++;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }

    double Since(Clock::time_point from) { return std::chrono::duration<double, std::milli>(Clock::now() - from).count(); }

    bool Eventually(const std::function<bool()>& what, int limitMs = 5000)
    {
        for (int waited = 0; waited < limitMs; waited += 5)
        {
            if (what()) return true;
            std::this_thread::sleep_for(milliseconds(5));
        }
        return what();
    }

    // A relay on the loopback: Hello is challenged and then welcomed (or refused,
    // or not answered), files are none, pings are answered. `delayMs`: every
    // answer leaves that long after the question came, as from a relay far away.
    // `dropHellos`: that many Hellos are lost before one is answered.
    class Relay
    {
    public:
        enum class Mode { Welcomes, Refuses, Silent };

        explicit Relay(Mode mode, int delayMs = 0, int dropHellos = 0) : mode_(mode), delay_(delayMs), drop_(dropHellos)
        {
            socket_ = ::socket(AF_INET, SOCK_DGRAM, 0);
            sockaddr_in at{};
            at.sin_family = AF_INET;
            at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            at.sin_port = 0;
            ::bind(socket_, reinterpret_cast<sockaddr*>(&at), sizeof at);
            socklen_t size = sizeof at;
            ::getsockname(socket_, reinterpret_cast<sockaddr*>(&at), &size);
            port_ = ntohs(at.sin_port);
            udp::MakeNonBlocking(socket_);
            thread_ = std::thread([this] { Run(); });
        }
        ~Relay()
        {
            stop_ = true;
            thread_.join();
            udp::CloseSocket(socket_);
        }

        uint16_t port() const { return port_; }
        std::atomic<int> hellos{ 0 }, welcomes{ 0 }, byes{ 0 };
        static constexpr uint64_t kId = 0x00001234567890ABull;

    private:
        struct Pending
        {
            Clock::time_point at;
            sockaddr_in to;
            std::vector<uint8_t> bytes;
        };

        void Run()
        {
            std::vector<uint8_t> packet(2048);
            while (!stop_)
            {
                Flush();
                sockaddr_in from{};
                const long got = udp::ReceiveDatagram(socket_, packet.data(), packet.size(), from);
                if (got < long(sizeof(relay::Header)))
                {
                    std::this_thread::sleep_for(milliseconds(1));
                    continue;
                }
                relay::Header header;
                std::memcpy(&header, packet.data(), sizeof header);
                if (relay::Big32(header.magic) != relay::MAGIC) continue;
                switch (header.kind)
                {
                case relay::Kind_Hello:
                    hellos++;
                    if (mode_ == Mode::Silent) break;
                    if (dropped_ < drop_)
                    {
                        dropped_++;
                        break;
                    }
                    if (mode_ == Mode::Refuses)
                    {
                        Say(from, relay::Kind_Refused, 0, 0, "wrong password");
                        break;
                    }
                    if (relay::Big64(header.token) != kToken) Say(from, relay::Kind_Challenge, 0, kToken, nullptr);
                    else
                    {
                        welcomes++;
                        Say(from, relay::Kind_Welcome, kId, 0, nullptr);
                    }
                    break;
                case relay::Kind_FileAsk:
                    if (mode_ == Mode::Welcomes) SayFile(from);
                    break;
                case relay::Kind_Ping:
                    if (mode_ == Mode::Welcomes) Say(from, relay::Kind_Pong, relay::Big64(header.peer), 0, nullptr);
                    break;
                case relay::Kind_Bye:
                    byes++;
                    break;
                default:
                    break;
                }
            }
        }

        // What was said with a delay and is due.
        void Flush()
        {
            for (auto it = pending_.begin(); it != pending_.end();)
            {
                if (it->at <= Clock::now())
                {
                    udp::SendDatagram(socket_, it->bytes.data(), it->bytes.size(), it->to);
                    it = pending_.erase(it);
                }
                else
                    ++it;
            }
        }

        void Send(const sockaddr_in& to, std::vector<uint8_t> out)
        {
            if (delay_ <= 0)
                udp::SendDatagram(socket_, out.data(), out.size(), to);
            else
                pending_.push_back({ Clock::now() + milliseconds(delay_), to, std::move(out) });
        }

        void Say(const sockaddr_in& to, relay::Kind kind, uint64_t peer, uint64_t token, const char* text)
        {
            std::vector<uint8_t> out(sizeof(relay::Header) + (text ? std::strlen(text) : 0));
            const relay::Header header{ relay::Big32(relay::MAGIC), kind, {}, relay::Big64(peer), relay::Big64(token) };
            std::memcpy(out.data(), &header, sizeof header);
            if (text) std::memcpy(out.data() + sizeof header, text, std::strlen(text));
            Send(to, std::move(out));
        }

        // "No playlists": the copy then offers its release's own.
        void SayFile(const sockaddr_in& to)
        {
            std::vector<uint8_t> out(sizeof(relay::Header) + sizeof(relay::FileChunk));
            const relay::Header header{ relay::Big32(relay::MAGIC), relay::Kind_FileChunk, {}, 0, 0 };
            const relay::FileChunk chunk{ 0, 0 };
            std::memcpy(out.data(), &header, sizeof header);
            std::memcpy(out.data() + sizeof header, &chunk, sizeof chunk);
            Send(to, std::move(out));
        }

        static constexpr uint64_t kToken = 0x1122334455667788ull;
        const Mode mode_;
        const int delay_, drop_;
        int dropped_ = 0;
        std::vector<Pending> pending_;
        udp::Socket socket_ = udp::kNoSocket;
        uint16_t port_ = 0;
        std::atomic<bool> stop_{ false };
        std::thread thread_;
    };

    void SetServer(uint16_t port)
    {
        const std::string value = "relay.test:" + std::to_string(port);
#ifdef _WIN32
        _putenv_s("MW2_SERVER", value.c_str());
#else
        setenv("MW2_SERVER", value.c_str(), 1);
#endif
    }

    // The resolver: the name leads to the relay on the loopback, after `delayMs`,
    // or never (`hold`), or not at all (`fail`).
    struct Name
    {
        std::atomic<bool> hold{ false }, fail{ false };
        std::atomic<int> delayMs{ 0 }, calls{ 0 }, returned{ 0 };
        uint16_t port = 0;
    };
    void UseName(const std::shared_ptr<Name>& name)
    {
        online::ServerLookup().Replace([name](const std::string&, const std::string&, sockaddr_in& out) {
            name->calls++;
            while (name->hold) std::this_thread::sleep_for(milliseconds(2));
            if (name->delayMs) std::this_thread::sleep_for(milliseconds(name->delayMs.load()));
            const bool ok = !name->fail;
            if (ok)
            {
                out = {};
                out.sin_family = AF_INET;
                out.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
                out.sin_port = htons(name->port);
            }
            name->returned++;
            return ok;
        });
    }

    void WelcomedAtOnce()
    {
        Relay relay(Relay::Mode::Welcomes);
        auto name = std::make_shared<Name>();
        name->port = relay.port();
        UseName(name);
        SetServer(relay.port());
        auto transport = online::MakeServerTransport();
        const auto begun = Clock::now();
        const bool open = transport->Open();
        Check(open, "a name that answers and a relay that welcomes: Open says yes");
        Check(Since(begun) < 3000, "...at once (" + std::to_string(Since(begun)) + " ms)");
        Check(transport->LocalId() == Relay::kId, "...and the copy's id is the one the relay gave");
        Check(std::strcmp(transport->Name(), "server") == 0, "...it is the server transport");
        transport.reset();
        Check(Eventually([&] { return relay.byes == 1; }), "the copy says Bye when it goes");
    }

    void NameAnswersLate()
    {
        Relay relay(Relay::Mode::Welcomes);
        auto name = std::make_shared<Name>();
        name->port = relay.port();
        name->delayMs = 300;
        UseName(name);
        SetServer(relay.port());
        auto transport = online::MakeServerTransport();
        const auto begun = Clock::now();
        const bool open = transport->Open();
        const double took = Since(begun);
        Check(open, "a name that answers 300 ms late: Open waits for it, and says yes");
        Check(took >= 280 && took < 5000, "...after the lookup, not before it (" + std::to_string(took) + " ms)");
        Check(name->calls == 1, "...one lookup");
        Check(relay.welcomes == 1, "...and the relay welcomed the copy once");
    }

    void NameFails()
    {
        Relay relay(Relay::Mode::Welcomes);
        auto name = std::make_shared<Name>();
        name->port = relay.port();
        name->fail = true;
        UseName(name);
        SetServer(relay.port());
        auto transport = online::MakeServerTransport();
        Check(!transport->Open(), "a name that does not exist: Open says no");
        Check(transport->Retry(), "...and Retry says the network may be what was wrong");
        std::this_thread::sleep_for(milliseconds(100));
        Check(relay.hellos == 0, "...and the relay was never spoken to");
    }

    void NameDoesNotComeBackAndTheStartIsCancelled()
    {
        Relay relay(Relay::Mode::Welcomes);
        auto name = std::make_shared<Name>();
        name->port = relay.port();
        name->hold = true;
        UseName(name);
        SetServer(relay.port());
        auto transport = online::MakeServerTransport();
        std::atomic<bool> back{ false };
        std::atomic<bool> opened{ true };
        const auto begun = Clock::now();
        std::thread opening([&] {
            opened = transport->Open();
            back = true;
        });
        std::this_thread::sleep_for(milliseconds(200));
        Check(!back, "a name that does not come back: Open is waiting for it");
        Check(name->calls == 1, "...one lookup is out");
        Check(!online::ServerLookup().Found(), "...and no name has been found");
        transport->Cancel();
        Check(Eventually([&] { return back.load(); }, 3000), "Cancel ends Open at once");
        const double took = Since(begun);
        opening.join();
        Check(!opened, "...with no");
        Check(took < 3000, "...in a moment, not at the lookup's 15 s (" + std::to_string(took) + " ms)");
        Check(relay.hellos == 0, "...and the relay was never spoken to");
        Check(name->returned == 0, "the lookup itself is still out: nothing waits for a resolver");
        transport.reset();
        name->hold = false;
        Check(Eventually([&] { return name->returned == 1; }), "released, it comes back and ends");
    }

    void RelayRefuses()
    {
        Relay relay(Relay::Mode::Refuses);
        auto name = std::make_shared<Name>();
        name->port = relay.port();
        UseName(name);
        SetServer(relay.port());
        auto transport = online::MakeServerTransport();
        Check(!transport->Open(), "a relay that refuses the copy: Open says no");
        Check(!transport->Retry(), "...and Retry says that waiting does not help");
    }

    void RelayIsSilentAndTheStartIsCancelled()
    {
        Relay relay(Relay::Mode::Silent);
        auto name = std::make_shared<Name>();
        name->port = relay.port();
        UseName(name);
        SetServer(relay.port());
        auto transport = online::MakeServerTransport();
        std::atomic<bool> back{ false };
        std::atomic<bool> opened{ true };
        const auto begun = Clock::now();
        std::thread opening([&] {
            opened = transport->Open();
            back = true;
        });
        Check(Eventually([&] { return relay.hellos >= 1; }), "a relay that says nothing: the copy says Hello");
        Check(!back, "...and waits for an answer");
        transport->Cancel();
        Check(Eventually([&] { return back.load(); }, 3000), "Cancel ends the wait for the relay at once");
        opening.join();
        Check(!opened, "...with no");
        Check(Since(begun) < 4000, "...well inside the five seconds it waits for a relay (" + std::to_string(Since(begun)) + " ms)");
    }

    // What the start made of itself, kept by the test: the transport the try opened.
    struct Made
    {
        std::mutex lock;
        std::unique_ptr<online::Transport> transport;
    };

    online::BackgroundStart::Try OpenTheServer(std::shared_ptr<Made> made)
    {
        return [made](const std::atomic<bool>& stop, milliseconds) {
            auto transport = online::MakeServerTransport();
            if (!transport->Open()) return online::Attempt::Later;
            std::lock_guard guard(made->lock);
            if (!stop) made->transport = std::move(transport);
            return online::Attempt::Up;
        };
    }

    // A relay 400 ms away (every answer leaves 400 ms after its question) that
    // loses the first Hello: the second goes 500 ms later (kHelloEvery), the
    // Welcome comes 400 ms after the second, two round trips in all, and the
    // playlists' question one more: well past the first second, with the name
    // found long before it. The title's wait has to cover that, or a network
    // that works and is distant is a title that starts without it.
    void ADistantRelayEndsOnTheNormalPath()
    {
        Relay relay(Relay::Mode::Welcomes, 400, 1);
        auto name = std::make_shared<Name>();
        name->port = relay.port();
        UseName(name);
        SetServer(relay.port());
        auto made = std::make_shared<Made>();
        const auto begun = Clock::now();
        online::BackgroundStart start(OpenTheServer(made));
        const online::Wait waited = online::WaitForStart(start, [] { return online::ServerLookup().Found(); }, milliseconds(1000),
                                                         milliseconds(11000));
        const double took = Since(begun);
        Check(waited == online::Wait::InHandshake, "a name found at once and a handshake that outlasts the first second: the title waits for it");
        Check(start.state() == online::BackgroundStart::State::Up, "...and the start is up when the title would start: the normal path, not the late one");
        Check(took > 1000 && took < 6000, "...after the first second and well inside the handshake's limits (" + std::to_string(took) + " ms)");
        Check(relay.hellos >= 2 && relay.welcomes == 1, "...the lost Hello was said again, and the copy was welcomed once");
        std::lock_guard guard(made->lock);
        Check(made->transport && made->transport->LocalId() == Relay::kId, "...with the relay's id");
        made->transport.reset();   // here, and not on the start's thread when the test is over
    }

    // A name that is not found holds the title for the first second and no more,
    // and a start that is up in no time does not hold it at all: the same wait.
    void ADeadResolverHoldsTheTitleForTheFirstSecondOnly()
    {
        Relay relay(Relay::Mode::Welcomes);
        auto name = std::make_shared<Name>();
        name->port = relay.port();
        name->hold = true;
        UseName(name);
        SetServer(relay.port());
        auto made = std::make_shared<Made>();
        const auto begun = Clock::now();
        online::BackgroundStart start(OpenTheServer(made));
        const online::Wait waited = online::WaitForStart(start, [] { return online::ServerLookup().Found(); }, milliseconds(1000),
                                                         milliseconds(11000));
        const double took = Since(begun);
        Check(waited == online::Wait::NoAnswer, "a resolver that does not come back: the title is not made to wait for the handshake");
        Check(took >= 950 && took < 2500, "...the first second and no more (" + std::to_string(took) + " ms)");
        Check(start.state() == online::BackgroundStart::State::Starting, "...the start goes on beside the title");
        start.Stop();
        name->hold = false;
        Check(Eventually([&] { return name->returned == 1; }), "released, the lookup ends");
        // The try goes on once the name is back (nothing cancels it in this test),
        // is welcomed, finds the start stopped, and ends with Bye: nothing is left
        // behind when the test is over.
        Check(Eventually([&] { return relay.byes == 1; }), "...and the try that was out ends, leaving nothing behind");
    }

    // The start's owner is a static, as service.cpp's is; the relay never says
    // Welcome; the process ends.
    std::unique_ptr<online::BackgroundStart> g_beside;

    struct Trying
    {
        std::mutex lock;
        online::Transport* transport = nullptr;
        void Cancel()
        {
            std::lock_guard guard(lock);
            if (transport) transport->Cancel();
        }
    };

    int ExitWhileTheStartWaitsForWelcome()
    {
        Relay* relay = new Relay(Relay::Mode::Silent);   // never destroyed: the process ends under it
        auto name = std::make_shared<Name>();
        name->port = relay->port();
        UseName(name);
        SetServer(relay->port());
        auto trying = std::make_shared<Trying>();
        g_beside = std::make_unique<online::BackgroundStart>(
            [trying](const std::atomic<bool>& stop, milliseconds) {
                auto transport = online::MakeServerTransport();
                {
                    std::lock_guard guard(trying->lock);
                    if (stop) return online::Attempt::Later;
                    trying->transport = transport.get();
                }
                const bool up = transport->Open();
                {
                    std::lock_guard guard(trying->lock);
                    trying->transport = nullptr;
                }
                return up ? online::Attempt::Up : online::Attempt::Later;
            },
            online::Pace{}, [trying] { trying->Cancel(); });
        if (!Eventually([&] { return relay->hellos >= 1 && online::ServerLookup().Found(); }))
        {
            std::fprintf(stderr, "FAIL: the start never reached the wait for the Welcome\n");
            return 1;
        }
        std::printf("online server (exit): the start is waiting for a Welcome; the process ends now\n");
        std::fflush(stdout);
        std::exit(0);
    }
}

int main(int argc, char** argv)
{
    if (!udp::Startup()) return 2;
    if (argc > 1 && std::strcmp(argv[1], "exit") == 0) return ExitWhileTheStartWaitsForWelcome();
    WelcomedAtOnce();
    NameAnswersLate();
    NameFails();
    NameDoesNotComeBackAndTheStartIsCancelled();
    RelayRefuses();
    RelayIsSilentAndTheStartIsCancelled();
    ADistantRelayEndsOnTheNormalPath();
    ADeadResolverHoldsTheTitleForTheFirstSecondOnly();
    std::printf("online server: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
