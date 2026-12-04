// The backend runs as the core module tor_ui_backend ("backend": "module"): it
// is loaded and restricted to this app, it reaches tor_module, and tor_module
// still treats it as the Tor app. Run with `nix run .#ui-tests`.
import { readdirSync, readFileSync } from "node:fs";
import { join, resolve } from "node:path";

const root = process.env.LOGOS_QT_MCP || new URL("../result-mcp", import.meta.url).pathname;
const { test, run } = await import(resolve(root, "test-framework/framework.mjs"));

const APP = "tor_ui";
const BACKEND = `${APP}_backend`;

function sessionLog() {
  const logs = join(process.env.BASECAMP_TEST_USER_DIR, "logs");
  const file = readdirSync(logs).filter((f) => /^basecamp_.*\.log$/.test(f)).sort().pop();
  if (!file) throw new Error(`no session log in ${logs}`);
  return readFileSync(join(logs, file), "utf8");
}

// Evaluated in the context of the object, so the view's ids resolve.
async function evalOn(app, objectName, expression) {
  const match = ((await app.findByProperty("objectName", objectName)).matches ?? [])[0];
  if (!match) throw new Error(`no ${objectName}`);
  const res = await app.inspector.send("evaluate", { objectId: match.id, expression });
  if (res.error) throw new Error(res.error);
  return res.result;
}

test("backend module: the view shows the backend's answer from tor_module", async (app) => {
  let v;
  await app.waitFor(async () => {
    v = await evalOn(app, "torRoot", "root.torState");
    if (!(v && v !== "unavailable")) throw new Error(`root.torState: ${v}`);
  }, { timeout: 60000, interval: 500, description: "the backend to reach tor_module" });
});

test("backend module: loaded as a core module, restricted to the app", async () => {
  const log = sessionLog();
  const restricted = log.indexOf(`Restricted ${BACKEND} to ${APP}`);
  const loaded = log.indexOf(`Module loaded: ${BACKEND}`);
  if (restricted < 0) throw new Error("no restriction line in the session log");
  if (loaded < 0) throw new Error("no load line for the backend in the session log");
  if (restricted > loaded) throw new Error("the backend was loaded before its restriction");
});

test("backend module: no ui-host deprecation for the app", async () => {
  const hit = sessionLog().split("\n").find((l) => l.includes("DEPRECATED") && l.includes(APP));
  if (hit) throw new Error(`deprecation logged: ${hit}`);
});

test("backend module: no stopped panel", async (app) => {
  const res = await app.findByProperty("objectName", "appStopped.root");
  const shown = (res.matches ?? []).filter((m) => m.visible !== false);
  if (shown.length) throw new Error("the app's stopped panel is shown");
});

// tor_module answers usage(), settings(), log_tail(), set_socks(), reconnect() and
// forget_data() to the Tor app alone, by its caller name.
test("backend module: tor_module answers the Tor app's own calls", async (app) => {
  await app.waitFor(async () => {
    const usage = await evalOn(app, "torRoot", "root.usageRead");
    const socks = await evalOn(app, "torRoot", "root.socks !== null");
    if (usage !== true || socks !== true) {
      const err = await evalOn(app, "torRoot", "root.backend.lastError");
      throw new Error(`usage read: ${usage}, settings read: ${socks}, lastError: "${err}"`);
    }
  }, { timeout: 30000, interval: 500, description: "usage() and settings() to answer" });
});

// Opening the Tor app is not an app asking for Tor: with no app set to use it,
// Tor stays idle and makes no connection, and the app is not listed as using it.
test("backend module: opening the app leaves Tor idle", async (app) => {
  await app.waitFor(async () => {
    const s = await evalOn(app, "torRoot", "root.torState");
    if (s !== "idle") throw new Error(`root.torState: ${s}`);
  }, { timeout: 30000, interval: 500, description: "Tor to settle idle" });
  await new Promise((r) => setTimeout(r, 5000));
  const s = await evalOn(app, "torRoot", "root.torState");
  if (s !== "idle") throw new Error(`Tor left idle with no app asking: ${s}`);
  const listed = await evalOn(app, "torRoot", "JSON.stringify(root.apps.map(function (a) { return a.module }))");
  if (listed !== "[]") throw new Error(`listed as using Tor: ${listed}`);
});

// Two clients for one dependency each mint a token, and the dependency keeps
// one per caller: the other's calls are refused.
test("backend module: no call refused for a stale token", async () => {
  const hit = sessionLog().split("\n").find((l) => /auth token not recognized|rejecting unauthorized call/.test(l));
  if (hit) throw new Error(`refused: ${hit}`);
});

run();
