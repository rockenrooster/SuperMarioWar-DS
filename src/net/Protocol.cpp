#include "Protocol.hpp"

#include <cstddef>
#include <cstring>

namespace smw::net {
namespace {

constexpr uint32_t MAGIC = 0x504E5753;  // "SWNP"
constexpr uint8_t  VERSION = 1;

constexpr uint32_t BEACON_EVERY = 6;    // frames
constexpr uint32_t PROBE_EVERY = 30;    // a searching guest's "I am here"
constexpr uint32_t JOIN_EVERY = 10;
constexpr uint32_t LOBBY_EVERY = 3;
constexpr uint32_t ROOM_STALE = 60;     // a room not heard for this long is gone
constexpr uint32_t GO_FRAMES = 15;      // how long the host repeats GO unanswered
constexpr int      PACE_WINDOW = 32;    // ticks averaged before holding a frame

uint32_t mix(uint32_t h, uint32_t v) {
    h = (h ^ v) * 0x01000193u;
    h ^= h >> 15;
    return h * 0x85EBCA6Bu;
}

bool newer(uint16_t a, uint16_t b) { return static_cast<int16_t>(a - b) > 0; }

}  // namespace

// ---------------------------------------------------------------- lifecycle

void Session::start(Transport& t, bool host, uint32_t build, uint32_t nonce, const char* name) {
    uint8_t lobby[4];
    std::memcpy(lobby, lobby_, 4);  // the caller may set its lobby bytes before or after
    *this = Session();
    std::memcpy(lobby_, lobby, 4);
    t_ = &t;
    host_ = host;
    build_ = build;
    self_ = nonce ? nonce : 1;
    std::strncpy(name_, name, sizeof(name_) - 1);
    now_ = t.frames();
    clock_ = 1000;  // so "long ago" is representable
    state_ = host ? State::Hosting : State::Searching;
}

void Session::off() {
    state_ = State::Off;
    startPending_ = false;
}

bool Session::hasPeer() const { return state_ != State::Off && (peer_ != 0 || target_ != 0); }

void Session::goodbye() {
    const uint32_t to = peer_ ? peer_ : target_;
    if (state_ != State::Off && to) sendBye(to);
}

void Session::link(uint32_t peer, const uint8_t mac[6]) {
    peer_ = peer;
    std::memcpy(peerMac_, mac, 6);
    lastHeard_ = clock_;
    peerSeen_ = false;
    state_ = State::Linked;
}

void Session::lose() {
    for (int i = 0; i < 3; i++) sendBye(peer_);
    startPending_ = false;
    phase_ = None;
    state_ = State::Lost;
}

// ------------------------------------------------------------------ sending

void Session::sendPacket(Type type, uint32_t dst, uint16_t match, const void* body, unsigned len) {
    uint8_t buf[sizeof(Header) + sizeof(InputBody) + sizeof(LobbyBody)];
    const Header h = { MAGIC, VERSION, type, match, build_, self_, dst, ++seq_ };
    std::memcpy(buf, &h, sizeof(h));
    if (len) std::memcpy(buf + sizeof(h), body, len);
    if (t_->send(buf, sizeof(h) + len)) sent++;
    else sendFailed++;
}

void Session::sendBye(uint32_t dst) { sendPacket(Bye, dst, 0, nullptr, 0); }

void Session::sendLobby(uint32_t dst) {
    LobbyBody b = {};
    std::memcpy(b.name, name_, sizeof(b.name));
    std::memcpy(b.data, lobby_, 4);
    b.phase = static_cast<uint8_t>(host_ ? phase_ : None);
    b.offer = host_ ? offer_ : 0;
    b.ack = host_ ? 0 : offer_;
    b.setup = setup_;
    if (state_ == State::Linked) {
        b.ended = match_;
        b.endedCount = localCount_;
    }
    sendPacket(Lobby, dst, 0, &b, sizeof(b));
    if (dst == peer_) sentAt_ = clock_;
}

void Session::sendInput() {
    InputBody b = {};
    b.ack = peerCount_;
    b.first = peerAck_;
    b.count = 0;
    for (uint32_t t = peerAck_; t < localCount_ && b.count < MAX_RECORDS; t++)
        b.pads[b.count++] = local_[t % RING];
    const int slack = static_cast<int>(peerCount_ - tick_);
    b.slack = static_cast<int8_t>(slack < -100 ? -100 : slack > 100 ? 100 : slack);
    if (haveChain_) {
        b.flags |= FLAG_CHAIN;
        b.chainTick = chainTick_;
        b.chain = chain_;
    }
    if (state_ == State::Desync) b.flags |= FLAG_DESYNC;
    if (state_ == State::Linked) b.flags |= FLAG_DONE;
    sendPacket(Input, peer_, match_, &b, offsetof(InputBody, pads) + b.count * 2);
    if (state_ != State::Linked) sentAt_ = clock_;  // must not hold back Lobby packets
}

// ---------------------------------------------------------------- receiving

void Session::handle(const uint8_t mac[6], const uint8_t* data, unsigned len) {
    Header h;
    if (len < sizeof(h)) return;
    std::memcpy(&h, data, sizeof(h));
    if (h.magic != MAGIC || h.src == 0 || h.src == self_) return;
    received++;
    const uint8_t* body = data + sizeof(h);
    len -= sizeof(h);
    // Magic, version, type, build, src and dst keep their places in every version.
    const bool wrong = h.version != VERSION || h.build != build_;

    if (peer_ == 0) {
        handleRoomless(h, mac, body, len, wrong);
        return;
    }
    if (h.src != peer_ || h.dst != self_ || wrong) {
        // The peer's console looking for a room again: it was restarted. Three
        // packets, because one from before it joined may still be queued.
        if (state_ != State::Lost && (h.type == Beacon || h.type == Join) && h.src != peer_ &&
            std::memcmp(mac, peerMac_, 6) == 0) {
            if (h.src != restartSrc_) {
                restartSrc_ = h.src;
                restartCount_ = 0;
            }
            if (++restartCount_ >= 3) lose();
        }
        // A console that believes it is in this room, but is not.
        if (h.dst == self_ && !wrong && (h.type == Lobby || h.type == Input) && byeAt_ != clock_) {
            byeAt_ = clock_;
            sendBye(h.src);
        }
        return;
    }
    if (state_ == State::Lost) {
        if (h.type != Bye && byeAt_ != clock_) {
            byeAt_ = clock_;
            sendBye(peer_);
        }
        return;
    }
    lastHeard_ = clock_;
    if (h.type == Bye) {
        startPending_ = false;
        phase_ = None;
        state_ = State::Lost;
    } else if (h.type == Lobby && len >= sizeof(LobbyBody)) {
        LobbyBody b;
        std::memcpy(&b, body, sizeof(b));
        onLobby(h, b);
    } else if (h.type == Input && len >= offsetof(InputBody, pads)) {
        InputBody b = {};
        std::memcpy(&b, body, len < sizeof(b) ? len : sizeof(b));
        if (b.count <= MAX_RECORDS && len >= offsetof(InputBody, pads) + b.count * 2u) onInput(h, b);
    }
}

// Hosting, Searching or WrongVersion: nobody is in the room yet.
void Session::handleRoomless(const Header& h, const uint8_t mac[6], const uint8_t* body,
                             unsigned len, bool wrong) {
    if (host_) {
        if (h.dst != self_) return;
        if (wrong) {
            state_ = State::WrongVersion;  // the room stays open for a matching console
            return;
        }
        if (h.type == Join) {
            sendLobby(h.src);  // "come in"; its answer opens the room
            return;
        }
    } else {
        if (h.type == Beacon) {
            const bool stale = clock_ - targetAt_ > ROOM_STALE;
            if (h.src == target_) {
                targetAt_ = clock_;
            } else if (target_ == 0 || stale || (targetWrong_ && !wrong)) {
                target_ = h.src;
                targetWrong_ = wrong;
                targetAt_ = clock_;
                joinAt_ = clock_ - JOIN_EVERY;  // ask at once
            }
            // The host learns the mismatch from our JOIN, so keep asking.
            if (wrong && targetWrong_) state_ = State::WrongVersion;
            else if (!wrong) state_ = State::Searching;
            return;
        }
        if (h.dst != self_ || wrong) return;
    }
    if (h.type == Lobby && len >= sizeof(LobbyBody)) {
        LobbyBody b;
        std::memcpy(&b, body, sizeof(b));
        link(h.src, mac);
        onLobby(h, b);
        sendLobby(peer_);
    }
}

void Session::onLobby(const Header& h, const LobbyBody& b) {
    // Snapshots: an older one that arrives late must not undo a newer one.
    if (peerSeen_ && static_cast<int32_t>(h.seq - peerSeq_) <= 0) return;
    peerSeen_ = true;
    peerSeq_ = h.seq;
    std::memcpy(peerName_, b.name, sizeof(peerName_));
    peerName_[sizeof(peerName_) - 1] = 0;
    std::memcpy(peerLobby_, b.data, 4);
    peerEnded_ = b.ended;
    peerEndedCount_ = b.endedCount;

    if (state_ != State::Linked) return;
    if (host_) {
        if (phase_ == Offer && b.ack == offer_) {
            phase_ = Go;
            goAt_ = clock_;
            sendLobby(peer_);
        }
    } else if (b.phase != None && newer(b.offer, match_)) {
        if (b.phase == Go && offer_ == b.offer) {
            enterMatch(b.offer);
        } else if (offer_ != b.offer) {
            offer_ = b.offer;
            setup_ = b.setup;
            sendLobby(peer_);
        }
    }
}

void Session::onInput(const Header& h, const InputBody& b) {
    if (h.match != match_) {
        // The first lockstep packet of the agreed match counts as GO (guest) or
        // as its confirmation (host). Any other match is over: ignored.
        if (state_ != State::Linked || offer_ == 0 || h.match != offer_) return;
        if (host_ && phase_ != Go) return;
        enterMatch(offer_);
    }
    if (match_ == 0) return;
    applyInput(b);
    if (state_ == State::Playing) {
        if (b.flags & FLAG_DESYNC) desync();
    } else if (!(b.flags & (FLAG_DONE | FLAG_DESYNC)) && byeAt_ != clock_) {
        // This console already left the match (or stopped at a desync) and the peer
        // is still in it: give it the inputs it misses, and the reason. Once per
        // frame, and never as an answer to such an answer.
        byeAt_ = clock_;
        sendInput();
    }
}

void Session::applyInput(const InputBody& b) {
    if (static_cast<int32_t>(b.ack - peerAck_) > 0 && static_cast<int32_t>(localCount_ - b.ack) >= 0)
        peerAck_ = b.ack;
    if (state_ != State::Playing) return;
    for (uint32_t i = 0; i < b.count; i++) {
        // In order, and never beyond the history exchange() may still read.
        if (b.first + i == peerCount_ && peerCount_ - tick_ < RING / 2) {
            remote_[peerCount_ % RING] = b.pads[i];
            peerCount_++;
        }
    }
    peerSlack_ = b.slack;
    if (b.flags & FLAG_CHAIN) {
        peerChain_[b.chainTick % RING] = { b.chainTick, b.chain, true };
        checkChain(b.chainTick);
    }
}

// ------------------------------------------------------------------- timers

void Session::pump() {
    if (state_ == State::Off || state_ == State::RadioError) return;
    const uint32_t now = t_->frames();
    const uint32_t gone = now - now_;
    now_ = now;
    newFrame_ = gone != 0;
    clock_ += gone < 4 ? gone : 4;

    uint8_t mac[6];
    uint8_t buf[256];
    for (int i = 0; i < 256; i++) {  // bounded: more than the ring holds
        const unsigned len = t_->recv(mac, buf, sizeof(buf));
        if (len == 0) break;
        handle(mac, buf, len);
    }
    if (newFrame_) timers();
}

void Session::timers() {
    if (peer_ == 0) {
        if (host_) {
            if (clock_ - sentAt_ >= BEACON_EVERY) {
                sentAt_ = clock_;
                sendPacket(Beacon, 0, 0, nullptr, 0);
            }
            return;
        }
        if (target_ && clock_ - targetAt_ > ROOM_STALE) target_ = 0;
        if (target_ ? clock_ - joinAt_ >= JOIN_EVERY : clock_ - joinAt_ >= PROBE_EVERY) {
            joinAt_ = clock_;
            sendPacket(Join, target_, 0, nullptr, 0);
        }
        return;
    }
    if (state_ == State::Lost) return;
    if (clock_ - lastHeard_ >= LOST_FRAMES) {
        lose();
        return;
    }
    if (state_ == State::Linked) {
        if (phase_ == Go && clock_ - goAt_ >= GO_FRAMES) {
            enterMatch(offer_);  // the lockstep packets are the GO from here on
        } else if (phase_ == Go || clock_ - sentAt_ >= LOBBY_EVERY) {
            sendLobby(peer_);
        }
    }
}

void Session::poll() {
    pump();
    // Playing without exchange() calls (loading a map): stay audible.
    if ((state_ == State::Playing || state_ == State::Desync) && clock_ - sentAt_ >= LOBBY_EVERY) sendInput();
}

// ---------------------------------------------------------- lobby and start

void Session::setLocalLobby(const uint8_t data[4]) {
    if (std::memcmp(lobby_, data, 4) == 0) return;
    std::memcpy(lobby_, data, 4);
    if (state_ == State::Linked) sendLobby(peer_);
}

void Session::getPeerLobby(uint8_t data[4]) const { std::memcpy(data, peerLobby_, 4); }

bool Session::hostStart(const MatchSetup& setup) {
    if (!host_ || state_ != State::Linked) return false;
    if (phase_ != None) return true;  // already on its way
    offer_ = match_ + 1;
    if (offer_ == 0) offer_ = 1;
    setup_ = setup;
    phase_ = Offer;
    sendLobby(peer_);
    return true;
}

void Session::enterMatch(uint16_t id) {
    match_ = id;
    offer_ = 0;
    phase_ = None;
    state_ = State::Playing;
    startPending_ = true;
    tick_ = 0;
    localCount_ = peerCount_ = peerAck_ = INPUT_DELAY;
    for (uint32_t i = 0; i < RING; i++) {
        local_[i] = remote_[i] = 0;
        myChain_[i] = peerChain_[i] = {};
    }
    chain_ = chainTick_ = 0;
    haveChain_ = stalled_ = false;
    hold_ = Hold::No;
    peerSlack_ = paceSum_ = paceCount_ = 0;
    // The caller may now load a map for a second: tell the peer first.
    for (int i = 0; i < 3; i++) sendInput();
}

bool Session::matchStarted(MatchSetup& out) {
    if (!startPending_) return false;
    startPending_ = false;
    out = setup_;
    return true;
}

// ----------------------------------------------------------------- lockstep

bool Session::exchange(uint32_t tick, uint16_t pad, uint16_t in[2]) {
    pump();
    if (state_ != State::Playing) return false;
    if (hold_ == Hold::Next && now_ != holdAt_) {
        hold_ = Hold::Now;
        holdAt_ = now_;
        holds++;
    }
    if (hold_ == Hold::Now) {
        if (now_ == holdAt_) return false;
        hold_ = Hold::No;
    }
    tick_ = tick;
    bool fresh = false;
    if (localCount_ == tick + INPUT_DELAY) {
        local_[localCount_ % RING] = pad;
        localCount_++;
        fresh = true;
    }
    if (static_cast<int32_t>(peerCount_ - tick) > 0) {
        if (fresh) sendInput();
        if (stalled_) {
            stalled_ = false;
            if (clock_ - stallAt_ > longestStall) longestStall = clock_ - stallAt_;
        }
        in[host_ ? 0 : 1] = local_[tick % RING];
        in[host_ ? 1 : 0] = remote_[tick % RING];
        tick_ = tick + 1;
        // Two consoles never run at exactly one speed. Without this the faster one
        // lives at the edge of its data and every late packet stalls it; one
        // skipped frame moves half the difference of the two margins over.
        paceSum_ += peerSlack_ - static_cast<int>(peerCount_ - tick);
        if (++paceCount_ == PACE_WINDOW) {
            if (paceSum_ > PACE_WINDOW * 3 / 2) {
                hold_ = Hold::Next;
                holdAt_ = now_;
            }
            paceSum_ = paceCount_ = 0;
        }
        return true;
    }

    // Nothing for this tick yet.
    if (!stalled_) {
        stalled_ = true;
        stallAt_ = clock_;
        stalls++;
    }
    if (peerEnded_ == match_ && static_cast<int32_t>(peerCount_ - peerEndedCount_) >= 0) {
        endMatch();  // the peer went back to the lobby and recorded no more
        return false;
    }
    if (clock_ - stallAt_ > longestStall) longestStall = clock_ - stallAt_;
    if (clock_ - stallAt_ >= LOST_FRAMES) {
        lose();
        return false;
    }
    if (fresh || newFrame_) sendInput();
    return false;
}

void Session::report(uint32_t tick, uint32_t digest) {
    if (state_ != State::Playing) return;
    // Chained, so a difference in any one tick shows in every later packet.
    chain_ = mix(mix(chain_, tick), digest);
    chainTick_ = tick;
    haveChain_ = true;
    myChain_[tick % RING] = { tick, chain_, true };
    checkChain(tick);
}

void Session::checkChain(uint32_t tick) {
    const Chain& a = myChain_[tick % RING];
    const Chain& b = peerChain_[tick % RING];
    if (a.set && b.set && a.tick == b.tick && a.value != b.value) desync();
}

void Session::desync() {
    if (state_ != State::Playing) return;
    state_ = State::Desync;
    startPending_ = false;
    for (int i = 0; i < 3; i++) sendInput();
}

void Session::endMatch() {
    if (state_ != State::Playing && state_ != State::Desync) return;
    state_ = State::Linked;
    startPending_ = false;
    stalled_ = false;
    offer_ = 0;
    phase_ = None;
    sendLobby(peer_);
}

}  // namespace smw::net
