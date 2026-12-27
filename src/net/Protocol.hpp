// The room, start handshake and lockstep protocol: pure C++, no DS headers, no
// heap. Everything it needs from outside comes through Transport, so the same
// code runs on the desktop over a simulated lossy link (tests/net_host).
// docs/netcode/wireless.md describes the packets and the rules.
#pragma once
#include "Net.hpp"

namespace smw::net {

struct Transport {
    virtual bool     send(const void* data, unsigned len) = 0;  // broadcast; false: dropped
    virtual unsigned recv(uint8_t mac[6], void* buffer, unsigned capacity) = 0;  // 0: none
    virtual uint32_t frames() = 0;  // a free-running ~60 Hz counter
protected:
    ~Transport() = default;
};

class Session {
public:
    static constexpr uint32_t LOST_FRAMES = 600;  // 10 s

    // `nonce` names this console's session: unique per start() and per console, not 0.
    void  start(Transport& t, bool host, uint32_t build, uint32_t nonce, const char* name);
    void  goodbye();   // one BYE to whoever this console was talking to
    bool  hasPeer() const;
    void  off();
    void  poll();
    State state() const { return state_; }
    const char* peerName() const { return peerName_; }
    int   localPlayer() const { return host_ ? 0 : 1; }
    void  setLocalLobby(const uint8_t data[4]);
    void  getPeerLobby(uint8_t data[4]) const;
    bool  hostStart(const MatchSetup& setup);
    bool  matchStarted(MatchSetup& out);
    bool  exchange(uint32_t tick, uint16_t pad, uint16_t in[2]);
    void  report(uint32_t tick, uint32_t digest);
    void  endMatch();

    uint32_t sent = 0, received = 0, sendFailed = 0, stalls = 0, longestStall = 0, holds = 0;

private:
    static constexpr uint32_t RING = 64;       // ticks of input and digest history
    static constexpr uint32_t MAX_RECORDS = 16;

    enum Type : uint8_t { Beacon = 1, Join, Lobby, Input, Bye };
    enum Phase : uint8_t { None = 0, Offer = 1, Go = 2 };

    struct Header {
        uint32_t magic;
        uint8_t  version, type;
        uint16_t match;           // Input: which match
        uint32_t build, src, dst; // sessions; dst 0 = to anyone
        uint32_t seq;
    };
    struct LobbyBody {
        char     name[11];
        uint8_t  phase;
        uint8_t  data[4];
        uint16_t offer, ack, ended, pad;
        uint32_t endedCount;      // ticks of input the sender recorded in `ended`
        MatchSetup setup;
    };
    struct InputBody {
        uint32_t ack;             // the sender holds our pads for ticks below this
        uint32_t first;           // tick of pads[0]
        uint32_t chainTick, chain;
        int8_t   slack;           // peer ticks the sender holds beyond its own tick
        uint8_t  count, flags, pad;
        uint16_t pads[MAX_RECORDS];
    };
    static constexpr uint8_t FLAG_CHAIN = 1, FLAG_DESYNC = 2, FLAG_DONE = 4;
    struct Chain { uint32_t tick, value; bool set; };

    void pump();
    void handle(const uint8_t mac[6], const uint8_t* data, unsigned len);
    void handleRoomless(const Header& h, const uint8_t mac[6], const uint8_t* body, unsigned len, bool wrong);
    void onLobby(const Header& h, const LobbyBody& b);
    void onInput(const Header& h, const InputBody& b);
    void applyInput(const InputBody& b);
    void timers();
    void link(uint32_t peer, const uint8_t mac[6]);
    void lose();
    void enterMatch(uint16_t id);
    void checkChain(uint32_t tick);
    void desync();
    void sendPacket(Type type, uint32_t dst, uint16_t match, const void* body, unsigned len);
    void sendBye(uint32_t dst);
    void sendLobby(uint32_t dst);
    void sendInput();

    Transport* t_ = nullptr;
    State    state_ = State::Off;
    bool     host_ = false;
    uint32_t build_ = 0, self_ = 0, seq_ = 0;
    char     name_[11] = {}, peerName_[11] = {};
    uint8_t  lobby_[4] = {}, peerLobby_[4] = {};

    // `clock_` counts frames this console attended: a frame counter whose jumps
    // (a map load, a freeze) are clipped, so waking up never blames the peer.
    uint32_t now_ = 0, clock_ = 0;
    bool     newFrame_ = false;

    // Finding a room (guest)
    uint32_t target_ = 0, targetAt_ = 0, joinAt_ = 0;
    bool     targetWrong_ = false;

    // The peer
    uint32_t peer_ = 0, peerSeq_ = 0, lastHeard_ = 0, sentAt_ = 0, byeAt_ = 0;
    uint8_t  peerMac_[6] = {};
    bool     peerSeen_ = false;
    uint32_t restartSrc_ = 0;
    unsigned restartCount_ = 0;

    // Start handshake
    Phase    phase_ = None;
    uint16_t offer_ = 0;          // host: being offered; guest: accepted, awaiting GO
    uint32_t goAt_ = 0;
    MatchSetup setup_ = {};
    bool     startPending_ = false;

    // Lockstep. match_ keeps the last match's id after it ended, and its input
    // history stays so a peer a few ticks behind can still finish it.
    uint16_t match_ = 0, peerEnded_ = 0;
    uint32_t peerEndedCount_ = 0;
    uint32_t tick_ = 0;           // next tick exchange() wants
    uint32_t localCount_ = 0, peerCount_ = 0, peerAck_ = 0;
    uint16_t local_[RING] = {}, remote_[RING] = {};
    Chain    myChain_[RING] = {}, peerChain_[RING] = {};
    uint32_t chain_ = 0, chainTick_ = 0;
    bool     haveChain_ = false;
    bool     stalled_ = false;
    uint32_t stallAt_ = 0;

    // Pacing: hold one frame when this console runs ahead of the peer.
    int      peerSlack_ = 0, paceSum_ = 0, paceCount_ = 0;
    enum class Hold : uint8_t { No, Next, Now } hold_ = Hold::No;  // Next: the coming frame
    uint32_t holdAt_ = 0;
};

}  // namespace smw::net
