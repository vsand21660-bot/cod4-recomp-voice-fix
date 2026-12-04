// The relay server's transport (runtime/online/server.cpp) against a relay of
// the test's own on the loopback and a resolver the test controls: what its Open
// does when the name of the server answers at once, answers late, says no, or
// does not come back, and when the relay does not answer or refuses.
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
//     helps; the relay says nothing: Cancel ends the wait for it.
//
// Synthetic only: the relay here speaks just enough of relay/protocol.h.
#include "online/lookup.h"
#include "online/transport.h"
#include "online/udp.h"
#include "relay/protocol.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// What server.cpp asks of the service it is part of.
uint32_t online::TitleId() { return 0x415608CB; }
uint32_t online::NetworkVersion() { return 0x00010001; }
std::unique_ptr<online::Service> online::MakePlayers(std::unique_ptr<online::Transport>) { return nullptr; }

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
    // or not answered), files are none, pings are answered.
    class Relay
    {
    public:
        enum class Mode { Welcomes, Refuses, Silent };

        explicit Relay(Mode mode) : mode_(mode)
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
        void Run()
        {
            std::vector<uint8_t> packet(2048);
            while (!stop_)
            {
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

        void Say(const sockaddr_in& to, relay::Kind kind, uint64_t peer, uint64_t token, const char* text)
        {
            std::vector<uint8_t> out(sizeof(relay::Header) + (text ? std::strlen(text) : 0));
            const relay::Header header{ relay::Big32(relay::MAGIC), kind, {}, relay::Big64(peer), relay::Big64(token) };
            std::memcpy(out.data(), &header, sizeof header);
            if (text) std::memcpy(out.data() + sizeof header, text, std::strlen(text));
            udp::SendDatagram(socket_, out.data(), out.size(), to);
        }

        // "No playlists": the copy then offers its release's own.
        void SayFile(const sockaddr_in& to)
        {
            std::vector<uint8_t> out(sizeof(relay::Header) + sizeof(relay::FileChunk));
            const relay::Header header{ relay::Big32(relay::MAGIC), relay::Kind_FileChunk, {}, 0, 0 };
            const relay::FileChunk chunk{ 0, 0 };
            std::memcpy(out.data(), &header, sizeof header);
            std::memcpy(out.data() + sizeof header, &chunk, sizeof chunk);
            udp::SendDatagram(socket_, out.data(), out.size(), to);
        }

        static constexpr uint64_t kToken = 0x1122334455667788ull;
        const Mode mode_;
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
}

int main()
{
    if (!udp::Startup()) return 2;
    WelcomedAtOnce();
    NameAnswersLate();
    NameFails();
    NameDoesNotComeBackAndTheStartIsCancelled();
    RelayRefuses();
    RelayIsSilentAndTheStartIsCancelled();
    std::printf("online server: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
