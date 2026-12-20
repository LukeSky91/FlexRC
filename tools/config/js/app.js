// FlexRC config page: Start-up: browser check, tabs, connect button, console, page close.
"use strict";

if (!("serial" in navigator)) { $("btnConnect").disabled = true; $("btnConnectAll").disabled = true; }
if (!("usb" in navigator)) $("btnUsb").disabled = true;
if (!IN_APP && !("serial" in navigator) && !("bluetooth" in navigator)) $("nosupport").classList.remove("hidden");

// ---------- tabs ----------
document.querySelectorAll("nav button").forEach((b) => b.onclick = () => {
  document.querySelectorAll("nav button").forEach((x) => x.classList.toggle("active", x === b));
  $("tab-dash").classList.toggle("hidden", b.dataset.tab !== "dash");
  $("tab-log").classList.toggle("hidden", b.dataset.tab !== "log");
  if (b.dataset.tab === "log") { fitLog(); $("log").scrollTop = $("log").scrollHeight; } // lines added while hidden
});

// ---------- buttons ----------
$("btnConnect").onclick = () => connected ? disconnect() : connect(false);
$("btnConnectAll").onclick = () => { if (!connected) connect(true); };
$("btnUsbReset").onclick = async () => {
  if (!(port instanceof UsbSerialPort)) return;
  log("→ reset ESP (RTS), po chwili połącz ponownie", "tx");
  try { await port.hardReset(); } catch (e) { log("! reset: " + e.message, "bad"); }
};
$("btnUsb").onclick = () => { if (!connected) connectUsb(false); };
$("btnApp").onclick = () => { if (!connected) connectApp(); };
$("btnBleRe").onclick = () => { if (!connected) connectBleAgain(); };
$("btnBleOff").onclick = () => {
  if (confirm("Wyłączyć Bluetooth w ESP do restartu? Połączenie się zerwie; ESP włączy BT znów po odłączeniu i podłączeniu zasilania.")) send("ble off");
};
$("calArm").onchange = () => setUi(); // locking does not move the servo
$("btnBle").onclick = () => { if (!connected) connectBle(false); };
$("btnBleAll").onclick = () => { if (!connected) connectBle(true); };
logSerialDiag();

$("btnClear").onclick = () => { $("log").textContent = ""; };
$("btnSend").onclick = () => { const v = $("cmd").value.trim(); if (v) { send(v); $("cmd").value = ""; } };
$("cmd").onkeydown = (e) => { if (e.key === "Enter") $("btnSend").onclick(); };
window.addEventListener("beforeunload", () => { if (connected) { send("t 0"); send("stream off"); } });
if ("usb" in navigator) navigator.usb.addEventListener("disconnect", (e) => {
  if (connected && port && port.device === e.device) { log("! urządzenie USB odłączone", "bad"); disconnect(); }
});
if ("serial" in navigator) navigator.serial.addEventListener("disconnect", () => { if (connected) { log("! urządzenie odłączone", "bad"); disconnect(); } });
// Log tab fills the rest of the screen; only the log itself scrolls.
function fitLog() {
  const el = $("log");
  if ($("tab-log").classList.contains("hidden")) return;
  const top = el.getBoundingClientRect().top + window.scrollY;
  const below = $("logCtl").offsetHeight + 12;
  el.style.height = Math.max(160, window.innerHeight - top - below) + "px";
  const extra = document.scrollingElement.scrollHeight - window.innerHeight; // margins/padding not counted above
  if (extra > 0) el.style.height = Math.max(160, el.offsetHeight - extra) + "px";
}
window.addEventListener("resize", fitLog);
$("adv").addEventListener("toggle", fitLog);
setUi(); // initial button state (primary button per platform)
