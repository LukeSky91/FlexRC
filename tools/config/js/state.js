// FlexRC config page: Shared state and helpers. Loaded first; all files share the global scope (classic scripts, no modules: works from file://).
"use strict";

const $ = (id) => document.getElementById(id);
let port = null, writer = null, reader = null, connected = false;
let info = null, lastStatus = null, lastRxMs = 0;
let thrTarget = 0, thrKeepalive = null;
const pendingServo = {};
let servoTimer = null;

let lastBleDevice = null; // for "Połącz ponownie" without the chooser
let cal = null, calSaved = true, calSel = 0;
const US_TO_DEG = 0.09; // rough, typical servo

// Android (or no Web Serial): the Bluetooth button is the main one
const PREFER_BLE = /Android/i.test(navigator.userAgent) || !("serial" in navigator);
