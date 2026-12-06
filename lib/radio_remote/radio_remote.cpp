#include "radio_remote.h"

#include <cstring>

namespace radioremote {

namespace {

constexpr uint8_t kFirst = 0xAB;
constexpr size_t kHeaderSize = 8;  // h1..h8
constexpr uint8_t kTail[3] = {0x39, 0xA0, 0x01};

struct Header {
    Button button;
    uint8_t bytes[kHeaderSize];
};

// Each recorded three times in a row, the same in different runs.
constexpr Header kHeaders[] = {
    {Button::PlayPause, {0x51, 0x51, 0x55, 0x45, 0x45, 0x55, 0x45, 0x11}},
    {Button::SpeedUp, {0x51, 0x51, 0x57, 0x45, 0x45, 0x55, 0x45, 0x11}},
    {Button::SpeedDown, {0x55, 0x55, 0x55, 0x45, 0x45, 0x55, 0x45, 0x15}},
    {Button::InclineUp, {0x55, 0x55, 0x55, 0x45, 0x44, 0x55, 0x44, 0x15}},
    {Button::InclineDown, {0x51, 0x51, 0x5D, 0x45, 0x44, 0x5D, 0x44, 0x11}},
    {Button::Stop, {0x51, 0x51, 0x57, 0x45, 0x44, 0x55, 0x44, 0x11}},
};

uint8_t rotateRight(uint8_t b, uint8_t k) {
    k &= 7;
    return k == 0 ? b : static_cast<uint8_t>((b >> k) | (b << (8 - k)));
}

}  // namespace

bool parse(const uint8_t* manufacturerData, size_t len, Packet& out) {
    if (len != 2 + kPacketSize) return false;
    if (manufacturerData[0] != (kCompany & 0xFF) || manufacturerData[1] != (kCompany >> 8)) return false;
    if (manufacturerData[2] != kFirst) return false;
    std::memcpy(out.bytes, manufacturerData + 2, kPacketSize);
    return true;
}

Button button(const Packet& p) {
    for (const Header& h : kHeaders) {
        if (std::memcmp(p.bytes + 1, h.bytes, kHeaderSize) == 0) return h.button;
    }
    return Button::Unknown;
}

uint8_t counter(const Packet& p) { return (p.bytes[9] & 0x55) | (p.bytes[10] & 0xAA); }

Packet make(Button b, uint8_t n, uint8_t rotation) {
    Packet p;
    p.bytes[0] = kFirst;
    for (const Header& h : kHeaders) {
        if (h.button == b) std::memcpy(p.bytes + 1, h.bytes, kHeaderSize);
    }
    p.bytes[9] = n & 0x55;
    p.bytes[10] = n & 0xAA;
    rotation &= 7;
    for (size_t i = 0; i < 3; ++i) p.bytes[11 + i] = rotateRight(kTail[i], rotation);
    p.bytes[14] = 7 - rotation;
    return p;
}

Packet withCounter(const Packet& p, uint8_t n) {
    Packet q = p;
    q.bytes[9] = static_cast<uint8_t>((p.bytes[9] & 0xAA) | (n & 0x55));
    q.bytes[10] = static_cast<uint8_t>((p.bytes[10] & 0x55) | (n & 0xAA));
    return q;
}

const char* name(Button b) {
    switch (b) {
        case Button::PlayPause:
            return "Play/Pause";
        case Button::SpeedUp:
            return "+ speed";
        case Button::SpeedDown:
            return "- speed";
        case Button::InclineUp:
            return "+ incline";
        case Button::InclineDown:
            return "- incline";
        case Button::Stop:
            return "Stop";
        case Button::Unknown:
            break;
    }
    return "unknown button";
}

int findPacket(const uint8_t* payload, size_t len) {
    size_t i = 0;
    while (i < len) {
        const size_t fieldLen = payload[i];  // type + data
        if (fieldLen == 0 || i + 1 + fieldLen > len) return -1;
        const uint8_t type = payload[i + 1];
        Packet unused;
        if (type == 0xFF && parse(payload + i + 2, fieldLen - 1, unused)) return static_cast<int>(i + 4);
        i += 1 + fieldLen;
    }
    return -1;
}

}  // namespace radioremote
