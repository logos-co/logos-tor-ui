#include "TorBackend.h"

#include "logos_sdk.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace {
constexpr int kPollMs = 2000;
constexpr int kLogLines = 200;
// A reconnect gives the old run 0.5 s to stop; a forget also deletes ~40 MB of files.
constexpr int kRestartTimeoutMs = 15000;
// Under the unload budget, so an answer sent just before the unload still ends inside it.
constexpr int kIntentCallMs = 5000;
// logos_host waits 10 s for unloadFinished() (kUnloadGraceMs); answers end in about the first 8.
constexpr int kUnloadBudgetMs = 8000;
constexpr int kUnloadCallMs = 2000;
// With less left, a delivery during the unload is refused: its asker gets the broker's 20 s
// timeout rather than an answer likely lost.
constexpr int kMinAnswerMs = 500;
// A delivery deliver() took is answered however late: unanswered, its asker would wait out the
// broker's 10 min backstop.
constexpr int kLastAnswerMs = 200;
const QString kManageIntent = QStringLiteral("tor.manage");

QJsonObject parse(const QString& s) { return QJsonDocument::fromJson(s.toUtf8()).object(); }
QString compact(const QJsonValue& v) {
    return v.isArray() ? QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact))
                       : QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
}
QString describe(const QString& e) { return e.isEmpty() ? QStringLiteral("unknown error") : e; }
QString describe(const logos::CallError& e) { return describe(QString::fromStdString(e.message)); }
}

TorBackend::TorBackend(QObject* parent) : TorBackendSimpleSource(parent) {}

void TorBackend::onContextReady() {
    // The callback runs on the IPC read stack, so it only queues.
    modules().tor_module.onStatus_changed([this](const QString& payload) {
        QTimer::singleShot(0, this, [this, payload] { applyStatus(payload); });
    });
    m_poll = new QTimer(this);
    m_poll->setInterval(kPollMs);
    connect(m_poll, &QTimer::timeout, this, [this] { poll(); });
    m_poll->start();
    loadSettings();
    poll();
}

// One read at a time. A reply from before a SOCKS change would show the settings it replaced: it
// is dropped, and settings still missing then are read again at once.
void TorBackend::loadSettings() {
    if (!isContextReady() || m_unloading || m_settingsReading) return;
    m_settingsReading = true;
    const quint64 gen = m_settingsGen;
    modules().tor_module.settingsAsyncResult([this, gen](logos::AsyncResult<QString> r) {
        m_settingsReading = false;
        if (gen != m_settingsGen) {
            if (settingsJson().isEmpty()) loadSettings();
            return;
        }
        if (r.ok() && parse(r.value).value("ok").toBool()) setSettingsJson(r.value);
    });
}

void TorBackend::setSocks(bool enabled, QString address) {
    if (!isContextReady() || m_unloading) return;
    setLastError({});
    modules().tor_module.set_socksAsyncResult(enabled, address, [this](logos::AsyncResult<QString> r) {
        if (!r.ok()) { setLastError(describe(r.error)); return; }
        const QJsonObject o = parse(r.value);
        if (o.value("ok").toBool()) {
            ++m_settingsGen;  // a read sent before this reply would bring back the settings it replaced
            setSettingsJson(r.value);
        } else {
            setLastError(describe(o.value("error").toString()));
        }
        poll();
    });
}

void TorBackend::applyStatus(const QString& payload) {
    const QJsonObject o = parse(payload);
    if (!o.value("ok").toBool()) return;
    setState(o.value("state").toString());
    setStatusJson(payload);
}

void TorBackend::poll() {
    if (!isContextReady() || m_unloading) return;
    // Polled too, so a first read made before tor_module answered is not the last.
    if (settingsJson().isEmpty()) loadSettings();
    modules().tor_module.statusAsyncResult([this](logos::AsyncResult<QString> r) {
        if (!r.ok()) { setState(QStringLiteral("unavailable")); return; }
        const QJsonObject o = parse(r.value);
        if (!o.value("ok").toBool()) {
            // "starting": the module is loaded and has not opened Tor yet.
            const QString e = o.value("error").toString();
            const QString state = e == QLatin1String("starting") ? QStringLiteral("connecting") : QStringLiteral("failed");
            setStatusJson(QString::fromUtf8(QJsonDocument(QJsonObject{{"ok", true}, {"state", state}, {"progress", 0}, {"detail", e}})
                                                .toJson(QJsonDocument::Compact)));
            setState(state);
            return;
        }
        applyStatus(r.value);
    });
    modules().tor_module.usageAsyncResult([this](logos::AsyncResult<QString> r) {
        if (!r.ok()) return;
        const QJsonObject o = parse(r.value);
        if (o.value("ok").toBool()) setUsageJson(r.value);
        else setLastError(describe(o.value("error").toString()));
    });
    modules().tor_module.log_tailAsyncResult(kLogLines, [this](logos::AsyncResult<QString> r) {
        if (!r.ok()) return;
        const QJsonObject o = parse(r.value);
        if (o.value("ok").toBool()) setLogJson(compact(o.value("entries")));
    });
}

void TorBackend::restart(bool forget) {
    if (!isContextReady() || m_unloading || busy()) return;
    setBusy(true);
    setLastError({});
    auto done = [this](logos::AsyncResult<QString> r) {
        setBusy(false);
        if (!r.ok()) setLastError(describe(r.error));
        else if (!parse(r.value).value("ok").toBool()) setLastError(describe(parse(r.value).value("error").toString()));
        poll();
    };
    if (forget) modules().tor_module.forget_dataAsyncResult(done, Timeout(kRestartTimeoutMs));
    else modules().tor_module.reconnectAsyncResult(done, Timeout(kRestartTimeoutMs));
}

void TorBackend::reconnect() { restart(false); }

void TorBackend::forgetData() { restart(true); }

void TorBackend::refresh() {
    loadSettings();
    poll();
}

// A hand-off with nothing to wait for: Basecamp has raised the app, so it is answered on
// arrival, once this returns. As the app unloads it is answered failed: the app went before it
// could be used. Too near the end of the unload it is refused.
QString TorBackend::deliver(const QString& dispatch, const QString& intent, const QString&, const QString&) {
    if (intent != kManageIntent || !isContextReady()) return QStringLiteral("{\"ok\":false}");
    // The unload is done, so the host may tear the backend down, or too little of it is left.
    if (m_unloadDone || (m_unloading && unloadMsLeft() < kMinAnswerMs)) {
        qWarning().noquote() << "tor_ui: unloading, so" << kManageIntent << dispatch << "is refused";
        return QStringLiteral("{\"ok\":false}");
    }
    ++m_answering;  // until intents_module has replied to its answer
    QMetaObject::invokeMethod(this, [this, dispatch] { answer(dispatch); }, Qt::QueuedConnection);
    return QStringLiteral("{\"ok\":true}");
}

// Being brought here is the whole request, so the answer is sent once: one that fails is logged,
// and a refusal (intents_module no longer holds the delivery) is final.
void TorBackend::answer(const QString& dispatch) {
    const int timeoutMs = m_unloading
        ? int(std::clamp<qint64>(unloadMsLeft(), kLastAnswerMs, kUnloadCallMs))
        : kIntentCallMs;
    modules().bind_intents(QStringLiteral("intents_module"))
        .respondAsyncResult(dispatch, !m_unloading, QStringLiteral("{}"),
                            m_unloading ? QStringLiteral("failed") : QString(),
                            [this, dispatch](logos::AsyncResult<QString> r) {
            if (!r.ok())
                qWarning().noquote() << "tor_ui: answering" << kManageIntent << dispatch
                                     << "failed:" << describe(r.error);
            else if (!parse(r.value).value(QStringLiteral("ok")).toBool())
                qWarning().noquote() << "tor_ui: intents_module refused the answer to"
                                     << kManageIntent << dispatch << r.value;
            answered();
        }, Timeout(timeoutMs));
}

// Its answer's call has ended. An unload waiting for the answers is done after the last.
void TorBackend::answered() {
    if (--m_answering > 0 || !m_unloadWaits) return;
    m_unloadWaits = false;
    m_unloadDone = true;
    unloadFinished();
}

qint64 TorBackend::unloadMsLeft() const {
    return kUnloadBudgetMs - m_unloadClock.elapsed();
}

// Nothing new starts once the app unloads. The unload is done once intents_module has replied to
// every answer, those already sent and any still to come; their timeouts end them inside the
// budget. After that a delivery is refused.
LogosShutdown TorBackend::aboutToUnload() {
    m_unloading = true;
    m_unloadClock.start();
    if (m_poll) m_poll->stop();
    m_unloadWaits = m_answering > 0;
    m_unloadDone = !m_unloadWaits;
    return m_unloadWaits ? LogosShutdown::Asynchronous : LogosShutdown::Synchronous;
}
