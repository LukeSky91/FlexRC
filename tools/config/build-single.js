// Builds one self-contained HTML file from index.html + css/ + js/
// (for phones, where a page opened from a file cannot load its css/js files).
// Usage: node tools/config/build-single.js  ->  tools/config/dist/flexrc-config.html
"use strict";
const fs = require("fs");
const path = require("path");

const dir = __dirname;
let html = fs.readFileSync(path.join(dir, "index.html"), "utf8");

html = html.replace(/<link rel="stylesheet" href="([^"]+)">/g, (_, href) =>
  "<style>\n" + fs.readFileSync(path.join(dir, href), "utf8") + "</style>");
html = html.replace(/<script src="([^"]+)"><\/script>/g, (_, src) =>
  "<script>\n" + fs.readFileSync(path.join(dir, src), "utf8") + "</script>");

fs.mkdirSync(path.join(dir, "dist"), { recursive: true });
const out = path.join(dir, "dist", "flexrc-config.html");
fs.writeFileSync(out, html);
console.log("wrote " + out);

// Same file for the Android app (tools/flexrc_app/assets), if the app project is there
const appAssets = path.join(dir, "..", "flexrc_app", "assets");
if (fs.existsSync(appAssets)) {
  fs.copyFileSync(out, path.join(appAssets, "flexrc-config.html"));
  console.log("copied to " + path.join(appAssets, "flexrc-config.html"));
}
