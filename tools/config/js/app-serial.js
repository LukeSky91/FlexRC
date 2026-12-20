// FlexRC config page: serial port inside the FlexRC Android app (tools/flexrc_app).
// The app shows this page in a WebView and talks to the ESP over USB natively
// (usb_serial plugin, which detaches Android's own CDC driver; Chrome cannot).
// Bridge: page -> app: FlexApp.postMessage(JSON {op: "open"|"write"|"close", b64})
//         app -> page: window.flexAppEvent({ev: "open"|"data"|"close"|"error", ...})
// Mimics the parts of SerialPort that serial.js uses: open(), readable, writable, close(), getInfo().
"use strict";

const IN_APP = typeof window.FlexApp !== "undefined";

const appBridge = { pending: null, port: null };

window.flexAppEvent = (e) => {
  const p = appBridge.port;
  if (e.ev === "open" && appBridge.pending) {
    const { resolve, reject } = appBridge.pending;
    appBridge.pending = null;
    if (e.ok) { if (p) p.name = e.name || "USB"; resolve(); }
    else reject(new Error(e.msg || "nie udało się otworzyć USB"));
  } else if (e.ev === "data" && p && p.ctrl) {
    const bin = atob(e.b64);
    const u = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) u[i] = bin.charCodeAt(i);
    p.ctrl.enqueue(u);
  } else if (e.ev === "close" && p && p.ctrl) {
    try { p.ctrl.error(new Error(e.msg || "USB odłączone")); } catch (x) {}
    p.ctrl = null;
  } else if (e.ev === "log") {
    log("aplikacja: " + e.msg);
  }
};

function b64(u8) {
  let s = "";
  for (let i = 0; i < u8.length; i++) s += String.fromCharCode(u8[i]);
  return btoa(s);
}

class AppSerialPort {
  constructor() { this.ctrl = null; this.readable = null; this.writable = null; this.name = "USB"; }

  static async request() { return new AppSerialPort(); }

  getInfo() { return { app: this.name }; }

  describe() { return this.name + " (USB w aplikacji)"; }

  async open({ baudRate = 115200 } = {}) {
    appBridge.port = this;
    await new Promise((resolve, reject) => {
      appBridge.pending = { resolve, reject };
      FlexApp.postMessage(JSON.stringify({ op: "open", baud: baudRate }));
    });
    const self = this;
    this.readable = new ReadableStream({
      start(ctrl) { self.ctrl = ctrl; },
      cancel() { self.ctrl = null; }
    });
    this.writable = new WritableStream({
      write(chunk) { FlexApp.postMessage(JSON.stringify({ op: "write", b64: b64(chunk) })); }
    });
  }

  async close() {
    try { FlexApp.postMessage(JSON.stringify({ op: "close" })); } catch (e) {}
    if (this.ctrl) { try { this.ctrl.close(); } catch (e) {} }
    this.ctrl = null;
    this.readable = this.writable = null;
    if (appBridge.port === this) appBridge.port = null;
  }
}
