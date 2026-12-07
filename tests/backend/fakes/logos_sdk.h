#pragma once

// The logos_sdk.h logos-module-builder generates for tor_ui_backend, faked: the calls TorBackend
// makes, with the generated signatures (`nix build .#generate`). tor_module names each call in
// `calls`; status() answers that Tor is running, settings(), reconnect(), forget_data() and
// set_socks() wait for the test to answer them, and the other calls never answer.
// intents_module records each respond, with its timeout, and answers it, from the event loop
// or, while holdResponds, when the test releases it, in any order, with the next of the test's
// answers (taken, once they run out). The answers are posted to `events`, so those still
// pending when a test ends go with it rather than reach the next test's backend.

#include <QCoreApplication>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <string>

#include "logos_module_context.h"

struct Timeout {
    Timeout() = default;
    explicit Timeout(int ms) : ms(ms) {}
    int ms = 0;
};

namespace logos {
struct CallError {
    std::string code;
    std::string message;
    std::string origin;
    bool ok() const { return code.empty(); }
};
template <typename T>
struct AsyncResult {
    T value{};
    CallError error;
    bool ok() const { return error.ok(); }
};
} // namespace logos

using Callback = std::function<void(logos::AsyncResult<QString>)>;

struct TorModule {
    QStringList calls;
    QList<Callback> held;  // reconnect(), forget_data() and set_socks(), oldest first
    QList<Callback> heldSettings;  // settings(), oldest first
    QObject events;
    static void answer(QList<Callback>& list, const QString& reply) {
        logos::AsyncResult<QString> r;
        r.value = reply;
        if (!list.isEmpty()) list.takeFirst()(r);
    }
    void answerHeld(const QString& reply = QStringLiteral(R"({"ok":true})")) { answer(held, reply); }
    void answerSettings(const QString& reply) { answer(heldSettings, reply); }

    template <typename... A> bool onStatus_changed(A&&...) { return true; }
    template <typename Cb, typename... A> void statusAsyncResult(Cb cb, A&&...) {
        calls << QStringLiteral("status");
        logos::AsyncResult<QString> r;
        r.value = QStringLiteral(R"({"ok":true,"state":"running"})");
        QMetaObject::invokeMethod(&events, [cb, r] { cb(r); }, Qt::QueuedConnection);
    }
    template <typename Cb, typename... A> void settingsAsyncResult(Cb cb, A&&...) {
        calls << QStringLiteral("settings");
        heldSettings.append(cb);
    }
    template <typename... A> void usageAsyncResult(A&&...) { calls << QStringLiteral("usage"); }
    template <typename... A> void log_tailAsyncResult(A&&...) { calls << QStringLiteral("log_tail"); }
    template <typename Cb, typename... A> void set_socksAsyncResult(bool, const QString&, Cb cb, A&&...) {
        calls << QStringLiteral("set_socks");
        held.append(cb);
    }
    template <typename Cb, typename... A> void reconnectAsyncResult(Cb cb, A&&...) {
        calls << QStringLiteral("reconnect");
        held.append(cb);
    }
    template <typename Cb, typename... A> void forget_dataAsyncResult(Cb cb, A&&...) {
        calls << QStringLiteral("forget_data");
        held.append(cb);
    }
};

struct Intents {
    // How intents_module answers a respond: it takes it, refuses it (it no longer holds the
    // delivery), or the call fails (no reply within its timeout).
    enum class Answer { Taken, Refused, CallFailed };
    struct Respond {
        QString dispatch;
        bool ok;
        QString error;
        int timeoutMs;
    };
    struct State {
        QList<Answer> answers;  // for the next responds, in order
        QList<Respond> responds;
        bool holdResponds = false;
        QList<std::function<void()>> heldResponds;
        QObject events;
    };
    State* state = nullptr;

    // The generated respondAsync hands a failed call over as an empty reply.
    void respondAsync(const QString& dispatch, bool ok, const QString& dataJson, const QString& error,
                      std::function<void(QString)> callback, Timeout timeout = Timeout()) {
        respondAsyncResult(dispatch, ok, dataJson, error, [callback](logos::AsyncResult<QString> r) {
            callback(r.ok() ? r.value : QString());
        }, timeout);
    }
    void respondAsyncResult(const QString& dispatch, bool ok, const QString&, const QString& error,
                            Callback callback, Timeout timeout = Timeout()) {
        state->responds.append({dispatch, ok, error, timeout.ms});
        const Answer a = state->answers.isEmpty() ? Answer::Taken : state->answers.takeFirst();
        logos::AsyncResult<QString> r;
        if (a == Answer::CallFailed) r.error = {"call_failed", "timed out", "intents_module"};
        else r.value = a == Answer::Taken ? QStringLiteral("{\"ok\":true}") : QStringLiteral("{\"ok\":false}");
        if (state->holdResponds) state->heldResponds.append([callback, r] { callback(r); });
        else QMetaObject::invokeMethod(&state->events, [callback, r] { callback(r); }, Qt::QueuedConnection);
    }
};

struct LogosModules {
    TorModule tor_module;
    Intents::State intents;

    Intents bind_intents(const QString&) { return Intents{&intents}; }
    void releaseRespond(int i = 0) {
        if (i < intents.heldResponds.size()) intents.heldResponds.takeAt(i)();
    }
};
