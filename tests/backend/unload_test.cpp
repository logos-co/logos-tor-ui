// Once the app unloads, the backend calls tor_module no more: not the poll, not a slot, and not
// the poll a reconnect, a forget or a SOCKS change goes on to when its reply comes late.

#include "TorBackend.h"
#include "logos_sdk.h"

#include <QtTest>

#include <memory>

class UnloadTest : public QObject {
    Q_OBJECT

    std::unique_ptr<LogosModules> m_modules;
    std::unique_ptr<TorBackend> m_backend;

    TorModule& tor() { return m_modules->tor_module; }

private slots:
    void init() {
        m_modules = std::make_unique<LogosModules>();
        m_backend = std::make_unique<TorBackend>();
        m_backend->_logosCoreSetLogosModulesPtr_(m_modules.get());
        m_backend->_logosCoreSetContext_({}, {}, {});
        QTRY_COMPARE(m_backend->state(), QStringLiteral("running"));
    }

    void cleanup() {
        m_backend.reset();
        m_modules.reset();
    }

    // Each answered after the unload: nothing is polled from it.
    void anOperationOutstandingAtUnloadPollsNothing() {
        m_backend->reconnect();
        m_backend->_logosCoreAboutToUnload_();
        QStringList before = tor().calls;
        tor().answerHeld();
        QTest::qWait(100);
        QCOMPARE(tor().calls, before);
        QVERIFY(!m_backend->busy());

        m_backend.reset();
        init();
        m_backend->setSocks(true, QStringLiteral("127.0.0.1:9050"));
        m_backend->_logosCoreAboutToUnload_();
        before = tor().calls;
        tor().answerHeld();
        QTest::qWait(100);
        QCOMPARE(tor().calls, before);
    }

    // After the unload the slots and the poll timer call nothing.
    void nothingStartsAfterTheUnload() {
        m_backend->_logosCoreAboutToUnload_();
        const QStringList before = tor().calls;
        m_backend->reconnect();
        m_backend->forgetData();
        m_backend->setSocks(true, QStringLiteral("127.0.0.1:9050"));
        m_backend->refresh();
        QTest::qWait(2500);
        QCOMPARE(tor().calls, before);
    }
};

QTEST_GUILESS_MAIN(UnloadTest)
#include "unload_test.moc"
