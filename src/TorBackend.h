#pragma once

#include "logos_module_context.h"
#include "rep_TorBackend_source.h"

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

private:
    void poll();
    void loadSettings();
    void applyStatus(const QString& payload);
    void restart(bool forget);

    QTimer* m_poll = nullptr;
};
