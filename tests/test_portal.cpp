#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

import pulse.hotkeys;
import pulse.test.portal;

using namespace pulse::test;

class TestPortal : public QObject {
    Q_OBJECT
    QTemporaryDir settings;
    Desktop desktop;

private slots:
    auto initTestCase() -> void
    {
        if (!qEnvironmentVariableIsSet("PULSE_PRIVATE_BUS"))
            QSKIP("Use xmake test to start a private D-Bus session.");
        QVERIFY(settings.isValid());
        QCoreApplication::setOrganizationName("PulseClickTests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
        QVERIFY(desktop.bus.registerVirtualObject(root, &desktop, QDBusConnection::SubPath));
        QVERIFY(desktop.bus.registerService(service));
    }

    auto bindAndDispatch() -> void
    {
        pulse::Hotkeys keys;
        QSignalSpy toggle(&keys, &pulse::Hotkeys::toggleRequested);
        QSignalSpy stop(&keys, &pulse::Hotkeys::stopRequested);
        QVERIFY(keys.apply("Ctrl+Shift+K", "Super+F9", "F10").isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(keys.globalEnabled(), 2500);
        QVERIFY(desktop.hasIdentity && desktop.signatureOk);
        QCOMPARE(desktop.requested.size(), 3);
        QCOMPARE(desktop.requested[0].second.value("preferred_trigger").toString(), "CTRL+SHIFT+k");
        QCOMPARE(desktop.requested[1].second.value("preferred_trigger").toString(), "LOGO+F9");
        QCOMPARE(keys.leftLabel(), "Alt+F6");
        QCOMPARE(keys.stopLabel(), "Alt+F7");
        QCOMPARE(keys.rightLabel(), "Alt+F8");
        QCOMPARE(desktop.requested[2].second.value("preferred_trigger").toString(), "F10");
        desktop.key("Activated", "left", "/some/other/session");
        desktop.key("Activated", "left");
        desktop.key("Activated", "left");
        desktop.key("Deactivated", "left");
        desktop.key("Activated", "left");
        desktop.key("Activated", "right");
        desktop.key("Activated", "right");
        desktop.key("Activated", "stop");
        QTRY_COMPARE(stop.count(), 1);
        QCOMPARE(toggle.count(), 3);
        QCOMPARE(toggle.at(0).at(0).toBool(), false);
        QCOMPARE(toggle.at(2).at(0).toBool(), true);
        QVERIFY(keys.configurable());
        keys.configure();
        QTRY_COMPARE(desktop.configureCount, 1);

        auto changed = QDBusMessage::createSignal(root, api, "ShortcutsChanged");
        changed << QVariant::fromValue(QDBusObjectPath(desktop.path))
                << QVariant::fromValue(Entries{{"left", {{"trigger_description", "Shift+F11"}}},
                                               {"right", {{"trigger_description", "F9"}}},
                                               {"stop", {{"trigger_description", "F10"}}}});
        QVERIFY(desktop.bus.send(changed));
        QTRY_COMPARE(keys.leftLabel(), "Shift+F11");
        const auto previous = desktop.path;
        QVERIFY(keys.apply("  ", "", "").isEmpty());
        QTRY_VERIFY(desktop.closes > 0);
        desktop.key("Activated", "left", previous);
        QTest::qWait(50);
        QCOMPARE(toggle.count(), 3);
        QVERIFY(!keys.globalEnabled());
        QVERIFY(keys.leftLabel().isEmpty());
        QVERIFY(keys.stopLabel().isEmpty());
        QVERIFY(keys.leftKey().isEmpty());
        pulse::Hotkeys disabled;
        disabled.restore();
        QVERIFY(!disabled.busy());
        QVERIFY(!disabled.globalEnabled());
        QVERIFY(disabled.leftKey().isEmpty() && disabled.rightKey().isEmpty() && disabled.stopKey().isEmpty());
    }

    auto rejectedIdentityDoesNotBindForLauncher() -> void
    {
        pulse::Hotkeys keys;
        desktop.registrationError = "org.freedesktop.portal.Error.Failed";
        desktop.requested.clear();
        QVERIFY(keys.apply("F9", {}, {}).isEmpty());
        QTRY_VERIFY(!keys.busy());
        QVERIFY(!keys.globalEnabled());
        QVERIFY(keys.error().contains("应用菜单"));
        QVERIFY(desktop.requested.isEmpty());

        // A portal without Registry support still works.
        desktop.registrationError = "org.freedesktop.DBus.Error.UnknownMethod";
        QVERIFY(keys.apply("F9", {}, {}).isEmpty());
        QTRY_VERIFY(keys.globalEnabled());
        desktop.registrationError.clear();
    }

    auto uninstallCancelsPendingAndLiveSessions() -> void
    {
        pulse::Hotkeys keys;
        QSignalSpy toggle(&keys, &pulse::Hotkeys::toggleRequested);
        QVERIFY(keys.apply("F6", {}, {}).isEmpty());
        QTRY_VERIFY(keys.globalEnabled());
        const auto previous = desktop.path;
        const int closed = desktop.closes;
        keys.resetForUninstall();
        QTRY_VERIFY(desktop.closes > closed);
        desktop.key("Activated", "left", previous);
        QVERIFY(keys.apply("F7", {}, {}).isEmpty());
        QVERIFY(keys.busy());
        keys.resetForUninstall();
        QTest::qWait(80);
        QVERIFY(!keys.busy() && !keys.globalEnabled());
        QVERIFY(keys.leftLabel().isEmpty() && keys.error().isEmpty());
        QCOMPARE(keys.leftKey(), "F8");
        QCOMPARE(toggle.size(), 0);
    }

    auto optionalStopAndResume() -> void
    {
        {
            pulse::Hotkeys keys;
            QVERIFY(keys.apply("F5", "", "").isEmpty());
            QTRY_VERIFY(keys.globalEnabled());
            QCOMPARE(desktop.requested.size(), 1);
            QCOMPARE(desktop.requested.front().first, "left");
        }
        pulse::Hotkeys keys;
        keys.restore();
        QTRY_VERIFY(keys.globalEnabled());
        QCOMPARE(keys.leftKey(), "F5");
        auto closed = QDBusMessage::createSignal(desktop.path, "org.freedesktop.portal.Session", "Closed");
        closed << QVariantMap{};
        QVERIFY(desktop.bus.send(closed));
        QTRY_VERIFY(!keys.globalEnabled());
        QVERIFY(!keys.error().isEmpty());
    }

    auto duplicateAndPartialBindings() -> void
    {
        pulse::Hotkeys keys;
        QVERIFY(!keys.apply("Super+F5", "Meta+F5", "").isEmpty());
        QVERIFY(!keys.apply("F8", "F9", "F9").isEmpty());
        QVERIFY(!keys.apply("F8", "Ctrl+M", "").isEmpty());
        QVERIFY(keys.apply("", "F9", "F10").isEmpty());
        QTRY_VERIFY(keys.globalEnabled());
        QVERIFY(keys.leftLabel().isEmpty());
        QSignalSpy lost(&keys, &pulse::Hotkeys::sessionLost);
        QSignalSpy toggle(&keys, &pulse::Hotkeys::toggleRequested);
        desktop.key("Activated", "left");
        desktop.key("Activated", "right");
        QTRY_COMPARE(toggle.size(), 1);
        QVERIFY(toggle.at(0).at(0).toBool());
        auto changed = QDBusMessage::createSignal(root, api, "ShortcutsChanged");
        changed << QVariant::fromValue(QDBusObjectPath(desktop.path))
                << QVariant::fromValue(Entries{{"right", {{"trigger_description", "F9"}}}});
        QVERIFY(desktop.bus.send(changed));
        QTRY_COMPARE(lost.count(), 1);
        QVERIFY(!keys.globalEnabled());
    }

    auto deniedAndEmpty() -> void
    {
        pulse::Hotkeys keys;
        desktop.code = 1;
        QVERIFY(keys.apply("F6", {}, {}).isEmpty());
        QTRY_VERIFY(!keys.busy());
        QVERIFY(!keys.globalEnabled());
        QVERIFY(keys.error().contains("取消"));
        desktop.code = 2;
        QTest::ignoreMessage(QtWarningMsg, "GlobalShortcuts BindShortcuts failed with response 2");
        QVERIFY(keys.apply("F6", {}, {}).isEmpty());
        QTRY_VERIFY(!keys.busy());
        QVERIFY(!keys.globalEnabled());
        QVERIFY(keys.error().contains("绑定"));
        QVERIFY(keys.error().contains("2"));
        QVERIFY(!keys.error().contains("冲突"));
        QVERIFY(!keys.error().contains("拒绝"));
        desktop.code = 0;
        desktop.empty = true;
        QVERIFY(keys.apply("F6", {}, {}).isEmpty());
        QTRY_VERIFY(!keys.busy());
        QVERIFY(!keys.globalEnabled());
        QVERIFY(keys.error().contains("分配"));
        desktop.empty = false;
        QVERIFY(keys.apply("F6", {}, {}).isEmpty());
        keys.cancel();
        QTest::qWait(80);
        QVERIFY(!keys.globalEnabled() && !keys.busy());
    }
};

QTEST_GUILESS_MAIN(TestPortal)
#include "test_portal.moc"
