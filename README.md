# logos-tor-ui

`tor_ui`, the Tor app: it manages the Tor that comes with Logos
([`tor_module`](https://github.com/logos-co/logos-tor-module)), which the wallets reach
their servers through. Built on the Logos Design System, like the Zcash Node app it is
modelled on.

```bash
nix build .#install        # -dev variant, for Basecamp's standalone mode
nix build .#lgx
```

- **Status:** Idle (no app set to use Tor has asked for it, so nothing connects to the Tor
  network), Connecting with Tor's progress, Ready, Blocked (no progress for a while: no
  network, or a network that blocks Tor) or Failed, in Arti's own words, and how long the
  last join took. **Reconnect** stops Tor and joins again on the same SOCKS port, so the
  apps keep their proxy; on an idle Tor it reads **Start**.
- **Apps using Tor:** the modules that made a request or asked `tor_module` for its status in
  the last 90 s, with what each received. Logos apps ask Tor over IPC, so it knows which app
  asks; what goes through the SOCKS port (the Bitcoin and Monero wallets' connections) is
  counted under **Since Tor started**. An app set to skip Tor, or to use the user's own, does
  not ask. Monero's node module asks on its wallet's behalf, so it is listed as the Monero wallet.
- **Since Tor started:** what apps, and the SOCKS port (the Bitcoin and Monero wallets'
  connections and any program outside Logos, counted together), sent and received through
  Tor, the connections it opened, Tor's files on disk and its memory.
- **What Tor hides, and what it doesn't**, and **if Tor is blocked where you are**: the
  privacy text behind two info buttons. Until bridges come to this app, a blocked user is
  sent to Tor Browser's bridges, used as each wallet's own Tor.
- **Advanced:**
  - **SOCKS port:** on by default. The Bitcoin and Monero wallets connect through it, since their
    servers, peers and nodes take a SOCKS proxy; other Logos apps reach Tor over IPC. Closing it
    goes through a warning that those wallets then cannot reach what they send through Tor. Opening it
    goes through a warning: any program on this computer can use it without a password, and on
    an address other than loopback, any computer that reaches it. It listens at
    `127.0.0.1:9250` unless the user names another IP and port, and stays put through a
    Reconnect.
  - **Forget Tor's data** behind a confirmation: new entry guards and a fresh directory. It
    fixes a join stuck on guards that stopped answering, and is no routine step.
  - Tor's log, kept in memory only.

The backend runs as the core module `tor_ui_backend` (`"backend": "module"`). It polls
`status()`, `usage()`, `settings()` and `log_tail()` every 2 s and applies `status_changed` as
it arrives. `settings()` is read until it answers, one read at a time, and a read's reply from
before a SOCKS change `tor_module` took is dropped, so it can't put back the settings the change
replaced. `tor_module` answers `usage()`, `settings()`, `set_socks()`, `log_tail()`,
`reconnect()` and `forget_data()` to this backend only, which it knows by its caller name,
`tor_ui_backend`: the view reaches Tor only through it.

## Intents

The app **provides** `tor.manage` (handoff), with no parameters. The wallets' privacy
settings send it from "Manage Tor…".

Only the backend answers it, on arrival, when `intents_module` delivers it
(`TorBackend::deliver`). The view doesn't answer on Basecamp's QML path, so an app that asks from
its view (`logos.request`) gets no answer: ask from your backend. The Bitcoin, Monero and Zcash
wallets ask from theirs. CI fails if the view asks or answers an intent itself. The answer is
sent once: if the call fails, or `intents_module` refuses it because it no longer holds the
delivery, the backend logs it and doesn't send it again. A request that comes as the app unloads
is answered `failed`, and the unload waits until `intents_module` has replied to every answer, or
the call has timed out. The timeouts end every answer about 8 s into the unload at the latest,
inside the host's 10 s. A request is refused once the unload is done, as the host may tear the
backend down before an answer could go out, or when too little of the 8 s is left; one already
taken is answered however late. Once the app unloads the backend calls `tor_module` no more.
`backend-tests` (`tests/backend`, in CI) builds `TorBackend` against fakes of the SDK the builder
generates and drives `deliver()` and the unload.
`tests/intents.mjs` asks from another app's backend, `tests/fixtures/tor_manage_requester`,
which `nix run .#ui-tests` installs beside this app.

## UI tests

`nix run .#ui-tests` runs `tests/*.mjs` in Basecamp: the backend loads as a core module and
`tor_module` answers it (`backend-module.mjs`), `tor.manage` goes through `intents_module`
(`intents.mjs`), and at a phone's width nothing on the page passes the view's edge and every
dialog is a sheet (`narrow-width.mjs`).
