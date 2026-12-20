#include "receivers/plane/ble_link.h"

#include <Arduino.h>
#include <NimBLEDevice.h>

#include "receivers/plane/config.h"
#include "receivers/plane/settings.h"

#define NUS_SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_TX_UUID "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

static bool gEnabled = false;
static bool gStarted = false; // NimBLE stack initialised
static NimBLEServer *gServer = nullptr;
static NimBLECharacteristic *gTx = nullptr;
static volatile bool gConnected = false;
static volatile uint16_t gConnHandle = 0;
static uint32_t gNotifyFails = 0; // chunks the stack refused (no buffers); resent, not lost
static volatile bool gSubscribed = false;
static volatile uint16_t gMtu = 23;
static volatile bool gRestartAdv = false;
static uint32_t gDropAtMs = 0; // bleDropClient(): disconnect when the output is sent or at this time
static uint32_t gAdvCheckMs = 0;

// Output: loop -> notify (single thread, loop only)
static uint8_t gOut[BLE_OUT_BUFFER];
static size_t gOutHead = 0, gOutTail = 0; // head = write, tail = read
static uint32_t gLastSendMs = 0;

// Input: NimBLE host task -> loop (single producer, single consumer)
static uint8_t gIn[256];
static volatile uint16_t gInHead = 0, gInTail = 0;

static size_t outUsed()
{
    return (gOutHead + BLE_OUT_BUFFER - gOutTail) % BLE_OUT_BUFFER;
}

static void outClear()
{
    gOutHead = gOutTail = 0;
}

class ServerCb : public NimBLEServerCallbacks
{
    void onConnect(NimBLEServer *s, ble_gap_conn_desc *desc) override
    {
        gConnected = true;
        gConnHandle = desc->conn_handle;
        // Faster connection interval for the config page (7.5-30 ms)
        s->updateConnParams(desc->conn_handle, 6, 24, 0, 400);
    }
    void onDisconnect(NimBLEServer *, ble_gap_conn_desc *) override
    {
        gConnected = false;
        gSubscribed = false;
        gMtu = 23;
        gRestartAdv = true;
    }
    void onMTUChange(uint16_t mtu, ble_gap_conn_desc *) override
    {
        gMtu = mtu;
    }
};

class TxCb : public NimBLECharacteristicCallbacks
{
    void onSubscribe(NimBLECharacteristic *, ble_gap_conn_desc *, uint16_t subValue) override
    {
        gSubscribed = (subValue & 0x0001) != 0;
    }
};

class RxCb : public NimBLECharacteristicCallbacks
{
    void onWrite(NimBLECharacteristic *c) override
    {
        const std::string v = c->getValue();
        for (const char ch : v)
        {
            const uint16_t next = (gInHead + 1) % sizeof(gIn);
            if (next == gInTail)
                break; // full: drop the rest
            gIn[gInHead] = (uint8_t)ch;
            gInHead = next;
        }
    }
};

static void start()
{
    if (gStarted)
        return;
    NimBLEDevice::init(BLE_DEVICE_NAME);
    NimBLEDevice::setMTU(247);
    gServer = NimBLEDevice::createServer();
    gServer->setCallbacks(new ServerCb());
    NimBLEService *svc = gServer->createService(NUS_SERVICE_UUID);
    gTx = svc->createCharacteristic(NUS_TX_UUID, NIMBLE_PROPERTY::NOTIFY);
    gTx->setCallbacks(new TxCb());
    NimBLECharacteristic *rx = svc->createCharacteristic(NUS_RX_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    rx->setCallbacks(new RxCb());
    svc->start();
    // Advertising packet (max 31 B): flags (3 B) + 128-bit NUS UUID (18 B).
    // Scan response: the name (2 + 9 B). Both do not fit in one packet, and
    // Web Bluetooth filters by service UUID, so the UUID must be in the
    // advertisement itself.
    NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
    NimBLEAdvertisementData advData;
    advData.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
    advData.setCompleteServices(NimBLEUUID(NUS_SERVICE_UUID));
    NimBLEAdvertisementData scanData;
    scanData.setName(BLE_DEVICE_NAME);
    adv->setAdvertisementData(advData);
    adv->setScanResponseData(scanData);
    adv->setScanResponse(true);
    gStarted = true;
}

static void startAdvertising()
{
    if (gStarted && gEnabled && !gConnected)
        NimBLEDevice::startAdvertising();
}

void bleLinkInit()
{
    gEnabled = settingsBleEnabled(true);
    if (!gEnabled)
        return;
    start();
    startAdvertising();
}

bool bleSetEnabled(bool on, bool persist)
{
    if (persist)
        settingsSetBleEnabled(on);
    gEnabled = on;
    if (on)
    {
        start();
        startAdvertising();
        return gStarted;
    }
    // Off: stop advertising and drop the client. The stack stays initialised
    // (deinit/reinit of NimBLE at runtime is not worth the risk on the bench);
    // after a reboot with "off" stored it is not started at all.
    if (gStarted)
    {
        NimBLEDevice::stopAdvertising();
        if (gServer && gConnected)
            for (uint16_t h : gServer->getPeerDevices())
                gServer->disconnect(h);
    }
    outClear();
    return true;
}

static void dropNow()
{
    gDropAtMs = 0;
    if (gServer && gConnected)
        for (uint16_t h : gServer->getPeerDevices())
            gServer->disconnect(h);
}

void bleDropClient()
{
    if (gConnected)
        gDropAtMs = millis() + 500; // at most 0.5 s to send the reply
}

bool bleEnabled()
{
    return gEnabled;
}

bool bleConnected()
{
    return gEnabled && gConnected && gSubscribed;
}

size_t bleLinkFree()
{
    return BLE_OUT_BUFFER - 1 - outUsed();
}

void bleLinkWrite(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; ++i)
    {
        const size_t next = (gOutHead + 1) % BLE_OUT_BUFFER;
        if (next == gOutTail)
            return; // full: drop the rest
        gOut[gOutHead] = data[i];
        gOutHead = next;
    }
}

int bleLinkRead()
{
    if (gInTail == gInHead)
        return -1;
    const uint8_t c = gIn[gInTail];
    gInTail = (gInTail + 1) % sizeof(gIn);
    return c;
}

void bleLinkTick()
{
    if (!gStarted)
        return;
    const uint32_t nowMs = millis();
    if (gRestartAdv)
    {
        gRestartAdv = false;
        gDropAtMs = 0;
        outClear();
        startAdvertising();
    }
    // Watchdog: not connected and not advertising (e.g. a start that failed
    // while the old link was still closing) -> start advertising again.
    if (gEnabled && !gConnected && nowMs - gAdvCheckMs >= 1000)
    {
        gAdvCheckMs = nowMs;
        if (!NimBLEDevice::getAdvertising()->isAdvertising())
            startAdvertising();
    }
    if (gDropAtMs && (outUsed() == 0 || (int32_t)(nowMs - gDropAtMs) >= 0))
        dropNow();
    if (!bleConnected())
    {
        if (!gConnected)
            outClear();
        return;
    }
    const uint32_t now = millis();
    if (outUsed() == 0 || now - gLastSendMs < BLE_SEND_PERIOD_MS)
        return;
    gLastSendMs = now;

    uint8_t chunk[244];
    size_t max = gMtu > 3 ? gMtu - 3 : 20;
    if (max > sizeof(chunk))
        max = sizeof(chunk);
    // Peek, send, and only then drop the bytes from the buffer: when the
    // stack has no free buffers (phone slower than us), the same chunk is
    // sent again next time instead of being lost, which used to cut lines.
    size_t n = 0;
    size_t t = gOutTail;
    while (n < max && t != gOutHead)
    {
        chunk[n++] = gOut[t];
        t = (t + 1) % BLE_OUT_BUFFER;
    }
    struct os_mbuf *om = ble_hs_mbuf_from_flat(chunk, n);
    if (!om)
    {
        ++gNotifyFails;
        return;
    }
    if (ble_gatts_notify_custom(gConnHandle, gTx->getHandle(), om) != 0) // consumes om in all cases
    {
        ++gNotifyFails;
        return;
    }
    gOutTail = t;
}
