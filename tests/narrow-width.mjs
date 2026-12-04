// At the width the app gets in a 390 px window, nothing on the page passes the
// view's right edge or the card it sits in, with Advanced open and an app
// listed; each dialog is a sheet across the bottom. Widened again, an app's
// counts are beside it and the dialogs are centred. Every test file shares one
// window size, so this narrows the view itself, and a menu's or an info
// button's window overlay. Run with `nix run .#ui-tests`.
import { resolve } from "node:path";

const root = process.env.LOGOS_QT_MCP || new URL("../result-mcp", import.meta.url).pathname;
const { test, run } = await import(resolve(root, "test-framework/framework.mjs"));

// What the app gets in a 390 px window beside Basecamp's sidebar.
const PHONE = 290;
const DESKTOP = 1100;

// Evaluated in the context of the object, so the view's ids resolve.
async function evalOn(app, objectName, expression) {
  const match = ((await app.findByProperty("objectName", objectName)).matches ?? [])[0];
  if (!match) throw new Error(`no ${objectName}`);
  const res = await app.inspector.send("evaluate", { objectId: match.id, expression });
  if (res.error) throw new Error(`${expression}: ${res.error}`);
  return res.result;
}
const onRoot = (app, expression) => evalOn(app, "torRoot", expression);

async function waitUntil(app, objectName, expression, description, timeout = 5000) {
  let last;
  await app.waitFor(async () => {
    last = await evalOn(app, objectName, expression);
    if (last !== true) throw new Error(`${expression}: ${last}`);
  }, { timeout, interval: 250, description });
}

// The outermost visible items whose right edge passes the view's, or the right
// edge of the card or field they sit in.
const PAST_THE_EDGE = `(function () {
  var out = [];
  function name(it) { return (it.objectName ? it.objectName + " " : "") + String(it).replace(/\\(0x.*$/, "").replace(/_QMLTYPE_\\d+/, ""); }
  function walk(it, limit, box) {
    if (!it || !it.visible || it.width <= 0) return;
    var right = it.mapToItem(root, 0, 0).x + it.width;
    if (right > limit + 1) {
      out.push(name(it) + " to " + Math.round(right) + " past " + box + " at " + Math.round(limit));
      return;
    }
    var bordered = it.borderColor !== undefined || (it.border !== undefined && it.border.width > 0);
    for (var i = 0; i < it.children.length; i++)
      walk(it.children[i], bordered ? right : limit, bordered ? name(it) : box);
  }
  walk(root, root.width, "the view");
  return JSON.stringify(out);
})()`;

async function nothingPastTheEdge(app, what) {
  let past = [];
  await app.waitFor(async () => {
    past = JSON.parse(await onRoot(app, PAST_THE_EDGE));
    if (past.length) throw new Error(past.join(", "));
  }, { timeout: 5000, interval: 250, description: `${what} inside the view` });
}

// An app with a long name, as an app not in the list of known names shows.
const APPS = `[{ module: "some_third_party_module_with_a_long_name", seenAt: Date.now() - 5000, active: true,
                 sent: 100, received: 123456789, requests: 4 }]`;

test("narrow width: the view comes up with Tor's state read", async (app) => {
  await waitUntil(app, "torRoot", `root.ready && root.torState !== "" && root.torState !== "unavailable"`,
    "Tor's state", 60000);
});

test("narrow width: at a phone's width the page fits, Advanced open and an app listed", async (app) => {
  await onRoot(app, `root.width = ${PHONE}`);
  await nothingPastTheEdge(app, "the page");
  await onRoot(app, "root.advancedOpen = true");
  await evalOn(app, "appsRepeater", `model = ${APPS}`);
  await waitUntil(app, "appRow_some_third_party_module_with_a_long_name", "wrapped",
    "the app's counts under its name");
  await nothingPastTheEdge(app, "the page with Advanced and an app");
});

// While a reconnect or a forget runs, a spinner shows. Beside the button it took the
// text's room on a phone and broke its words; under it, the text keeps its width.
test("narrow width: at a phone's width the spinner leaves Reconnect's text its room", async (app) => {
  const before = await evalOn(app, "reconnectHint", "width");
  await evalOn(app, "busySpinner", "visible = true");
  try {
    // The layout moves on the next frame: measure once it has.
    await new Promise((r) => setTimeout(r, 500));
    const during = await evalOn(app, "reconnectHint", "width");
    if (during < before - 1)
      throw new Error(`Reconnect's text went from ${Math.round(before)} to ${Math.round(during)} px with the spinner`);
  } finally {
    await evalOn(app, "busySpinner", "visible = Qt.binding(function () { return root.busy })");
  }
});

test("narrow width: each dialog is a sheet across the view", async (app) => {
  for (const id of ["socksDialog", "socksOffDialog", "forgetDialog"]) {
    await onRoot(app, `${id}.open()`);
    try {
      await waitUntil(app, "torRoot", `${id}.visible && ${id}.sheet && Math.round(${id}.width) === Math.round(root.width)`,
        `${id} as a sheet`);
    } finally {
      await onRoot(app, `${id}.close()`);
    }
  }
});

// An info button's dialog goes by its window, so that is what is narrowed.
test("narrow width: in a phone-wide window each info dialog is a sheet", async (app) => {
  for (const name of ["privacyInfo", "blockedInfo"]) {
    const full = await evalOn(app, name, "dialogItem.hostOverlay.width");
    await evalOn(app, name, "dialogItem.hostOverlay.width = 360");
    try {
      await evalOn(app, name, "open()");
      await waitUntil(app, name, "dialogItem.visible && dialogItem.sheet", `${name}'s dialog as a sheet`);
    } finally {
      await evalOn(app, name, `close(); dialogItem.hostOverlay.width = ${full}`);
    }
  }
});

test("narrow width: widened again, an app's counts are beside it and the dialogs centred", async (app) => {
  await onRoot(app, `root.width = ${DESKTOP}`);
  await nothingPastTheEdge(app, "the page");
  await waitUntil(app, "appRow_some_third_party_module_with_a_long_name", "!wrapped",
    "the app's counts beside its name");
  for (const id of ["socksDialog", "socksOffDialog", "forgetDialog"]) {
    await onRoot(app, `${id}.open()`);
    try {
      await waitUntil(app, "torRoot", `${id}.visible && !${id}.sheet && ${id}.width <= root.dialogWidth`,
        `${id} centred`);
    } finally {
      await onRoot(app, `${id}.close()`);
    }
  }
  for (const name of ["privacyInfo", "blockedInfo"]) {
    await evalOn(app, name, "open()");
    try {
      await waitUntil(app, name, "dialogItem.visible && !dialogItem.sheet", `${name}'s dialog centred`);
    } finally {
      await evalOn(app, name, "close()");
    }
  }
  await evalOn(app, "appsRepeater", "model = Qt.binding(function () { return root.apps })");
});

run();
