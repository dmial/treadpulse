#include "ble_link.h"

#include <array>

#include "board_log.h"

namespace {

constexpr uint32_t kScanDurationMs = 5000;
constexpr uint32_t kPauseBetweenScansMs = 1000;
// While another link is up, scan less often so its connection keeps most of the radio.
constexpr uint32_t kPauseBetweenScansConnectedMs = 5000;
constexpr uint32_t kRetryAfterFailureMs = 3000;
constexpr uint32_t kConnectTimeoutMs = 5000;

constexpr size_t kMaxLinks = 2;  // treadmill + heart rate strap
std::array<BleLink*, kMaxLinks> gLinks{};
size_t gLinkCount = 0;
// Unsigned "time since" comparisons stay correct when millis() wraps after 49 days.
uint32_t gLastScanStartMs = 0;
uint32_t gScanCycleMs = 0;  // scan duration + pause after it
bool gHurry = false;        // no pause between scans (loop() only)

BleLink::AdvertHandler gAnyAdvert;

class ScanCallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice* dev) override {
        for (size_t i = 0; i < gLinkCount; ++i) gLinks[i]->onAdvertisement(dev);
        if (gAnyAdvert) gAnyAdvert(dev);
    }
};

ScanCallbacks scanCallbacks;

}  // namespace

BleLink::BleLink(const char* tag, uint16_t serviceUuid, uint16_t characteristicUuid)
    : tag_(tag), service_(serviceUuid), characteristic_(characteristicUuid) {}

void BleLink::listenAlso(uint16_t characteristicUuid, NotifyHandler onNotify) {
    optional_.push_back(Optional{NimBLEUUID(characteristicUuid), std::move(onNotify)});
}

void BleLink::begin(NotifyHandler onNotify) {
    onNotify_ = std::move(onNotify);
    lastHeardMs_.store(millis());  // silence counts from here

    if (gLinkCount == 0) {
        NimBLEDevice::init("TreadmillDisplay");
        NimBLEScan* scan = NimBLEDevice::getScan();
        scan->setScanCallbacks(&scanCallbacks, false);
        scan->setActiveScan(true);  // the device name usually arrives in the scan response
        scan->setInterval(100);
        scan->setWindow(100);
        // Every advert, not one per device and scan: each press of the
        // treadmill's radio remote comes from the same address.
        scan->setDuplicateFilter(0);
    }
    if (gLinkCount < kMaxLinks) gLinks[gLinkCount++] = this;
}

void BleLink::onAnyAdvertisement(AdvertHandler handler) { gAnyAdvert = std::move(handler); }

bool BleLink::scanning() { return gLinkCount > 0 && NimBLEDevice::getScan()->isScanning(); }

void BleLink::setHurry(bool on) { gHurry = on; }

uint32_t BleLink::silentMs() const { return connected() ? 0 : millis() - lastHeardMs_.load(); }

bool BleLink::needsDevice() const {
    if (connected_.load() || found_.load()) return false;
    return !failed_.load() || millis() - failedAtMs_.load() >= kRetryAfterFailureMs;
}

void BleLink::onAdvertisement(const NimBLEAdvertisedDevice* dev) {
    if (!dev->isAdvertisingService(service_)) return;
    lastHeardMs_.store(millis());
    if (!needsDevice()) return;

    foundAddress_ = dev->getAddress();
    foundName_ = dev->getName();
    found_.store(true);
    NimBLEDevice::getScan()->stop();  // connect right away
}

void BleLink::onDisconnected(int reason) {
    boardlog::printf("[%s] disconnected, reason %d\n", tag_, reason);
    lastHeardMs_.store(millis());
    connected_.store(false);
}

void BleLink::loopAll() {
    // Connect to what the last scan found, one link per call: connecting
    // blocks loop() for up to kConnectTimeoutMs.
    for (size_t i = 0; i < gLinkCount; ++i) {
        BleLink* link = gLinks[i];
        // A disconnect that raced with subscribing would leave the flag stuck.
        if (link->connected() && !link->client_->isConnected()) link->connected_.store(false);
        if (link->connected()) link->lastHeardMs_.store(millis());
    }
    for (size_t i = 0; i < gLinkCount; ++i) {
        BleLink* link = gLinks[i];
        if (!link->found_.load() || link->hold_) continue;
        const bool ok = link->connect();
        link->failedAtMs_.store(millis());
        link->failed_.store(!ok);
        link->found_.store(false);
        return;
    }

    bool anyNeedsDevice = false;
    bool anyConnected = false;
    for (size_t i = 0; i < gLinkCount; ++i) {
        anyNeedsDevice = anyNeedsDevice || gLinks[i]->needsDevice();
        anyConnected = anyConnected || gLinks[i]->connected();
    }
    if (!anyNeedsDevice) return;

    NimBLEScan* scan = NimBLEDevice::getScan();
    if (scan->isScanning() || (!gHurry && millis() - gLastScanStartMs < gScanCycleMs)) return;

    scan->clearResults();
    scan->start(kScanDurationMs, false);
    gLastScanStartMs = millis();
    gScanCycleMs = kScanDurationMs +
                   (anyConnected ? kPauseBetweenScansConnectedMs : kPauseBetweenScansMs);
}

bool BleLink::connect() {
    boardlog::printf("[%s] connecting to %s (%s)\n", tag_, foundName_.c_str(),
                     foundAddress_.toString().c_str());

    if (!client_) {
        client_ = NimBLEDevice::createClient();
        client_->setClientCallbacks(&clientCallbacks_, false);
        client_->setConnectTimeout(kConnectTimeoutMs);
    }
    if (!client_->connect(foundAddress_)) {
        boardlog::printf("[%s] connect failed (busy with another app?)\n", tag_);
        return false;
    }

    NimBLERemoteService* service = client_->getService(service_);
    NimBLERemoteCharacteristic* chr = service ? service->getCharacteristic(characteristic_) : nullptr;
    const bool subscribed =
        chr && chr->canNotify() &&
        chr->subscribe(true, [this](NimBLERemoteCharacteristic*, uint8_t* bytes, size_t len, bool) {
            if (onNotify_) onNotify_(bytes, len);
        });
    if (!subscribed) {
        boardlog::printf("[%s] no %s characteristic, disconnecting\n", tag_,
                         characteristic_.toString().c_str());
        client_->disconnect();
        return false;
    }

    subscribeOptional(service);

    deviceName_ = foundName_;
    connected_.store(true);
    boardlog::printf("[%s] subscribed to %s\n", tag_, deviceName_.c_str());
    if (onConnect_) onConnect_(client_);
    return true;
}

void BleLink::subscribeOptional(NimBLERemoteService* service) {
    for (const Optional& o : optional_) {
        NimBLERemoteCharacteristic* chr = service->getCharacteristic(o.characteristic);
        const NotifyHandler handler = o.onNotify;
        const bool subscribed =
            chr && chr->canNotify() &&
            chr->subscribe(true, [handler](NimBLERemoteCharacteristic*, uint8_t* bytes, size_t len,
                                           bool) { handler(bytes, len); });
        boardlog::printf("[%s] %s %s\n", tag_, subscribed ? "also subscribed to" : "no optional",
                         o.characteristic.toString().c_str());
    }
}
