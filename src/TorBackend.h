#pragma once

#include "logos_module_context.h"
#include "rep_TorBackend_source.h"

#include <QElapsedTimer>
#include <QTimer>

// Every tor_module call is made here; the QML renders. The event carries state changes at
// once; the poll carries progress details, the counts and the log, which move without one.
// Runs as the core module tor_ui_backend ("backend": "module").
class TorBackend : public TorBackendSimpleSource, public LogosModuleContext {
    Q_OBJECT
public:
    explicit TorBackend(QObject* parent = nullptr);

    void reconnect() override;
    void forgetData() override;
    void setSocks(bool enabled, QString address) override;
    void refresh() override;

    // intents_module's delivery of tor.manage; the generated glue lets no one else call it.
    QString deliver(const QString& dispatch, const QString& intent,
                    const QString& paramsJson, const QString& requester);

protected:
    void onContextReady() override;
    LogosShutdown aboutToUnload() override;
    // What is left of the unload's budget; a test replaces it.
    virtual qint64 unloadMsLeft() const;

private:
    void poll();
    void loadSettings();
    void applyStatus(const QString& payload);
    void restart(bool forget);
    void answer(const QString& dispatch);
    void answered();

    QTimer* m_poll = nullptr;
    // One settings read at a time. A SOCKS change that tor_module took makes a newer generation,
    // and a read's reply from an older one is dropped.
    bool m_settingsReading = false;
    quint64 m_settingsGen = 0;
    // Deliveries taken whose answer intents_module hasn't replied to, or whose call hasn't
    // failed, yet: the unload waits for them.
    int m_answering = 0;
    bool m_unloading = false;    // aboutToUnload() ran: nothing new starts, a delivery is answered failed
    bool m_unloadWaits = false;  // it returned Asynchronous and unloadFinished() hasn't run
    bool m_unloadDone = false;   // it returned Synchronous or unloadFinished() ran: deliveries are refused
    QElapsedTimer m_unloadClock;
};
