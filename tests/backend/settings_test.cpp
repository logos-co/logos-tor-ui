// Tor's settings are read on each poll until they arrive, one read at a time, and a read's reply
// from before a SOCKS change tor_module took is dropped: it would show the settings the change
// replaced.

#include "TorBackend.h"
#include "logos_sdk.h"

#include <QtTest>

#include <memory>

namespace {
QString settings(const char* socks) {
    return QStringLiteral(R"({"ok":true,"socks":"%1"})").arg(QLatin1String(socks));
}
} // namespace

class SettingsTest : public QObject {
    Q_OBJECT

    std::unique_ptr<LogosModules> m_modules;
    std::unique_ptr<TorBackend> m_backend;

    TorModule& tor() { return m_modules->tor_module; }
    int reads() { return int(tor().calls.count(QStringLiteral("settings"))); }

private slots:
    void init() {
        m_modules = std::make_unique<LogosModules>();
        m_backend = std::make_unique<TorBackend>();
        m_backend->_logosCoreSetLogosModulesPtr_(m_modules.get());
        m_backend->_logosCoreSetContext_({}, {}, {});
    }

    void cleanup() {
        m_backend.reset();
        m_modules.reset();
    }

    // A slow read: the polls don't send another while it is out, and it applies when it comes.
    void aSlowReadIsNotOverlapped() {
        QCOMPARE(reads(), 1);
        QTest::qWait(4500);  // two polls
        QCOMPARE(reads(), 1);
        tor().answerSettings(settings("off"));
        QCOMPARE(m_backend->settingsJson(), settings("off"));
        QTest::qWait(2500);  // in, so no poll reads again
        QCOMPARE(reads(), 1);
    }

    // A failed read is asked again on the next poll.
    void aFailedReadIsAskedAgain() {
        tor().answerSettings(QStringLiteral(R"({"ok":false,"error":"starting"})"));
        QCOMPARE(m_backend->settingsJson(), QString());
        QTRY_COMPARE_WITH_TIMEOUT(reads(), 2, 3000);
        tor().answerSettings(settings("off"));
        QCOMPARE(m_backend->settingsJson(), settings("off"));
    }

    // A read sent before a SOCKS change and answered after it would show the settings from before
    // the change: it is dropped.
    void aReadAnsweredAfterASocksChangeIsDropped() {
        tor().answerSettings(settings("off"));
        m_backend->refresh();                                       // a read, held
        QCOMPARE(reads(), 2);
        m_backend->setSocks(true, QStringLiteral("127.0.0.1:9050"));
        tor().answerHeld(settings("127.0.0.1:9050"));               // set_socks took it
        QCOMPARE(m_backend->settingsJson(), settings("127.0.0.1:9050"));
        tor().answerSettings(settings("off"));                      // the read from before
        QCOMPARE(m_backend->settingsJson(), settings("127.0.0.1:9050"));
        QTest::qWait(2500);
        QCOMPARE(reads(), 2);
    }

    // A refused SOCKS change changes nothing: a read out then still applies.
    void aReadAfterARefusedSocksChangeApplies() {
        tor().answerSettings(settings("off"));
        m_backend->refresh();
        m_backend->setSocks(true, QStringLiteral("0.0.0.0:9050"));
        tor().answerHeld(QStringLiteral(R"({"ok":false,"error":"not loopback"})"));
        tor().answerSettings(settings("off2"));
        QCOMPARE(m_backend->settingsJson(), settings("off2"));
    }
};

QTEST_GUILESS_MAIN(SettingsTest)
#include "settings_test.moc"
