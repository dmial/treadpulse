// The Merach W50's own radio remote. It never connects: each press sends a
// short burst of Bluetooth LE advertisements carrying manufacturer data of
// company 0xFFFF, 15 bytes:
//
//   ab h1 h2 h3 h4 h5 h6 h7 h8 c1 c2 t0 t1 t2 t3
//
// h1..h8 tell the button (fixed per button), c1 c2 hold a press counter (its
// even bits in c1, its odd bits in c2; +1 per press, 0 after a new battery),
// and t0..t2 are 39 a0 01 with each byte rotated right by k, t3 = 7 - k.
// Nothing in it is secret. Recorded from the remote with a Mac on 2026-12-06.
//
// The treadmill hears these even asleep, when its own Bluetooth (FTMS) is
// off: Play from the remote is what wakes it.
// No Arduino dependencies: tested on the computer (env:native).
#pragma once

#include <cstddef>
#include <cstdint>

namespace radioremote {

constexpr uint16_t kCompany = 0xFFFF;
constexpr size_t kPacketSize = 15;

enum class Button : uint8_t { PlayPause, SpeedUp, SpeedDown, InclineUp, InclineDown, Stop, Unknown };

struct Packet {
    uint8_t bytes[kPacketSize] = {};
};

// The remote's packet in an advertisement's manufacturer data (the company
// id first, as the Bluetooth stack gives it); false when it is not the remote's.
bool parse(const uint8_t* manufacturerData, size_t len, Packet& out);

// Unknown also for the mix of two buttons the first press after switching
// buttons sometimes carries.
Button button(const Packet& p);
uint8_t counter(const Packet& p);

// A press of `b` with this counter; rotation is k, 0..7.
Packet make(Button b, uint8_t counter, uint8_t rotation = 0);
// The same press again with another counter: every other byte and bit kept,
// so a remote whose codes differ from the ones above can be repeated too.
Packet withCounter(const Packet& p, uint8_t counter);

// "Play/Pause", "+ speed"...
const char* name(Button b);

// Where the remote's packet starts in a raw advertising payload (its AD
// structures), or -1 when there is none.
int findPacket(const uint8_t* payload, size_t len);

}  // namespace radioremote
