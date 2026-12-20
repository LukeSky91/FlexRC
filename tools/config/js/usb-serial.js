// FlexRC config page: USB CDC-ACM serial port over WebUSB.
// Fallback for Chrome on Android, where Web Serial lists no USB devices.
// Mimics the parts of SerialPort that serial.js uses: open(), readable, writable, close(), getInfo().
// No external libraries.
"use strict";

const CDC_CLASS_COMM = 0x02;
const CDC_CLASS_DATA = 0x0a;
const CDC_SET_LINE_CODING = 0x20;
const CDC_SET_CONTROL_LINE_STATE = 0x22;

class UsbSerialPort {
  constructor(device) {
    this.device = device;
    this.readable = null;
    this.writable = null;
    this.commIf = null;
    this.dataIf = null;
    this.epIn = null;
    this.epOut = null;
    this.packetIn = 64;
    this.closing = false;
    this.stats = { tx: 0, rx: 0, outs: 0, inStatus: "-", rawLogged: 0 };
    this.statsTimer = null;
  }

  // all = true: no vendor filter
  static async request(all) {
    const device = await navigator.usb.requestDevice({ filters: all ? [] : [{ vendorId: 0x303a }] });
    return new UsbSerialPort(device);
  }

  getInfo() {
    return { usbVendorId: this.device.vendorId, usbProductId: this.device.productId };
  }

  describe() {
    const h = (n) => "0x" + n.toString(16).padStart(4, "0");
    return `${this.device.productName || "?"} (${this.device.manufacturerName || "?"}), VID ${h(this.device.vendorId)} PID ${h(this.device.productId)}, ` +
      `interfejs komunikacyjny ${this.commIf === null ? "brak" : this.commIf}, danych ${this.dataIf}, EP IN ${this.epIn} OUT ${this.epOut}`;
  }

  findInterfaces() {
    const cfg = this.device.configuration;
    for (const itf of cfg.interfaces) {
      for (const alt of itf.alternates) {
        if (alt.interfaceClass === CDC_CLASS_COMM && this.commIf === null) this.commIf = itf.interfaceNumber;
        if (alt.interfaceClass === CDC_CLASS_DATA && this.dataIf === null) {
          const inEp = alt.endpoints.find((e) => e.direction === "in" && e.type === "bulk");
          const outEp = alt.endpoints.find((e) => e.direction === "out" && e.type === "bulk");
          if (inEp && outEp) {
            this.dataIf = itf.interfaceNumber;
            this.epIn = inEp.endpointNumber;
            this.epOut = outEp.endpointNumber;
            this.packetIn = inEp.packetSize || 64;
          }
        }
      }
    }
    if (this.dataIf === null) throw new Error("urządzenie nie ma interfejsu CDC Data z endpointami bulk");
  }

  async control(request, value, data) {
    if (this.commIf === null) return;
    const setup = { requestType: "class", recipient: "interface", request, value, index: this.commIf };
    const r = await this.device.controlTransferOut(setup, data);
    if (r.status !== "ok") throw new Error("control transfer 0x" + request.toString(16) + ": " + r.status);
  }

  // Everything the browser reports about the device, before any claim (phone diagnostics).
  logDescriptors() {
    const d = this.device;
    const h = (n) => "0x" + n.toString(16).padStart(2, "0");
    log(`USB: ${d.productName || "?"} (${d.manufacturerName || "?"}), VID ${h(d.vendorId)} PID ${h(d.productId)}, ` +
      `konfiguracja ${d.configuration ? d.configuration.configurationValue : "brak"} z ${d.configurations.length}`);
    if (!d.configuration) return;
    for (const itf of d.configuration.interfaces) {
      const alts = itf.alternates.map((a) =>
        `alt ${a.alternateSetting} klasa ${h(a.interfaceClass)}/${h(a.interfaceSubclass)}/${h(a.interfaceProtocol)} EP [` +
        a.endpoints.map((e) => `${e.endpointNumber} ${e.direction} ${e.type}`).join(", ") + "]").join("; ");
      log(`  interfejs ${itf.interfaceNumber}${itf.claimed ? " (zajęty)" : ""}: ${alts}`);
    }
  }

  async claim(n, what) {
    try {
      await this.device.claimInterface(n);
      log(`  claim interfejsu ${n} (${what}): OK`);
      return true;
    } catch (e) {
      log(`! claim interfejsu ${n} (${what}): ${e.name} – ${e.message}`, "bad");
      return false;
    }
  }

  async claimAll() {
    let ok = await this.claim(this.dataIf, "CDC Data");
    if (this.commIf !== null && this.commIf !== this.dataIf) await this.claim(this.commIf, "CDC komunikacja");
    return ok;
  }

  async open({ baudRate = 115200 } = {}) {
    const d = this.device;
    await d.open();
    if (d.configuration === null) await d.selectConfiguration(1);
    this.logDescriptors();
    this.findInterfaces();
    if (!(await this.claimAll())) {
      log("  reset urządzenia USB i ponowna próba…");
      try {
        await d.reset();
        if (d.configuration === null) await d.selectConfiguration(1);
      } catch (e) { log("! reset USB: " + e.name + " – " + e.message, "bad"); }
      if (!(await this.claimAll())) {
        try { await d.close(); } catch (e) {}
        throw new Error("nie można przejąć interfejsu CDC Data " + this.dataIf +
          " (inna aplikacja albo sterownik Androida trzyma port; zamknij Serial USB Terminal, odłącz i podłącz ESP)");
      }
    }

    // 115200 8N1. Then DTR=1, RTS=0 once: on the ESP32-C3 USB Serial/JTAG a reset
    // needs RTS, so this only tells the chip a terminal is open. Never toggle RTS here.
    const lc = new ArrayBuffer(7);
    const v = new DataView(lc);
    v.setUint32(0, baudRate, true);
    v.setUint8(4, 0); // 1 stop bit
    v.setUint8(5, 0); // no parity
    v.setUint8(6, 8); // 8 data bits
    try {
      await this.control(CDC_SET_LINE_CODING, 0, lc);
      await this.control(CDC_SET_CONTROL_LINE_STATE, 0x01, undefined); // bit0 DTR=1, bit1 RTS=0
    } catch (e) {
      log("! ustawienie linii USB: " + e.message + " (próbuję dalej)", "bad");
    }

    log(`  odczyt: transferIn(EP ${this.epIn}, ${this.packetIn}), zapis: transferOut(EP ${this.epOut})`);
    const self = this;
    // Every 2 s until the first byte arrives, then once: shows whether anything flows at all.
    this.statsTimer = setInterval(() => {
      const st = self.stats;
      log(`USB: wysłano ${st.tx} B, odebrano ${st.rx} B, ostatni transferIn: ${st.inStatus}`);
      if (st.rx > 0) { clearInterval(self.statsTimer); self.statsTimer = null; }
      else if (st.tx > 0) log("  brak danych z ESP: jeśli trwa, kliknij „Reset ESP” w zakładce Log albo odłącz i podłącz kabel", "bad");
    }, 2000);
    this.readable = new ReadableStream({
      async pull(ctrl) {
        for (;;) {
          if (self.closing) { ctrl.close(); self.readable = null; return; }
          let r;
          try {
            r = await self.device.transferIn(self.epIn, self.packetIn);
            self.stats.inStatus = r.status + (r.data ? " " + r.data.byteLength + " B" : "");
          } catch (e) {
            self.stats.inStatus = "błąd: " + e.message;
            if (!self.closing) log("! transferIn: " + e.name + " – " + e.message, "bad");
            self.readable = null;
            ctrl.error(e);
            return;
          }
          if (r.status === "stall") { await self.device.clearHalt("in", self.epIn); continue; }
          if (r.data && r.data.byteLength) {
            self.stats.rx += r.data.byteLength;
            if (self.stats.rawLogged < 3) {
              self.stats.rawLogged++;
              const txt = new TextDecoder().decode(new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength));
              log("USB surowe: " + JSON.stringify(txt.slice(0, 200)));
            }
            ctrl.enqueue(new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength));
            return;
          }
        }
      },
      cancel() { self.closing = true; }
    });
    this.writable = new WritableStream({
      async write(chunk) {
        const r = await self.device.transferOut(self.epOut, chunk);
        self.stats.tx += r.bytesWritten || 0;
        if (self.stats.outs++ < 3) log(`USB transferOut: ${r.status}, ${r.bytesWritten} B`);
        if (r.status !== "ok") throw new Error("transferOut: " + r.status);
      }
    });
  }

  // Normal reset into the application (like esptool hard reset): DTR=0 RTS=1, 100 ms, DTR=0 RTS=0.
  // The C3 re-enumerates afterwards, so the page loses the connection and you connect again.
  async hardReset() {
    await this.control(CDC_SET_CONTROL_LINE_STATE, 0x02, undefined); // RTS=1, DTR=0
    await new Promise((r) => setTimeout(r, 100));
    await this.control(CDC_SET_CONTROL_LINE_STATE, 0x00, undefined); // RTS=0, DTR=0
  }

  async close() {
    this.closing = true;
    if (this.statsTimer) { clearInterval(this.statsTimer); this.statsTimer = null; }
    try { if (this.commIf !== null) await this.control(CDC_SET_CONTROL_LINE_STATE, 0x00, undefined); } catch (e) {}
    for (const n of [this.dataIf, this.commIf]) {
      if (n === null) continue;
      try { await this.device.releaseInterface(n); } catch (e) {}
    }
    try { await this.device.close(); } catch (e) {}
    this.readable = this.writable = null;
  }
}
