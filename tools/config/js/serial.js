// FlexRC config page: Web Serial: connect, disconnect, read lines, send.
"use strict";

// ---------- serial ----------
async function send(cmd) {
  if (!writer) return;
  try { await writer.write(new TextEncoder().encode(cmd + "\n")); }
  catch (e) { log("! błąd zapisu: " + e.message, "bad"); }
  if (!/^(json|stream|t |s |p )/.test(cmd)) log("→ " + cmd, "tx");
}

// all = true: no USB filter, lists every serial port the browser can see (phone diagnostics)
async function connect(all) {
  try {
    port = await navigator.serial.requestPort(all ? {} : { filters: [{ usbVendorId: 0x303a }] });
  } catch (e) {
    log("! wybór portu: " + e.name + (e.message ? " – " + e.message : ""), "bad");
    await logSerialDiag();
    return;
  }
  log("port: " + JSON.stringify(port.getInfo ? port.getInfo() : {}));
  await startSession();
}

// WebUSB path (Chrome on Android): same session, port = UsbSerialPort (usb-serial.js)
async function connectUsb(all) {
  try {
    port = await UsbSerialPort.request(all);
  } catch (e) {
    log("! wybór urządzenia USB: " + e.name + (e.message ? " – " + e.message : ""), "bad");
    port = null;
    return;
  }
  await startSession();
  if (connected) log("USB: " + port.describe());
}

// Bluetooth LE path: same session, port = BleSerialPort (ble-serial.js)
async function connectBle(all) {
  try {
    port = await BleSerialPort.request(all);
  } catch (e) {
    log("! wybór urządzenia Bluetooth: " + e.name + (e.message ? " – " + e.message : ""), "bad");
    if (e.name === "NotFoundError") log("  sprawdź: Bluetooth i lokalizacja włączone w telefonie, Chrome ma zgodę na „Urządzenia w pobliżu” i lokalizację (Ustawienia Androida → Aplikacje → Chrome → Uprawnienia), odbiornik zasilony; spróbuj też „Bluetooth: pokaż wszystkie” w zakładce Log");
    port = null;
    return;
  }
  log("Bluetooth: łączę z " + port.describe() + "…");
  await startSession();
  if (connected) lastBleDevice = port.device;
}

// Inside the Android app: native USB through the app bridge (app-serial.js)
async function connectApp() {
  port = await AppSerialPort.request();
  log("USB w aplikacji: łączę…");
  await startSession();
  if (connected) log("USB: " + port.describe());
}

async function connectBleAgain() {
  if (!lastBleDevice) return connectBle(false);
  port = new BleSerialPort(lastBleDevice);
  log("Bluetooth: łączę ponownie z " + port.describe() + "…");
  await startSession();
  if (!connected) log("  nie wyszło: odczekaj kilka sekund albo użyj „Połącz przez Bluetooth”", "bad");
}

async function startSession() {
  try { await port.open({ baudRate: 115200 }); }
  catch (e) {
    log("! nie mogę otworzyć portu: " + e.message, "bad");
    try { await port.close(); } catch (e2) {}
    port = null;
    return;
  }
  writer = port.writable.getWriter();
  connected = true;
  setUi();
  readLoop();
  await send("stream off");
  await send("info");
  await send("i2c");
  await send("nrf");
  await send("stream on");
}

async function disconnect() {
  connected = false;
  stopThrottleKeepalive();
  try { await send("c"); await send("stream off"); } catch (e) {}
  // Bluetooth: the ESP ends the link itself and goes back to advertising at once
  if (typeof BleSerialPort !== "undefined" && port instanceof BleSerialPort) {
    try { await send("ble drop"); await new Promise((r) => setTimeout(r, 300)); } catch (e) {}
  }
  try { if (reader) await reader.cancel(); } catch (e) {}
  try { if (writer) writer.releaseLock(); } catch (e) {}
  try { if (port) await port.close(); } catch (e) {}
  port = writer = reader = null; info = null;
  setUi();
}

async function readLoop() {
  const decoder = new TextDecoder();
  let buf = "";
  while (port && port.readable && connected) {
    reader = port.readable.getReader();
    try {
      for (;;) {
        const { value, done } = await reader.read();
        if (done) break;
        buf += decoder.decode(value, { stream: true });
        let i;
        while ((i = buf.indexOf("\n")) >= 0) {
          const line = buf.slice(0, i).replace(/\r$/, "");
          buf = buf.slice(i + 1);
          handleLine(line);
        }
      }
    } catch (e) {
      log("! połączenie przerwane: " + e.message, "bad");
      break;
    } finally {
      try { reader.releaseLock(); } catch (e) {}
    }
  }
  if (connected) { connected = false; setUi(); }
}

// Browser version and ports already granted to this page, for troubleshooting.
async function logSerialDiag() {
  log("przeglądarka: " + navigator.userAgent);
  log("WebUSB: " + ("usb" in navigator ? "jest" : "brak") + ", Web Bluetooth: " + ("bluetooth" in navigator ? "jest" : "brak"));
  if (!("serial" in navigator)) { log("Web Serial: brak", "bad"); return; }
  try {
    const ports = await navigator.serial.getPorts();
    log("porty z dostępem: " + (ports.length ? ports.map((p) => JSON.stringify(p.getInfo ? p.getInfo() : {})).join(", ") : "brak"));
  } catch (e) { log("! getPorts: " + e.message, "bad"); }
}
