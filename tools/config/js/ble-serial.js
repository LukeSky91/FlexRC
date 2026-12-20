// FlexRC config page: serial port over Bluetooth LE (Nordic UART Service), Web Bluetooth.
// Main way to connect from a phone: no cable, no Android USB drivers in the way.
// Mimics the parts of SerialPort that serial.js uses: open(), readable, writable, close(), getInfo().
"use strict";

const NUS_SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
const NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"; // we write commands here
const NUS_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"; // ESP notifies console output here
const BLE_CHUNK = 20; // safe without knowing the negotiated MTU

class BleSerialPort {
  constructor(device) {
    this.device = device;
    this.readable = null;
    this.writable = null;
    this.rx = null;
    this.tx = null;
    this.onNotify = null;
    this.onGone = null;
  }

  // all = true: every Bluetooth device nearby (diagnostics, when the filtered list is empty)
  static async request(all) {
    const device = await navigator.bluetooth.requestDevice(all
      ? { acceptAllDevices: true, optionalServices: [NUS_SERVICE] }
      : { filters: [{ namePrefix: "FlexRC" }, { services: [NUS_SERVICE] }], optionalServices: [NUS_SERVICE] });
    return new BleSerialPort(device);
  }

  getInfo() { return { ble: this.device.name || this.device.id }; }

  describe() { return `${this.device.name || "?"} (Bluetooth, Nordic UART)`; }

  async open() {
    const server = await this.device.gatt.connect();
    const svc = await server.getPrimaryService(NUS_SERVICE);
    this.rx = await svc.getCharacteristic(NUS_RX);
    this.tx = await svc.getCharacteristic(NUS_TX);

    const self = this;
    this.readable = new ReadableStream({
      start(ctrl) {
        self.onNotify = (ev) => {
          const v = ev.target.value;
          ctrl.enqueue(new Uint8Array(v.buffer.slice(v.byteOffset, v.byteOffset + v.byteLength)));
        };
        self.onGone = () => {
          self.readable = null;
          try { ctrl.error(new Error("Bluetooth rozłączony")); } catch (e) {}
        };
        self.tx.addEventListener("characteristicvaluechanged", self.onNotify);
        self.device.addEventListener("gattserverdisconnected", self.onGone);
      },
      cancel() { self.cleanup(); }
    });
    await this.tx.startNotifications();

    const noResp = typeof this.rx.writeValueWithoutResponse === "function";
    this.writable = new WritableStream({
      async write(chunk) {
        for (let i = 0; i < chunk.length; i += BLE_CHUNK) {
          const part = chunk.slice(i, i + BLE_CHUNK);
          if (noResp) await self.rx.writeValueWithoutResponse(part);
          else await self.rx.writeValue(part);
        }
      }
    });
  }

  cleanup() {
    if (this.tx && this.onNotify) this.tx.removeEventListener("characteristicvaluechanged", this.onNotify);
    if (this.onGone) this.device.removeEventListener("gattserverdisconnected", this.onGone);
    this.onNotify = this.onGone = null;
  }

  async close() {
    this.cleanup();
    try { if (this.tx) await this.tx.stopNotifications(); } catch (e) {}
    try { if (this.device.gatt.connected) this.device.gatt.disconnect(); } catch (e) {}
    this.readable = this.writable = null;
  }
}
