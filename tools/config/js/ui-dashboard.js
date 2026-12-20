// FlexRC config page: Button states, status tiles, link age.
"use strict";

// ---------- UI ----------
function setUi() {
  $("btnConnect").textContent = connected ? "Rozłącz" : "Połącz";
  $("btnConnect").className = connected || PREFER_BLE ? "" : "primary";
  $("btnConnectAll").classList.toggle("hidden", connected);
  $("btnBle").className = (PREFER_BLE && !lastBleDevice ? "primary" : "") + (connected ? " hidden" : "");
  $("btnBleRe").classList.toggle("hidden", connected || !lastBleDevice);
  $("btnBleOff").disabled = !connected;
  $("btnBle").disabled = !("bluetooth" in navigator);
  $("btnBleAll").disabled = connected || !("bluetooth" in navigator);
  $("btnUsb").disabled = connected || !("usb" in navigator);
  if (IN_APP) { // the app WebView has no Web Serial / Web Bluetooth: only the native USB button
    $("btnApp").classList.toggle("hidden", connected);
    ["btnBle", "btnConnectAll"].forEach((id) => $(id).classList.add("hidden"));
    $("btnConnect").classList.toggle("hidden", !connected);
  }
  ["btnStop", "btnCenter", "btnAlt0", "btnGcal", "modeEsc", "modeDc", "thrArm", "btnSend"].forEach((id) => $(id).disabled = !connected);
  $("thrSlider").disabled = !connected || !$("thrArm").checked;
  $("tLinkK").textContent = !connected ? "Łącze" : (typeof BleSerialPort !== "undefined" && port instanceof BleSerialPort) ? "Łącze BT" : "Łącze USB";
  $("btnUsbReset").disabled = !(connected && port instanceof UsbSerialPort);
  if (!connected) $("calArm").checked = false; // calibration always starts locked
  $("calArm").disabled = !connected || !cal;
  const calOk = connected && !!cal && $("calArm").checked;
  ["calReset", "calSave", "calRaw", "calRawNum", "calSetMin", "calSetCtr", "calSetMax", "calRev", "calLog", "calSweep", "calCenter"]
    .forEach((id) => $(id).disabled = !calOk);
  document.querySelectorAll("#calCard button.sm").forEach((b) => b.disabled = !calOk);
  if (connected && info && !cal) { $("calPick").innerHTML = connected && info ? '<span class="note">Firmware bez kalibracji (potrzebne fw 0.4+).</span>' : ""; }
  $("devinfo").textContent = connected
    ? (info ? `${info.dev} ${info.fw} · ${info.board}` : "połączono, czekam na info…")
    : "nie połączono";
  if (!connected) { lastStatus = null; render(); }
}

function render() {
  const st = lastStatus;
  if (!st) {
    ["tBat", "tThr", "tNrf", "tI2cN", "tAge", ...SENSOR_TILES].forEach((id) => { $(id).textContent = "–"; $(id).className = "v"; });
    $("tMode").textContent = "tryb –"; $("tI2c").textContent = "MPU · BMP";
    return;
  }
  if ("imu" in st || "baro" in st) renderSensors(st);
  $("tBat").textContent = (st.bat / 1000).toFixed(2) + " V";
  $("tThr").textContent = st.thr + " %";
  $("tThr").className = "v" + (st.thr > 0 ? " warn" : "");
  $("tMode").textContent = "tryb " + st.mode.toUpperCase();
  $("tNrf").textContent = st.nrf ? "OK" : "brak";
  $("tNrf").className = "v " + (st.nrf ? "ok" : "bad");
  // I2C like the nRF24 tile: OK when both the IMU and the barometer answer
  const hasImu = st.i2c.some((d) => /^MPU/.test(d.n)), hasBaro = st.i2c.some((d) => /^BM/.test(d.n));
  const nI2c = (hasImu ? 1 : 0) + (hasBaro ? 1 : 0);
  $("tI2cN").textContent = nI2c === 2 ? "OK" : nI2c === 1 ? "1/2" : "brak";
  $("tI2cN").className = "v " + (nI2c === 2 ? "ok" : nI2c === 1 ? "warn" : "bad");
  $("tI2c").textContent = st.i2c.length ? st.i2c.map((d) => d.n).join(" · ") : "MPU · BMP";
  renderDc(st);
  if (st.thr === 0 && thrTarget > 0 && document.activeElement !== $("thrSlider")) {
    // receiver zeroed the throttle itself (timeout or STOP)
    thrTarget = 0; $("thrSlider").value = 0; $("thrVal").textContent = "0 %"; stopThrottleKeepalive();
  }
  $("modeEsc").classList.toggle("on", st.mode === "esc");
  $("modeDc").classList.toggle("on", st.mode === "dc");
  if (info) st.servo.forEach((us, i) => {
    const el = $("svus" + i); if (el) el.textContent = us + " µs";
    const sl = $("sv" + i); if (sl && document.activeElement !== sl && !(i in pendingServo)) sl.value = us;
    const sw = $("sw" + i); if (sw) sw.checked = !!st.sweep[i];
  });
}

setInterval(() => {
  if (!connected || !lastRxMs) return;
  const age = (Date.now() - lastRxMs) / 1000;
  $("tAge").textContent = age < 1 ? "na żywo" : age.toFixed(1) + " s";
  $("tAge").className = "v " + (age < 1 ? "ok" : age < 3 ? "warn" : "bad");
}, 250);
