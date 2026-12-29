// Page test in a real browser without a window (Chrome or Edge, own empty profile). Needs Node 22 or newer, nothing to install.
//   node installer/test_page.mjs http://127.0.0.1:8797/?t=TOKEN [browser program] [folder for pictures]
// The server must run with --demo. Only reads the simulated head unit, changes nothing on it, except the language section, which loads its own simulated app sets. Exit 2 = no browser found (nothing tested).
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const url = process.argv[2], pictures = process.argv[4];
const places = [process.argv[3], process.env.OWL_BROWSER, "C:/Program Files/Google/Chrome/Application/chrome.exe", "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe",
  "C:/Program Files/Microsoft/Edge/Application/msedge.exe", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", "/usr/bin/google-chrome", "/usr/bin/chromium"];
const browser = places.find((p) => p && fs.existsSync(p));
if (!browser || typeof WebSocket === "undefined") { console.log("no browser found"); process.exit(2); }

let fails = 0;
const check = (name, ok, extra = "") => { console.log(`${ok ? "PASS" : "FAIL"}  ${name} ${ok ? "" : extra}`); if (!ok) fails++; };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const profile = fs.mkdtempSync(path.join(os.tmpdir(), "owlpage-"));
const child = spawn(browser, ["--headless=new", "--remote-debugging-port=0", "--user-data-dir=" + profile, "--no-first-run", "--no-default-browser-check", "--window-size=1440,1000", "about:blank"], { stdio: "ignore" });

try {
  const portFile = path.join(profile, "DevToolsActivePort");
  for (let i = 0; i < 150 && !(fs.existsSync(portFile) && fs.readFileSync(portFile, "utf8").includes("\n")); i++) await sleep(100);
  const port = fs.readFileSync(portFile, "utf8").split("\n")[0];
  const target = (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).find((x) => x.type === "page");
  const ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let id = 0; const wait = new Map(), errors = [];
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id) { wait.get(d.id)(d); wait.delete(d.id); }
    if (d.method === "Runtime.exceptionThrown") errors.push(d.params.exceptionDetails.exception?.description || d.params.exceptionDetails.text);
  };
  const send = (method, params = {}) => new Promise((r) => { wait.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  const js = async (code) => {
    const r = await send("Runtime.evaluate", { expression: code, returnByValue: true, awaitPromise: true });
    if (r.result.exceptionDetails) throw new Error(r.result.exceptionDetails.exception?.description + "\nin: " + code);
    return r.result.result.value;
  };
  const until = async (code) => { for (let i = 0; i < 300; i++) { if (await js(code)) return true; await sleep(100); } return false; };
  const ready = "document.readyState === 'complete' && !!document.querySelector('#groups .app')";
  const open = async (language) => {
    await send("Emulation.setUserAgentOverride", { userAgent: await js("navigator.userAgent"), acceptLanguage: language });
    await send("Page.navigate", { url: "about:blank" }); await sleep(150);
    await send("Page.navigate", { url }); await until(ready); await sleep(200);
  };
  const text = (sel) => js(`(document.querySelector(${JSON.stringify(sel)}) || {}).textContent`);
  const click = (sel) => js(`document.querySelector(${JSON.stringify(sel)}).click()`);
  const forget = () => js("localStorage.clear(); document.cookie = 'owllang=; max-age=0; path=/'");
  const T = (l, k) => js(`LANG[${JSON.stringify(l)}][${JSON.stringify(k)}]`);
  const shot = async (name) => { if (pictures) { const r = await send("Page.captureScreenshot", { format: "png", captureBeyondViewport: true }); fs.writeFileSync(path.join(pictures, name + ".png"), Buffer.from(r.result.data, "base64")); } };
  // every text a person can see or hear, without the log and the values that are the same in all languages
  const leftovers = () => js(`(function () { var s = document.body.innerText + [...document.querySelectorAll("[title],[aria-label]")].map(function (e) { return e.title + " " + e.getAttribute("aria-label"); }).join(" ");
    return (s.match(/\\{\\w+[|}]|\\b(?:page|log|common|col|conn|compat|have|pause|apps|plan|copies|tools|core|unit|nrc|val)\\.[a-z_]+\\b/g) || []).join(" "); })()`);
  await send("Runtime.enable"); await send("Page.enable");

  // ---- first language
  for (const [asked, want] of [["de-DE", "en"], ["tr-TR", "tr"], ["ru-RU", "ru"]]) {
    await open(asked); await forget(); await open(asked);
    check(`browser language ${asked}: page starts in ${want}`, await js("document.documentElement.lang") === want && await text("#b-check") === await T(want, "conn.check"), await text("#b-check"));
  }

  // ---- switching at once, and the choice is remembered
  await forget(); await open("en-US");
  const seen = {};
  for (const l of ["en", "tr", "ru"]) { await click(`[data-lang=${l}]`); seen[l] = [await text("#b-check"), await text("#count"), await text(".foot"), await js("document.querySelector('#groups input.slot').title"), await text("#groups .desc")]; }
  check("switching changes captions, counters, footer, tooltips and app descriptions", [0, 1, 2, 3, 4].every((i) => new Set([seen.en[i], seen.tr[i], seen.ru[i]]).size === 3), JSON.stringify(seen));
  await open("en-US");
  check("the choice is remembered after a reload", await js("document.documentElement.lang") === "ru");
  await js("localStorage.clear()"); await open("en-US");
  check("...also when only the cookie is left (the program uses another port at every start)", await js("document.documentElement.lang") === "ru");

  // ---- the page state survives a switch; the log stays English
  await click("[data-lang=en]"); await click("#b-check"); await until("!document.querySelector('#b-check').disabled");
  check("check passes", (await js("document.querySelector('#st-check').className")).includes("ok"), await text("#st-check"));
  await click('[data-pick="none"]'); await click("#pick-LaunchOwl");
  await js("(function () { var s = document.querySelector('#pick-LaunchOwl').closest('.app').querySelector('input.slot'); s.value = 222; s.dispatchEvent(new Event('change')); })()");
  await click("#b-apply");
  const state = () => js(`JSON.stringify([document.querySelector("#b-yes").hidden, document.querySelector("#b-apply").hidden, document.querySelector("#plan").className, document.querySelector("#log").textContent,
    [...document.querySelectorAll("#groups input[type=checkbox]")].map(function (c) { return c.checked; }), [...document.querySelectorAll("#groups input.slot")].map(function (c) { return c.value; }), document.querySelectorAll("#have .have").length])`);
  const before = await state(), ask = [];
  await shot("en");
  for (const l of ["tr", "ru"]) {
    await click(`[data-lang=${l}]`);
    ask.push(await state() === before && await text("#st-apply") === await T(l, "plan.ask") && (await text("#st-check")).startsWith(await T(l, "conn.match")));
    check(`${l}: no key name or open placeholder is visible`, await leftovers() === "", await leftovers());
    await shot(l);
  }
  check("ticks, slot, open question, results and the English log survive the switch", ask.every(Boolean) && /framework gate: OK/.test(await text("#log")), before.slice(0, 200));
  await click("#b-no"); await click('[data-pick="none"]');

  // ---- the core's report in the page's language
  await click("#b-compat"); await until("!document.querySelector('#b-compat').disabled");
  const rows = {};
  for (const l of ["en", "tr", "ru"]) { await click(`[data-lang=${l}]`); rows[l] = await js("[...document.querySelectorAll('#compat > div')].map(function (r) { return r.textContent; })"); }
  check("compatibility report: one line per app, translated, status translated", rows.en.length >= 10 && rows.en.every((r, i) => r !== rows.tr[i] && r !== rows.ru[i] && rows.tr[i] !== rows.ru[i]) && await text("#st-compat") === await T("ru", "compat.done"), JSON.stringify(rows));
  await click("[data-lang=tr]"); await click("#b-xtest");
  check("the xDrive question is shown before anything is sent", await text("#st-compat") === await T("tr", "compat.xask") && !(await js("document.querySelector('#b-xyes').hidden")));
  await shot("tr-compat"); await click("#b-xno");

  // ---- every fixed verdict of the core: known, complete (the English rebuild equals the core's sentence) and translated
  const samples = [
    "paramiko is not installed. Run:  py -m pip install paramiko",
    "could not reach 169.254.1.1:22 (timed out via unbound).\n  - Is SSH enabled (Bavarian client, re-locks each reboot)?\n  - ENET cable in?  - Right head-unit IP?\n  (If your PC has several 169.254.x.x adapters, pass --bind <your-ENET-169.254-ip>.)",
    "could not open SSH to 169.254.1.1 (Authentication failed.).\n  - Is SSH enabled (Bavarian client, re-locks each reboot)?\n  - ENET cable in?  - Right head-unit IP?\n  If it's an algorithm/handshake error, tell me the message and I'll pin the legacy algos.",
    "head unit did not report 'QNX ... 6.5.0 ... armle'. This is not an NBT Evo head unit (an EntryNav2 or\n  iDrive 7 unit needs a different build of the apps, which does not exist yet).",
    "could not read libAppFramework.A.so from the head unit (/net/hu-omap/lib). Without it the apps cannot be matched to this car.",
    "this head unit has a different framework version (N18032I, N18092I) than the one these apps were built and tested\n  on (Y21432J / T21424I). They are expected to load, but that is unproven. To try it as an early beta, allow it\n  explicitly (page: Connection settings; command line: --allow-other-framework).",
    "this head unit's framework is not a known NBT Evo version. Do NOT install.\n  (Send the log; override only if you are certain: --skip-gate.)",
    "this head unit has a 800x480 screen. The apps are laid out for the wide screens (1280x480, 1440x540,\n  1920x720); a layout for this narrower screen does not exist yet.",
    "no diagbridge found under /net/x/Plugins - install the apps first", "backup of ShiftDeck: cannot list /net/x", "backup of ShiftDeck: a b.so came back as 5 bytes, the head unit says 9. Nothing was removed.",
    "backup of ShiftDeck found no files. Nothing was removed.", "saved copy has a file name this installer will not send: x$.so", "not a saved app folder: C:\\x\\y", "C:\\x y\\z has no .manifest file, so it is not an app folder",
    "ShiftDeck is already on the head unit. Remove it first (a copy is saved), then restore this one.",
    "menu slot conflict: ShiftDeck (saved copy) and SportOwl (on the head unit) both use menu slot 127. Remove SportOwl first.",
    "mkdir for ShiftDeck failed: no space", "upload SportOwl/lib.so failed: no space", "verify FAILED for SportOwl/lib.so (got 5 bytes, sent 9)", "the restart counter could not be written",
    "menu slot conflict. Remove the other app or leave ours out:\n  SportOwl and ShiftDeck (on the head unit) both use menu slot 127\n  SportOwl and TrackOwl (both being installed) both use menu slot 127",
    "menu slot for SportOwl must be a number from 100 to 999, got '7'", "cannot change the menu slot: expected one connector id in the manifest, found 2", "source folder not found: C:\\x",
    "the Turkish apps are not in this installer (folder not found: C:\\x\\apps-tr). Nothing was changed.", "the apps in C:\\x are marked as language 'ru', not 'tr'. Nothing was changed.",
    "not in C:\\x\\apps: Foo, Bar\n  available: HealthOwl, SportOwl",
    "the car's gateway does not answer (no car found on the network cable).\n  - ENET cable in the OBD port and in this computer?\n  - Ignition on?\n  - If it still fails, choose the right network adapter in the connection settings.",
    "the engine unit does not answer. Switch the ignition on and run the check again.", "lost contact with the car (the gateway closed the connection).", "lost contact with the car (unexpected data from the gateway).",
    "nothing to do: no app is selected for install or removal", "no app selected", "no saved copy selected", "another step is still running",
    "NOT POSSIBLE: this stability control does not report a drive mode. Nothing was sent.", "NOT STARTED: the car must stand still with the selector in Park. Nothing was sent.",
    "THE SWITCH WORKS over the cable on this car. If the app on the head unit still fails, the head unit's own\n    cable-free link is what refuses the command.",
    "THE STABILITY CONTROL ITSELF REFUSES the command on this car (last answer: NRC 22 conditions not correct).\n    The head unit is not the cause.\n    The engine is running. On most cars the switch is accepted only with the engine off:\n    switch the engine off, ignition on, and run this test again.",
    "THE STABILITY CONTROL ITSELF REFUSES the command on this car (last answer: stopped: the car is no longer at 0 km/h in Park).\n    The head unit is not the cause. Please send this report.",
    "NOT CONFIRMED (no answer). Please send this report.", "NOT CONFIRMED (accepted). Please send this report.", "no connection to 169.254.1.1:6801 (timed out)",
    "without: AFR, g-meter, acceleration, g-meter, cornering, gear", "this car does not deliver boost, front axle torque", "no clear answer for engine speed; run the check again with the engine running",
    "the drive mode cannot be read (stability control 22DBE1: NRC 31 not known to this unit)", "xDrive Owl, live page", "xDrive Owl, switch"];
  const bad = await js(`(function () { var out = [], flat = function (s) { return s.replace(/\\s+/g, " ").trim(); }, all = ${JSON.stringify(samples)};
    ["en", "tr", "ru"].forEach(function (l) { document.querySelector("[data-lang=" + l + "]").click(); all.forEach(function (s) { var r = OWL.rules(s);
      if (r === null || (l === "en" ? flat(r) !== flat(s) : flat(r) === flat(s))) out.push(l + ": " + s + " => " + r);
      if (l !== "en" && r && /\\b(the|this|and|not|car)\\b/.test(r)) out.push(l + " still English in: " + r); }); }); return out; })()`);
  check(`all ${samples.length} sample verdicts of the installer core are recognised in full and translated`, bad.length === 0, "\n" + bad.join("\n"));
  check("an unknown core message is shown as it came", await js("OWL.core('something new happened') === 'something new happened'"));

  // ---- the apps in three languages: the page language decides which build is installed
  const hash = async (h) => { await send("Page.navigate", { url: "about:blank" }); await sleep(150); await send("Page.navigate", { url: url + h }); await until(ready); await sleep(200); };
  const checkCar = async () => { await click("#b-check"); await until("!document.querySelector('#b-check').disabled"); };
  const N = await js("document.querySelectorAll('#groups .app').length");
  const tags = (l, k) => js(`[...document.querySelectorAll("#have .tag")].filter(function (e) { return e.textContent === LANG[${JSON.stringify(l)}][${JSON.stringify(k)}]; }).length`);
  const picked = () => js("document.querySelectorAll('#groups input[type=checkbox]:checked').length"), plan = () => text("#plan"), note = () => js("!!document.querySelector('#lang-note')");
  if (await js(`fetch("/api/info", { headers: { "X-Token": new URLSearchParams(location.search).get("t") } }).then(function (r) { return r.json(); }).then(function (i) { return i.languages.length === 3; })`)) {
    await click("[data-lang=en]"); await hash("#demo-tr"); await checkCar();
    check("Turkish apps on the car, English page: every row says other language, none is foreign", await note() && await tags("en", "have.tag.language") === N && await tags("en", "have.tag.samename") === 0 && (await text("#have")).includes("in another language: Turkish."), await text("#have"));
    await shot("lang-car-tr-page-en");
    await click('[data-pick="new"]');
    check("...'Only what is missing or older' ticks them all, the plan names the language and the change", await picked() === N && (await plan()).includes(await T("en", "plan.lang") + "English") && (await plan()).includes("Sport Owl (now Turkish)"), await plan());
    await click("[data-lang=ru]");
    check("...switching the page changes what would be installed, without a new check", (await plan()).includes(await T("ru", "plan.lang") + "русский") && await tags("ru", "have.tag.language") === N, await plan());
    await shot("lang-car-tr-page-ru");
    await click("[data-lang=tr]"); await click('[data-pick="new"]');
    check("...in Turkish nothing is left to change", !(await note()) && await tags("tr", "have.tag.current") === N && await picked() === 0);
    await click("[data-lang=ru]"); await click("#pick-LaunchOwl");
    check("...apps that would stay in another language are named", (await plan()).includes("Останутся на другом языке:") && !(await js("document.querySelector('#b-apply').disabled")), await plan());
    await click("#b-apply"); await click("[data-lang=en]"); await click("[data-lang=ru]"); await click("#b-yes"); await until("!document.querySelector('#b-check').disabled");
    check("...installing sends the page's language and the list follows", /Language of the apps: Russian/.test(await text("#log")) && (await js("document.querySelector('#st-apply').className")).includes("ok") && await tags("ru", "have.tag.current") === 1 && await tags("ru", "have.tag.language") === N - 1, await text("#log"));
    await hash("#demo-mixed"); await click("[data-lang=tr]"); await checkCar();
    check("mixed languages on the car: some rows fit, the others are named", await note() && await tags("tr", "have.tag.current") > 0 && await tags("tr", "have.tag.language") > 0 && await tags("tr", "have.tag.current") + await tags("tr", "have.tag.language") === N);
    await shot("lang-car-mixed-page-tr");
    const s = await send("Page.addScriptToEvaluateOnNewDocument", { source: "var f0 = window.fetch; window.fetch = function (u, o) { return f0(u, o).then(function (r) { if (!/api.info/.test(u)) return r; return r.json().then(function (j) { j.languages = ['en']; return new Response(JSON.stringify(j)); }); }); };" });
    await hash("#demo-en"); await click("[data-lang=tr]"); await checkCar(); await click('[data-pick="new"]');
    const stopped = await js("document.querySelector('#b-apply').disabled") && await text("#st-apply") === (await T("tr", "plan.lang_missing")).replace("{lang}", "Türkçe");
    await click("[data-lang=en]");
    check("an installer without the Turkish set says so and installs nothing in Turkish", stopped && !(await note()), await text("#st-apply"));
    await send("Page.removeScriptToEvaluateOnNewDocument", { identifier: s.result.identifier }); await hash("");
  } else check("the installer holds all three app sets", false);

  // ---- narrow window
  await send("Emulation.setDeviceMetricsOverride", { width: 390, height: 800, deviceScaleFactor: 1, mobile: false });
  const wide = [];
  for (const l of ["en", "tr", "ru"]) { await click(`[data-lang=${l}]`); if (await js("document.documentElement.scrollWidth > window.innerWidth || document.querySelector('#lang').getBoundingClientRect().right > window.innerWidth")) wide.push(l); await shot(l + "-narrow"); }
  check("narrow window (390 px): the page fits in every language", wide.length === 0, wide.join(" "));
  check("no script error", errors.length === 0, errors.join("\n"));
} catch (e) {
  check("page test ran to its end", false, String(e && e.stack || e));
} finally {
  child.kill(); await sleep(500);
  try { fs.rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 300 }); } catch { }
}
console.log(fails ? `page: ${fails} FAILED` : "page: all passed");
process.exit(fails ? 1 : 0);
