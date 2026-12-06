#include "radio_remote_link.h"

#include <Preferences.h>
#include <esp_random.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "ble_link.h"
#include "board_log.h"

namespace {

constexpr uint32_t kBurstMs = 400;  // the remote's own burst lasts ~100-300 ms
constexpr uint16_t kAdvertIntervalUnits = 32;  // 20 ms in 0.625 ms units: the shortest allowed
constexpr const char* kPrefsNamespace = "radio";
// A press heard while the treadmill was away, then the treadmill connected
// within this: that press woke it (the board's scans leave gaps of up to ~10 s).
constexpr uint32_t kWokeWithinMs = 20000;

std::string hex(const uint8_t* bytes, size_t len) {
    std::string s;
    char b[4];
    for (size_t i = 0; i < len; ++i) {
        snprintf(b, sizeof(b), i ? " %02x" : "%02x", bytes[i]);
        s += b;
    }
    return s;
}

// The address bytes are kept as the stack keeps them, least significant
// first; ble_addr_t has that order too (the uint8_t[6] constructor would flip it).
std::string addressText(const uint8_t address[6], uint8_t type) {
    ble_addr_t a{};
    a.type = type;
    std::memcpy(a.val, address, sizeof(a.val));
    return NimBLEAddress(a).toString();
}

// What a random address is, from its top two bits.
const char* addressKind(const uint8_t address[6], uint8_t type) {
    if (type == BLE_ADDR_PUBLIC) return "public";
    switch (address[5] & 0xC0) {
        case 0xC0:
            return "random static";
        case 0x40:
            return "random resolvable";
        case 0x00:
            return "random non-resolvable";
    }
    return "random reserved";
}

int onAdvertEvent(struct ble_gap_event*, void*) { return 0; }

}  // namespace

void RadioRemoteLink::begin() {
    load();
    if (known_) {
        boardlog::printf("[radio] remote known: %s (%s), last press #%u, wakes with %s\n",
                         addressText(remote_.address, remote_.addressType).c_str(),
                         addressKind(remote_.address, remote_.addressType), counter_,
                         wakeKnown_ ? "the press that woke it before" : "the recorded Play");
    } else {
        boardlog::println("[radio] remote not heard yet: press it near the board");
    }
    BleLink::onAnyAdvertisement([this](const NimBLEAdvertisedDevice* dev) { onAdvert(dev); });
}

void RadioRemoteLink::onAdvert(const NimBLEAdvertisedDevice* dev) {
    const std::string data = dev->getManufacturerData();
    radioremote::Packet p;
    if (!radioremote::parse(reinterpret_cast<const uint8_t*>(data.data()), data.size(), p)) return;
    if (std::memcmp(p.bytes, lastQueued_.bytes, radioremote::kPacketSize) == 0) return;  // same press
    lastQueued_ = p;

    Heard h;
    const ble_addr_t* base = dev->getAddress().getBase();
    std::memcpy(h.address, base->val, sizeof(h.address));
    h.addressType = base->type;
    h.advertType = dev->getAdvType();
    h.rssi = static_cast<int8_t>(dev->getRSSI());
    const std::vector<uint8_t>& raw = dev->getPayload();
    h.advertLen = static_cast<uint8_t>(std::min(raw.size(), kMaxAdvert));
    std::memcpy(h.advert, raw.data(), h.advertLen);
    h.packet = p;

    portENTER_CRITICAL(&mux_);
    if (queued_ < queue_.size()) queue_[queued_++] = h;
    portEXIT_CRITICAL(&mux_);
}

void RadioRemoteLink::loop(bool treadmillUp, uint32_t nowMs) {
    std::array<Heard, 4> heard;
    size_t count = 0;
    portENTER_CRITICAL(&mux_);
    count = queued_;
    for (size_t i = 0; i < count; ++i) heard[i] = queue_[i];
    queued_ = 0;
    portEXIT_CRITICAL(&mux_);

    for (size_t i = 0; i < count; ++i) {
        logPress(heard[i]);
        // Maybe the press that wakes the treadmill: Play, or a code this
        // board does not know (another batch's remote). Not "+ speed" and such.
        const radioremote::Button b = radioremote::button(heard[i].packet);
        if (!treadmillUp && (b == radioremote::Button::PlayPause || b == radioremote::Button::Unknown)) {
            candidate_ = heard[i].packet;
            candidateMs_ = nowMs;
            hasCandidate_ = true;
        }
    }
    if (treadmillUp && !wasUp_ && hasCandidate_ && nowMs - candidateMs_ <= kWokeWithinMs) {
        wakePacket_ = candidate_;
        wakeKnown_ = true;
        boardlog::printf("[radio] this press woke the treadmill, kept for waking it: %s\n",
                         hex(wakePacket_.bytes, radioremote::kPacketSize).c_str());
        save();
    }
    if (treadmillUp) hasCandidate_ = false;
    wasUp_ = treadmillUp;
    if (count > 0) {
        const Heard& last = heard[count - 1];
        // A press whose advertisement has no packet where it is expected cannot be resent.
        if (radioremote::findPacket(last.advert, last.advertLen) >= 0) {
            remote_ = last;
            counter_ = radioremote::counter(last.packet);
            known_ = true;
            save();
        }
    }

    // One press at a time: the next waits until the last one's burst is over.
    if (pressCount_ > 0 && !ble_gap_adv_active()) {
        const Press p = presses_[0];
        std::copy(presses_.begin() + 1, presses_.begin() + pressCount_, presses_.begin());
        --pressCount_;
        send(p);
    }
}

void RadioRemoteLink::press(Press p) {
    if (p == Press::Stop) {
        // A start not sent yet never goes: nothing to stop then, but Stop goes anyway.
        size_t kept = 0;
        for (size_t i = 0; i < pressCount_; ++i) {
            if (presses_[i] != Press::Start) presses_[kept++] = presses_[i];
        }
        pressCount_ = kept;
    }
    if (pressCount_ < presses_.size()) presses_[pressCount_++] = p;
}

bool RadioRemoteLink::sending() const { return pressCount_ > 0 || ble_gap_adv_active(); }

void RadioRemoteLink::logPress(const Heard& h) {
    const radioremote::Button b = radioremote::button(h.packet);
    boardlog::printf("[radio] heard %s #%u from %s (%s), advert type %u, %d dBm\n", radioremote::name(b),
                     radioremote::counter(h.packet), addressText(h.address, h.addressType).c_str(),
                     addressKind(h.address, h.addressType), h.advertType, h.rssi);
    if (b == radioremote::Button::Unknown) {
        boardlog::printf("[radio]   packet %s\n", hex(h.packet.bytes, radioremote::kPacketSize).c_str());
    }
    if (!advertLogged_) {
        advertLogged_ = true;
        boardlog::printf("[radio]   advert %s\n", hex(h.advert, h.advertLen).c_str());
    }
}

void RadioRemoteLink::send(Press p) {
    const char* what = p == Press::Wake ? "wake" : p == Press::Start ? "start" : "stop";
    if (!known_) {
        boardlog::printf("[radio] %s: the remote was not heard yet, nothing to send\n", what);
        return;
    }
    uint8_t advert[kMaxAdvert];
    std::memcpy(advert, remote_.advert, remote_.advertLen);
    const int at = radioremote::findPacket(advert, remote_.advertLen);
    if (at < 0) return;  // loop() keeps only advertisements that have it
    // Play: the press that woke the treadmill before, with the next counter;
    // until one was seen, Play as recorded from the W50's remote. Stop as recorded.
    const uint8_t n = static_cast<uint8_t>(counter_ + 1);
    const bool kept = p != Press::Stop && wakeKnown_;
    const radioremote::Packet packet =
        kept ? radioremote::withCounter(wakePacket_, n)
             : radioremote::make(p == Press::Stop ? radioremote::Button::Stop : radioremote::Button::PlayPause, n,
                                 esp_random() & 7);
    std::memcpy(advert + at, packet.bytes, radioremote::kPacketSize);

    // From the remote's own address. The controller refuses a new random
    // address while it scans (HCI "command disallowed", rc 524), so the scan
    // stops first; BleLink::loopAll() starts the next one as usual.
    NimBLEScan* scan = NimBLEDevice::getScan();
    if (scan->isScanning()) scan->stop();
    const int addrRc = ble_hs_id_set_rnd(remote_.address);
    if (addrRc != 0) {
        boardlog::printf("[radio] %s: the remote's address was refused, rc %d; nothing sent\n", what, addrRc);
        return;
    }
    int rc = ble_gap_adv_set_data(advert, remote_.advertLen);
    if (rc == 0) {
        ble_gap_adv_params params{};
        params.conn_mode = BLE_GAP_CONN_MODE_NON;
        params.disc_mode = BLE_GAP_DISC_MODE_NON;
        params.itvl_min = kAdvertIntervalUnits;
        params.itvl_max = kAdvertIntervalUnits;
        rc = ble_gap_adv_start(BLE_OWN_ADDR_RANDOM, nullptr, kBurstMs, &params, onAdvertEvent, nullptr);
    }
    boardlog::printf("[radio] %s: %s #%u from the remote's address %s for %u ms, rc %d\n", what,
                     kept ? "the press that woke it" : radioremote::name(radioremote::button(packet)), n,
                     addressText(remote_.address, remote_.addressType).c_str(), static_cast<unsigned>(kBurstMs), rc);
    if (rc == 0) {
        counter_ = n;
        save();
    }
}

void RadioRemoteLink::wakeFailed() {
    if (!wakeKnown_) return;
    wakeKnown_ = false;
    Preferences prefs;
    if (prefs.begin(kPrefsNamespace, false)) {
        prefs.remove("wake");
        prefs.end();
    }
    boardlog::println("[radio] the kept press did not wake it: back to the recorded Play");
}

void RadioRemoteLink::load() {
    Preferences prefs;
    if (!prefs.begin(kPrefsNamespace, true)) return;  // read-only fails until the first save
    Heard h;
    const size_t got = prefs.getBytes("remote", &h, sizeof(h));
    const uint8_t n = prefs.getUChar("counter", 0);
    radioremote::Packet wake;
    const size_t gotWake = prefs.getBytes("wake", wake.bytes, sizeof(wake.bytes));
    prefs.end();
    if (gotWake == sizeof(wake.bytes)) {
        wakePacket_ = wake;
        wakeKnown_ = true;
    }
    if (got != sizeof(h) || radioremote::findPacket(h.advert, h.advertLen) < 0) return;
    remote_ = h;
    counter_ = n;
    known_ = true;
}

void RadioRemoteLink::save() {
    Preferences prefs;
    if (!prefs.begin(kPrefsNamespace, false)) return;
    prefs.putBytes("remote", &remote_, sizeof(remote_));
    prefs.putUChar("counter", counter_);
    if (wakeKnown_) prefs.putBytes("wake", wakePacket_.bytes, sizeof(wakePacket_.bytes));
    prefs.end();
}
