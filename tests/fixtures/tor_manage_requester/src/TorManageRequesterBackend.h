#pragma once

#include "logos_module_context.h"
#include "rep_TorManageRequester_source.h"

#include <QString>

// Asks intents_module for tor.manage on a click in its view, and shows how the newest
// request ended.
class TorManageRequesterBackend : public TorManageRequesterSimpleSource,
                                  public LogosModuleContext {
    Q_OBJECT
public:
    explicit TorManageRequesterBackend(QObject* parent = nullptr)
        : TorManageRequesterSimpleSource(parent) {}

    void ask() override;

protected:
    void onContextReady() override;

private:
    void fetchResult(const QString& handle);
    void setOutcome(const QString& outcome);

    int m_number = 0;
    QString m_handle;
    QString m_receipt;
};
