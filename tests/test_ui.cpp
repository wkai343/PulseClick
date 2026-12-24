#include <QAction>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QEnterEvent>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTemporaryDir>
#include <QTest>
#include <QtQuickTest/quicktest.h>
#include <atomic>
#include <fcntl.h>
#include <linux/input.h>
#include <memory>
#include <unistd.h>

import pulse.controller;
import pulse.hotkeys;
import pulse.install;
import pulse.tray;
import pulse.test.portal;
import pulse.test.simulation;

using namespace pulse;
using namespace pulse::test;

class TestUi final : public QObject {
    Q_OBJECT
    QTemporaryDir settings;
    std::unique_ptr<Controller> controller;
    std::unique_ptr<QQmlApplicationEngine> engine;
    QQuickWindow *window = nullptr;
    int warnings = 0;

    auto item(const QString &name, QQuickItem *parent = nullptr) -> QQuickItem *
    {
        if (!parent)
            parent = window->contentItem();
        for (auto *child : parent->childItems()) {
            if (child->objectName() == name)
                return child;
            if (auto *match = item(name, child))
                return match;
        }
        return nullptr;
    }

    auto mini() -> QQuickWindow *
    {
        return engine->findChild<QQuickWindow *>("miniWindow");
    }

    auto choose(const QString &name, QQuickWindow *panel = nullptr, Qt::MouseButton key = Qt::LeftButton) -> void
    {
        if (!panel)
            panel = window;
        QVERIFY2(QQuickTest::qWaitForPolish(panel), qPrintable(name));
        auto *target = item(name, panel->contentItem());
        QVERIFY2(target, qPrintable(name));
        QVERIFY(target->isVisible());
        QTest::mouseClick(panel, key, Qt::NoModifier,
                          target->mapToScene(target->boundingRect().center()).toPoint());
        QTest::qWait(30);
    }

    auto miniText(const QString &name) -> QString
    {
        auto *target = item(name + (controller->right() ? "Right" : "Left"), mini()->contentItem());
        return target ? target->property("text").toString() : QString{};
    }

    auto capture(const QString &name, QQuickWindow *panel = nullptr) -> void
    {
        if (!panel)
            panel = window;
        QTest::qWait(180);
        const auto dir = qEnvironmentVariable("PULSE_PREVIEW_DIR");
        if (!dir.isEmpty())
            QVERIFY(panel->grabWindow().save(QDir(dir).filePath(name + ".png")));
    }

    auto button(int code, bool down) -> void
    {
        timespec t{};
        clock_gettime(CLOCK_MONOTONIC, &t);
        input_event event{};
        event.input_event_sec = t.tv_sec;
        event.input_event_usec = t.tv_nsec / 1000;
        event.type = EV_KEY;
        event.code = code;
        event.value = down;
        QCOMPARE(::write(events[code == BTN_RIGHT][1], &event, sizeof(event)), ssize_t(sizeof(event)));
    }

    auto manual(int code) -> void
    {
        button(code, true);
        QTest::qWait(16);
        button(code, false);
        QTest::qWait(85);
    }

    auto defaults() -> void
    {
        controller->setRight(true);
        controller->reset();
        controller->setRight(false);
        controller->reset();
    }

private slots:
    auto initTestCase() -> void
    {
        QVERIFY(settings.isValid());
        // Keep the install action inside this test process's temporary profile.
        QVERIFY(qputenv("HOME", QFile::encodeName(settings.filePath("test home"))));
        QVERIFY(qputenv("XDG_DATA_HOME", QFile::encodeName(settings.filePath("user data"))));
        QVERIFY(qputenv("XDG_CONFIG_HOME", QFile::encodeName(settings.filePath("config"))));
        QVERIFY(qputenv("XDG_RUNTIME_DIR", QFile::encodeName(settings.path())));
        QVERIFY(qunsetenv("DMS_SOCKET"));
        for (auto &pipe : events)
            QVERIFY(::pipe2(pipe, O_NONBLOCK | O_CLOEXEC) == 0);
        QCoreApplication::setOrganizationName("PulseClickTest");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
        QSettings legacy;
        QVERIFY(legacy.fileName().startsWith(settings.path() + "/"));
        legacy.beginWriteArray("presets", 2);
        legacy.setArrayIndex(0);
        legacy.setValue("name", "工作");
        legacy.setValue("right", false);
        legacy.setValue("cps", 17);
        legacy.setArrayIndex(1);
        legacy.setValue("name", "游戏");
        legacy.setValue("right", true);
        legacy.setValue("multiply", true);
        legacy.setValue("limitEnabled", true);
        legacy.setValue("limit", 21);
        legacy.endArray();
        legacy.setValue("currentPreset", 1);
        legacy.setValue("keys/toggle", "F6");
        legacy.setValue("keys/stop", "F7");
        {
            Controller migrated;
            QCOMPARE(migrated.presetIndex(), 1);
            QCOMPARE(migrated.hotkeys()->rightKey(), "F6");
            QCOMPARE(migrated.hotkeys()->stopKey(), "F7");
            QVERIFY(migrated.hotkeys()->leftKey().isEmpty());
            QCOMPARE(migrated.rightButton()->limit(), 21);
            QVERIFY(migrated.rightButton()->multiply() && migrated.rightButton()->limitEnabled());
            QVERIFY(!migrated.leftButton()->multiply() && !migrated.leftButton()->limitEnabled());
            migrated.leftButton()->setCps(37);
            migrated.leftButton()->setJitter(23);
            QVERIFY(migrated.copyPreset("副本").isEmpty());
            migrated.leftButton()->setCps(51);
            migrated.rightButton()->setLimit(22);
            migrated.selectPreset(0);
            QCOMPARE(migrated.leftButton()->cps(), 17);
            QVERIFY(!migrated.rightButton()->multiply());
            migrated.selectPreset(1);
        }
        {
            Controller loaded;
            QCOMPARE(loaded.leftButton()->cps(), 37);
            QCOMPARE(loaded.leftButton()->jitter(), 23);
            QCOMPARE(loaded.rightButton()->limit(), 21);
            loaded.selectPreset(2);
            QCOMPARE(loaded.leftButton()->cps(), 51);
            QCOMPARE(loaded.rightButton()->limit(), 22);
            QVERIFY(!loaded.running());
        }
        legacy.clear();
        legacy.setValue("cps", 34);
        legacy.setValue("jitter", 18);
        legacy.setValue("right", true);
        legacy.setValue("multiply", true);
        legacy.setValue("threshold", 8);
        legacy.setValue("factor", 4);
        legacy.setValue("keys/toggle", "F11");
        legacy.setValue("miniOffset", QPoint(16, 48));
        QQuickStyle::setStyle("Basic");
        controller = std::make_unique<Controller>();
        QCOMPARE(controller->presetIndex(), 0);
        QCOMPARE(controller->current()->cps(), 34);
        QCOMPARE(controller->current()->jitter(), 18);
        QVERIFY(controller->right() && controller->current()->multiply());
        QCOMPARE(controller->current()->threshold(), 8);
        QCOMPARE(controller->current()->factor(), 4);
        QVERIFY(!controller->current()->limitEnabled());
        defaults();
        engine = std::make_unique<QQmlApplicationEngine>();
        connect(engine.get(), &QQmlEngine::warnings, this,
                [this](const QList<QQmlError> &msgs) { warnings += int(msgs.size()); });
        engine->addImportPath("qrc:/qt/qml");
        engine->setInitialProperties({{"backend", QVariant::fromValue(controller.get())}});
        engine->load(QUrl("qrc:/qt/qml/PulseClick/Main.qml"));
        QVERIFY(!engine->rootObjects().isEmpty());
        window = qobject_cast<QQuickWindow *>(engine->rootObjects().front());
        QVERIFY(window);
        controller->watch(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
    }

    auto userInstallation() -> void
    {
        const auto home = settings.filePath("test home");
        const auto data = settings.filePath("user data");
        QCOMPARE(QDir::homePath(), home);
        QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation), data);
        const auto bin = home + "/.local/bin/pulseclick";
        const auto menu = data + "/applications/io.github.pulseclick.PulseClick.desktop";
        const auto icon = data + "/icons/hicolor/scalable/apps/io.github.pulseclick.PulseClick.svg";

        choose("help");
        QVERIFY(item("uninstallUser") && !item("uninstallUser")->isVisible());
        choose("installUser");
        QVERIFY(item("installMessage") && item("installMessage")->isVisible());
        capture("install-confirm");
        choose("retryDevices"); // Cancel the confirmation.
        QVERIFY(!QFile::exists(bin));
        QVERIFY(!QFile::exists(menu));

        QSignalSpy finished(controller.get(), &Controller::installationFinished);
        choose("installUser");
        choose("installUser");
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished.at(0).first().toString(), QString{});
        QVERIFY(QFileInfo(bin).isExecutable());
        QCOMPARE(QFileInfo(bin).size(), QFileInfo(QCoreApplication::applicationFilePath()).size());
        QFile desktop(menu);
        QVERIFY(desktop.open(QIODevice::ReadOnly));
        const auto contents = desktop.readAll();
        desktop.close();
        const auto command = "Exec=\"" + bin.toUtf8() + "\"";
        QVERIFY(contents.contains(command + "\n"));
        QVERIFY(contents.contains(command + " --mini\n"));
        QVERIFY(QFileInfo(icon).size() > 0);
        capture("installed");

        choose("uninstallUser");
        QVERIFY(item("installMessage")->property("text").toString().contains("保留"));
        QVERIFY(item("installMessage")->property("text").toString().contains("清除全局快捷键"));
        capture("uninstall-confirm");
        choose("retryDevices"); // Cancel without removing anything.
        QCOMPARE(finished.size(), 1);
        QVERIFY(QFile::exists(bin) && QFile::exists(menu) && QFile::exists(icon));
        QCOMPARE(QSettings().value("keys/toggle").toString(), "F11");

        // A conflict at one destination must leave the other two untouched.
        const auto savedIcon = settings.filePath("saved.svg");
        QVERIFY(QFile::rename(icon, savedIcon));
        QVERIFY(QFile::link(savedIcon, icon));
        const auto blocked = uninstallForUser();
        QVERIFY(!blocked);
        QVERIFY(blocked.error().contains("符号链接") && blocked.error().contains(icon));
        QCOMPARE(QSettings().value("keys/toggle").toString(), "F11");
        choose("installUser");
        choose("installUser");
        QTRY_COMPARE(finished.size(), 2);
        const auto error = finished.at(1).first().toString();
        QVERIFY(error.contains("符号链接") && error.contains(icon));
        QCOMPARE(item("installMessage")->property("text").toString(), error);
        QVERIFY(QFile::exists(bin) && QFile::exists(menu) && QFileInfo(icon).isSymbolicLink());
        QVERIFY(QFile::remove(icon));
        QVERIFY(QFile::rename(savedIcon, icon));

        choose("uninstallUser");
        choose("uninstallUser");
        QTRY_COMPARE(finished.size(), 3);
        QCOMPARE(finished.at(2).first().toString(), QString{});
        QVERIFY(!QFile::exists(bin) && !QFile::exists(menu) && !QFile::exists(icon));
        QVERIFY(!item("uninstallUser")->isVisible());
        QVERIFY(!QSettings().childGroups().contains("keys"));
        QCOMPARE(controller->hotkeys()->rightKey(), "F9");
        QVERIFY(!controller->hotkeys()->globalEnabled());
        QCOMPARE(QSettings().value("miniOffset").toPoint(), QPoint(16, 48));
        capture("uninstalled");
        choose("closeHelp");

        // An interrupted uninstall can leave only a menu entry behind.
        QFile leftover(menu);
        QVERIFY(leftover.open(QIODevice::WriteOnly));
        QCOMPARE(leftover.write(contents), contents.size());
        leftover.close();
        QVERIFY(hasUserInstallation());
        QVERIFY(uninstallForUser().has_value());
        QVERIFY(!hasUserInstallation());
        QVERIFY(uninstallForUser().has_value());
    }

    auto uninstallOfflineShortcuts() -> void
    {
        QVERIFY(!hasUserInstallation());
        const auto dir = settings.filePath("config/dms");
        QVERIFY(QDir().mkpath(dir));
        QFile file(dir + "/global-shortcuts.json");
        const QJsonObject other{{"id", "io.github.pulseclick.PulseClick.Other"}, {"note", "保留"}};
        const QJsonObject own{{"id", appId}, {"shortcuts", QJsonArray{"toggle", "left", "right", "stop"}}};
        const QJsonObject original{{"apps", QJsonArray{own, other}}, {"version", 2}};
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write(QJsonDocument(original).toJson()) > 0);
        file.close();
        QSettings prefs;
        prefs.setValue("keys/global", true);
        prefs.setValue("keys/toggle", "F9");
        prefs.setValue("keys/left", "F5");
        prefs.setValue("keys/right", "F6");
        prefs.setValue("keys/stop", "F7");
        const auto presets = controller->presetNames();
        QVERIFY(uninstallForUser().has_value());
        QVERIFY(!prefs.childGroups().contains("keys"));
        Controller restored;
        restored.hotkeys()->restore();
        QVERIFY(!restored.hotkeys()->busy() && !restored.hotkeys()->globalEnabled());
        QCOMPARE(restored.presetNames(), presets);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto remaining = file.readAll();
        file.close();
        const QJsonObject expected{{"apps", QJsonArray{other}}, {"version", 2}};
        QCOMPARE(QJsonDocument::fromJson(remaining).object(), expected);
        QVERIFY(uninstallForUser().has_value());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), remaining);
        file.close();
        QVERIFY(file.remove());
    }

    auto uninstallDmsService() -> void
    {
        const auto dir = settings.filePath("config/dms");
        QVERIFY(QDir().mkpath(dir));
        QFile file(dir + "/global-shortcuts.json");
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write(R"({"apps":[{"id":"io.github.pulseclick.PulseClick"}]})") > 0);
        file.close();
        QLocalServer server;
        QVERIFY(server.listen(settings.filePath("dms.sock")));
        QVERIFY(qputenv("DMS_SOCKET", QFile::encodeName(server.fullServerName())));
        QSignalSpy finished(controller.get(), &Controller::installationFinished);
        QSettings().setValue("keys/global", true);
        for (bool reject : {true, false}) {
            controller->uninstall();
            QTRY_VERIFY(server.hasPendingConnections());
            auto *socket = server.nextPendingConnection();
            QTRY_VERIFY(socket->canReadLine());
            const auto request = QJsonDocument::fromJson(socket->readLine()).object();
            QCOMPARE(request.value("method").toString(), "globalshortcuts.remove");
            QCOMPARE(request.value("params").toObject().value("appId").toString(), appId);
            socket->write("{\"apiVersion\":47}\n");
            QJsonObject reply{{"id", request.value("id")}};
            if (reject) {
                reply.insert("error", "busy");
            } else {
                QVERIFY(file.remove()); // The service has removed the record.
                reply.insert("result", QJsonObject{{"success", true}});
            }
            socket->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
            QTRY_COMPARE(finished.size(), 1);
            QCOMPARE(!finished.takeFirst().first().toString().isEmpty(), reject);
            QCOMPARE(QSettings().contains("keys/global"), reject);
            QCOMPARE(file.exists(), reject);
        }
        QVERIFY(qunsetenv("DMS_SOCKET"));
    }

    auto brokenShortcutsCanBeRetried() -> void
    {
        const auto dir = settings.filePath("config/dms");
        QVERIFY(QDir().mkpath(dir));
        QFile file(dir + "/global-shortcuts.json");
        const QByteArray partial = R"({"apps":[)";
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(partial), partial.size());
        file.close();
        QVERIFY(installForUser().has_value());
        QSettings().setValue("keys/toggle", "F9");
        const auto result = uninstallForUser();
        QVERIFY(!result && result.error().contains(file.fileName()));
        QVERIFY(hasUserInstallation());
        QCOMPARE(QSettings().value("keys/toggle").toString(), "F9");
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), partial);
        file.close();
        QVERIFY(file.remove());
        QVERIFY(uninstallForUser().has_value());
        QVERIFY(!hasUserInstallation());
        QVERIFY(!QSettings().childGroups().contains("keys"));
    }

    auto systemPalette() -> void
    {
        const auto original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        auto *readout = item("readout");
        auto *canvas = item("rhythmCanvas");
        auto *run = item("runLeft");
        QVERIFY(readout && canvas && run);
        auto *fill = run->property("background").value<QQuickItem *>();
        QVERIFY(fill);
        QSignalSpy painted(canvas, SIGNAL(painted()));
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
        constexpr auto accentRole = QPalette::Accent;
#else
        constexpr auto accentRole = QPalette::Highlight;
#endif
        auto palette = original;
        for (bool dark : {true, false}) {
            palette.setColor(QPalette::Window, QColor(dark ? "#181b23" : "#f7f8fc"));
            palette.setColor(QPalette::Base, QColor(dark ? "#13161d" : "#ffffff"));
            palette.setColor(QPalette::AlternateBase, QColor(dark ? "#222630" : "#eceff6"));
            palette.setColor(QPalette::WindowText, QColor(dark ? "#eef1f7" : "#171a23"));
            palette.setColor(QPalette::Text, palette.color(QPalette::WindowText));
            palette.setColor(QPalette::Highlight, QColor("#365c9c"));
            palette.setColor(QPalette::HighlightedText, Qt::white);
            palette.setColor(accentRole, QColor(dark ? "#9acbff" : "#155b44"));
            painted.clear();
            QApplication::setPalette(palette);
            QTRY_COMPARE(window->color(), palette.color(QPalette::Window));
            QTRY_COMPARE(readout->property("color").value<QColor>(), palette.color(QPalette::WindowText));
            QTRY_COMPARE(fill->property("color").value<QColor>(), palette.color(accentRole));
            QTRY_VERIFY(!painted.isEmpty());
            capture(dark ? "theme-dark" : "theme-light");
        }
    }

    auto windowLayout() -> void
    {
        const auto original = window->size();
        const auto restore = qScopeGuard([&] {
            controller->stop();
            window->resize(original);
            defaults();
        });
        auto *page = item("page");
        auto *preset = item("presetPicker");
        auto *start = item("runLeft");
        auto *stop = item("stopAll");
        auto *hint = item("hint");
        auto *rate = item("rateSlider");
        auto *input = item("rateInput");
        auto *jitter = item("jitterSlider");
        QVERIFY(page && preset && start && stop && hint && rate && input && jitter);
        const auto bounds = [](QQuickItem *target) {
            return target->mapRectToScene(target->boundingRect());
        };

        // A half-screen tile on a 2560 x 1440 desktop at 125% scale.
        window->resize(1012, 1102);
        for (bool boost : {false, true}) {
            controller->current()->setMultiply(boost);
            // Qt Quick lays out the slider on a later frame after a mode change.
            QTRY_COMPARE(bounds(rate).top() > bounds(input).bottom(), !boost);
            capture(boost ? "tall-boost" : "tall-fixed");
            QVERIFY(!page->property("interactive").toBool());
            for (auto margin : {bounds(preset).top(), bounds(start).left(),
                                window->width() - bounds(stop).right(), window->height() - bounds(hint).bottom()})
                QVERIFY(margin > 0 && margin < 64);
            QVERIFY(bounds(rate).bottom() < bounds(jitter).top());
            QVERIFY(bounds(jitter).bottom() < bounds(start).top());
        }

        // At 125% scale the minimum window occupies 550 x 575 physical pixels.
        auto *canvas = item("rhythmCanvas");
        auto *readout = item("readout");
        auto *limit = item("limitSlider");
        auto *right = item("runRight");
        auto *help = item("help");
        QVERIFY(canvas && readout && limit && right && help);
        controller->current()->setJitter(10);
        controller->current()->setLimitEnabled(true);
        window->resize(window->minimumSize());
        QTRY_VERIFY(!canvas->isVisible());
        QTRY_VERIFY(bounds(stop).right() < window->width());
        for (bool boost : {false, true}) {
            choose(boost ? "mode1" : "mode0");
            QCOMPARE(controller->current()->multiply(), boost);
            QTRY_COMPARE(bounds(rate).top() > bounds(input).bottom(), !boost);
            capture(boost ? "min-boost" : "min-fixed");
            QVERIFY(!page->property("interactive").toBool());
            QVERIFY(!canvas->isVisible());
            QCOMPARE(limit->isVisible(), boost);
            for (auto *target : {preset, readout, rate, jitter, start, right, stop, hint}) {
                QVERIFY(target->isVisible());
                QVERIFY2(bounds(page).contains(bounds(target)), qPrintable(target->objectName()));
            }
            if (boost) {
                QVERIFY(bounds(rate).bottom() < bounds(limit).top());
                QVERIFY(bounds(limit).bottom() < bounds(jitter).top());
            }
            QVERIFY(bounds(jitter).bottom() < bounds(start).top());
            QVERIFY(bounds(stop).bottom() < bounds(hint).top());
        }
        // The longer start status must not widen the page and clip the stop button.
        choose("runLeft");
        QVERIFY(controller->current()->waitingForExit());
        capture("min-armed");
        QVERIFY(bounds(page).contains(bounds(help)));
        QVERIFY(bounds(page).contains(bounds(stop)));
        choose("stopAll");
        QTRY_VERIFY(!controller->running());

        // Restore the labels, then the illustration, without pushing actions offscreen.
        for (int height : {550, 620, original.height()}) {
            window->resize(original.width(), height);
            QTRY_COMPARE(page->height(), qreal(height));
            QTRY_VERIFY(!page->property("interactive").toBool());
            QTRY_VERIFY(bounds(hint).bottom() < height);
        }
        QTRY_VERIFY(canvas->isVisible());
        QTRY_COMPARE(page->property("contentY").toReal(), 0);
    }

    auto controls() -> void
    {
        capture("fixed");
        choose("ratePlus");
        QCOMPARE(controller->current()->cps(), 13);
        choose("jitterPlus");
        QCOMPARE(controller->current()->jitter(), 1);
        choose("button1");
        QVERIFY(controller->right());
        choose("mode1");
        QVERIFY(controller->current()->multiply());
        choose("rateMinus");
        QCOMPARE(controller->current()->threshold(), 4);
        QCOMPARE(controller->current()->cps(), 12);
        QCOMPARE(controller->leftButton()->cps(), 13);
        choose("factor3");
        QCOMPARE(controller->current()->factor(), 3);
        controller->current()->setJitter(15);
        capture("boost");
        choose("help");
        QVERIFY(item("portalHelp"));
        QVERIFY(item("portalHelp")->property("text").toString().contains("Portal"));
        capture("guide");
        QTest::keyClick(window, Qt::Key_Escape);
        QTest::qWait(100);
        window->resize(440, 680);
        capture("compact");
        window->resize(720, 680);
        QTest::qWait(100);
        choose("restore");
        QVERIFY(!controller->current()->multiply());
        QVERIFY(controller->right());
        QCOMPARE(controller->current()->jitter(), 0);
        choose("button0");
        QCOMPARE(controller->current()->cps(), 13);
        QCOMPARE(controller->current()->jitter(), 1);
        choose("restore");
    }

    auto numberEntry() -> void
    {
        choose("rateInput");
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_2);
        QTest::keyClick(window, Qt::Key_7);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(controller->current()->cps(), 27);
        choose("rateMinus");
        QCOMPARE(controller->current()->cps(), 26);
        QCOMPARE(item("rateInput")->property("text").toString(), QStringLiteral("26"));
        choose("jitterInput");
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_4);
        QTest::keyClick(window, Qt::Key_0);
        choose("mode1");
        QCOMPARE(controller->current()->jitter(), 40);
        QVERIFY(controller->current()->multiply());
        QCOMPARE(item("rateInput")->property("text").toString(), QStringLiteral("5"));
        choose("restore");
    }

    auto presetsAndCap() -> void
    {
        QCOMPARE(controller->presetNames().size(), 3);
        QVERIFY(!item("limitSwitch")->isVisible());
        choose("presetPicker");
        QTRY_VERIFY(item("preset2"));
        QVERIFY(controller->hotkeys()->editing);
        controller->toggle(controller->right());
        QVERIFY(!controller->running());
        capture("presets");
        choose("preset2");
        QCOMPARE(controller->presetIndex(), 2);
        QVERIFY(!controller->hotkeys()->editing);
        QVERIFY(controller->right() && controller->current()->multiply() && controller->current()->limitEnabled());
        QCOMPARE(controller->current()->limit(), 20);
        QVERIFY(item("limitInput")->isVisible());
        choose("limitMinus");
        QCOMPARE(controller->current()->limit(), 19);
        choose("limitSwitch");
        QVERIFY(!controller->current()->limitEnabled());
        QVERIFY(!item("limitInput")->isVisible());
        choose("limitSwitch");
        QVERIFY(controller->current()->limitEnabled());
        QCOMPARE(controller->current()->limit(), 19);
        choose("limitInput");
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_1);
        QTest::keyClick(window, Qt::Key_6);
        choose("factor3");
        QCOMPARE(controller->current()->limit(), 16);
        capture("limit");
        window->resize(440, 680);
        capture("limit-compact");
        choose("presetPicker");
        choose("savePreset");
        choose("savePreset");
        QVERIFY(!item("presetWarning")->property("text").toString().isEmpty());
        item("presetNameInput")->setProperty("text", "  快速连点 ");
        choose("savePreset");
        QVERIFY(item("presetWarning")->property("text").toString().contains("同名"));
        item("presetNameInput")->setProperty("text", "  我的预设  ");
        choose("savePreset");
        QCOMPARE(controller->presetIndex(), 3);
        QCOMPARE(controller->presetNames().last(), "我的预设");
        QCOMPARE(controller->current()->factor(), 3);
        QCOMPARE(controller->current()->limit(), 16);
        choose("limitPlus");
        QCOMPARE(controller->current()->limit(), 17);
        choose("presetPicker");
        choose("renamePreset");
        item("presetNameInput")->setProperty("text", "备用");
        choose("savePreset");
        QCOMPARE(controller->presetNames().last(), "备用");
        QCOMPARE(item("presetPicker")->property("text").toString(), "备用");
        {
            QSettings().sync();
            Controller restored;
            QCOMPARE(restored.presetIndex(), 3);
            QCOMPARE(restored.presetNames(), controller->presetNames());
            QVERIFY(restored.current()->limitEnabled() && restored.current()->multiply() && restored.right());
            QCOMPARE(restored.current()->limit(), 17);
            QCOMPARE(restored.hotkeys()->rightKey(), controller->hotkeys()->rightKey());
            QCOMPARE(QSettings().value("miniOffset").toPoint(), QPoint(16, 48));
        }
        choose("presetPicker");
        choose("deletePreset");
        choose("cancelPreset");
        QCOMPARE(controller->presetIndex(), 3);
        choose("deletePreset");
        choose("savePreset");
        QCOMPARE(controller->presetIndex(), 2);
        QCOMPARE(controller->current()->limit(), 16);
        QCOMPARE(controller->presetNames().size(), 3);
        controller->selectPreset(0);
        QVERIFY(!controller->right() && !controller->current()->multiply() && !controller->current()->limitEnabled());
        QCOMPARE(controller->current()->cps(), 12);
        window->resize(720, 680);
        QTest::qWait(80);
    }

    auto shortcuts() -> void
    {
        auto *bindings = controller->hotkeys();
        QVERIFY(bindings->apply("F8", "invalid key", "").contains("有效按键"));
        QVERIFY(!bindings->busy());
        QVERIFY(!bindings->apply("F6", "F6", "").isEmpty());
        QVERIFY(!bindings->apply("Ctrl+M", "", "").isEmpty());
        QCOMPARE(bindings->record(Qt::Key_F10, int(Qt::AltModifier)), "Alt+F10");
        choose("shortcuts");
        QVERIFY(bindings->editing);
        QVERIFY(!item("globalSwitch"));
        QVERIFY(item("leftRecord")->isEnabled());
        QVERIFY(item("rightRecord")->isEnabled());
        QVERIFY(item("stopRecord")->isEnabled());
        choose("leftRecord");
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(item("leftField")->property("text").toString(), "Ctrl+Shift+K");
        choose("rightRecord");
        QTest::keyClick(window, Qt::Key_F9);
        QCOMPARE(item("rightField")->property("text").toString(), "F9");
        choose("stopRecord");
        QTest::keyClick(window, Qt::Key_F10);
        QCOMPARE(item("stopField")->property("text").toString(), "F10");
        capture("shortcuts");
        choose("leftClear");
        choose("rightClear");
        choose("stopClear");
        QVERIFY(item("keyNotice")->property("text").toString().contains("停用"));
        choose("saveShortcuts");
        QTRY_VERIFY(!bindings->editing);
        QVERIFY(!bindings->globalEnabled());
        QVERIFY(bindings->leftLabel().isEmpty());
        QVERIFY(bindings->leftKey().isEmpty() && bindings->rightKey().isEmpty() && bindings->stopKey().isEmpty());
        QTest::keyClick(window, Qt::Key_F8);
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(!controller->running());
    }

    auto miniDrag() -> void
    {
        QTRY_VERIFY(window->isActive());
        controller->showMini();
        QTRY_VERIFY(mini() && mini()->isExposed());
        // Hiding the main window can deactivate the app asynchronously.
        // Qt cancels any pointer grab in progress on deactivation.
        QTRY_VERIFY(!window->isActive());
        const bool layered = mini()->property("layered").toBool();
        if (mini()->property("nativeDrag").toBool()) {
            controller->showMain();
            QSKIP("The compositor moves ordinary Wayland windows");
        }

        // On the offscreen platform, simulate a layer surface whose input
        // coordinates still refer to its position at the start of the drag.
        mini()->setProperty("layered", true);
        const auto initial = controller->miniMargins();
        auto *preview = mini()->findChild<QQuickWindow *>("miniDragPreview");
        QTest::mousePress(mini(), Qt::LeftButton, {}, {100, 25});
        QTest::mouseMove(mini(), {70, 40});
        QTRY_COMPARE(controller->miniMargins(), initial + QMargins(0, 15, 30, 0));
        if (layered) {
            QVERIFY(preview);
            QTRY_VERIFY(preview->isExposed());
            QVERIFY(preview->flags().testFlag(Qt::WindowTransparentForInput));
            QTRY_COMPARE(mini()->contentItem()->opacity(), 0);
        }
        QTest::mouseMove(mini(), {50, 55});
        QCOMPARE(controller->miniMargins(), initial + QMargins(0, 30, 50, 0));
        QCOMPARE(QSettings().value("miniOffset").toPoint(), QPoint(initial.right(), initial.top()));
        QTest::mouseMove(mini(), {90, 30});
        QTest::mouseRelease(mini(), Qt::LeftButton, {}, {90, 30});
        QCOMPARE(controller->miniMargins(), initial + QMargins(0, 5, 10, 0));
        QCOMPARE(QSettings().value("miniOffset").toPoint(), QPoint(initial.right() + 10, initial.top() + 5));
        QVERIFY(!preview || !preview->isVisible());
        QCOMPARE(mini()->contentItem()->opacity(), 1);
        mini()->setProperty("layered", layered);
        controller->moveMini(controller->miniMargins(), 10, -5);
        controller->saveMiniPosition();
        controller->showMain();
        QTRY_VERIFY(window->isExposed());
    }

    auto miniControls() -> void
    {
        const int before = presses.load();
        defaults();
        choose("openMini");
        QVERIFY(mini());
        QTRY_VERIFY(mini()->isExposed());
        QVERIFY(!window->isVisible());
        QCOMPARE(mini()->size(), QSize(330, 116));
        // Resetting options preserves the last run's click count.
        QCOMPARE(miniText("miniState"), controller->current()->total()
                     ? QStringLiteral("已停止") : QStringLiteral("就绪"));
        QCOMPARE(miniText("miniMode"), QStringLiteral("左键 · 固定"));
        QCOMPARE(miniText("miniRate"), QStringLiteral("12"));
        capture("mini", mini());

        if (!mini()->property("nativeDrag").toBool()) {
            const auto initial = controller->miniMargins();
            // Preserve fractional screen coordinates until the final QTest event.
            const auto destination = mini()->mapToGlobal(QPointF(35, 38));
            QTest::mousePress(mini(), Qt::LeftButton, {}, {60, 23});
            QTest::mouseMove(mini(), {35, 38}, 25);
            QTest::mouseRelease(mini(), Qt::LeftButton, {}, mini()->mapFromGlobal(destination).toPoint());
            QTest::qWait(110);
            const auto moved = controller->miniMargins();
            QCOMPARE(moved.right(), initial.right() + 25);
            QCOMPARE(moved.top(), initial.top() + 15);
            choose("miniGrip", mini(), Qt::RightButton);
            QTest::qWait(100);
            QVERIFY(controller->miniMargins().top() > moved.top());
            controller->moveMini(moved, -10000, 10000);
            QVERIFY(controller->miniMargins().right() < mini()->screen()->availableSize().width());
            controller->moveMini(moved, 10000, -10000);
            QCOMPARE(controller->miniMargins(), QMargins());
            controller->moveMini({}, -16, 48);
            controller->saveMiniPosition();
        }
        choose("miniRunLeft", mini());
        QTRY_VERIFY(controller->running());
        QVERIFY(controller->current()->waitingForExit());
        QCOMPARE(miniText("miniState"), QStringLiteral("移出启动"));
        capture("mini-armed", mini());
        choose("miniRunLeft", mini());
        QTRY_VERIFY(!controller->running());
        choose("miniRunRight", mini());
        QVERIFY(controller->rightButton()->waitingForExit());
        QTest::keyClick(mini(), Qt::Key_Escape);
        QVERIFY(!controller->running());
        QCOMPARE(presses.load(), before);
        choose("miniExpand", mini());
        QTRY_VERIFY(window->isExposed());
        QVERIFY(!mini()->isVisible());
        QTRY_VERIFY(window->isActive());
        QTest::keyClick(window, Qt::Key_M, Qt::ControlModifier);
        QTRY_VERIFY(mini()->isExposed());
        controller->showMain();
        QTRY_VERIFY(window->isExposed());
        QVERIFY(!mini()->isVisible());
    }

    auto miniMiddleClickClosesWindow() -> void
    {
        defaults();
        controller->setCloseToTray(true);
        controller->showMini();
        QTRY_VERIFY(mini() && mini()->isExposed());
        choose("miniRunLeft", mini());
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(mini(), &leave);
        QTRY_VERIFY(controller->leftButton()->total() > 0);
        choose("miniRunRight", mini());
        QVERIFY(controller->leftButton()->paused());
        QVERIFY(controller->rightButton()->waitingForExit());

        choose("miniGrip", mini(), Qt::MiddleButton);
        QVERIFY(!mini()->isVisible() && !window->isVisible());
        QTRY_VERIFY(!controller->running());
        QCOMPARE(presses.load(), releases.load());

        // A middle click over a button must close Mini without activating it.
        controller->setCloseToTray(false);
        controller->showMini();
        QTRY_VERIFY(mini()->isExposed());
        controller->startFromTray(false);
        QVERIFY(controller->leftButton()->trayCountdown());
        choose("miniExpand", mini(), Qt::MiddleButton);
        QVERIFY(!mini()->isVisible() && !window->isVisible());
        QVERIFY(!controller->running());
        controller->showMain();
        QTRY_VERIFY(window->isExposed());
    }

    auto keyboardAndStop() -> void
    {
        QTRY_VERIFY(window->isActive());
        defaults();
        controller->current()->setCps(1);
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        const int before = presses.load();
        controller->hotkeys()->toggleRequested(false);
        QVERIFY(controller->running());
        QVERIFY(!controller->current()->waitingForExit());
        QTRY_COMPARE_WITH_TIMEOUT(presses.load(), before + 1, 350);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!controller->running());
        QCOMPARE(presses.load(), releases.load());
        defaults();
    }

    auto escapeWithHelpOpen() -> void
    {
        defaults();
        auto *guide = window->findChild<QObject *>("guide");
        QVERIFY(guide);
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        controller->toggle(false);
        controller->toggle(true);
        QTRY_VERIFY(controller->leftButton()->total() && controller->rightButton()->total());
        choose("help");
        QVERIFY(guide->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!guide->property("visible").toBool());
        QTRY_VERIFY(!controller->running());
        QCOMPARE(presses.load(), releases.load());

        const auto before = presses.load();
        choose("runLeft");
        controller->startFromTray(true);
        QVERIFY(controller->leftButton()->waitingForExit());
        QVERIFY(controller->rightButton()->trayCountdown());
        choose("help");
        QVERIFY(guide->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!guide->property("visible").toBool());
        QVERIFY(!controller->running());
        QCoreApplication::sendEvent(window, &leave);
        QCOMPARE(presses.load(), before);
    }

    auto immediateGlobalToggle() -> void
    {
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        const int before = presses.load();
        controller->hotkeys()->toggleRequested(false);
        QTRY_VERIFY_WITH_TIMEOUT(presses.load() > before, 350);
        controller->hotkeys()->toggleRequested(false);
        QTRY_VERIFY(!controller->running());
        QCOMPARE(presses.load(), releases.load());
    }

    auto heldButtonDoesNotStart() -> void
    {
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        const int before = presses.load();
        simulatedHeld[0] = true;
        controller->toggle(controller->right());
        QTRY_VERIFY_WITH_TIMEOUT(!controller->running(), 350);
        simulatedHeld[0] = false;
        QCOMPARE(presses.load(), before);
        QVERIFY(controller->current()->message().contains("松开"));
    }

    auto cancelBeforeLeaving() -> void
    {
        const int before = presses.load();
        choose("runLeft");
        QVERIFY(controller->current()->waitingForExit());
        QTest::mouseClick(window, Qt::MiddleButton, Qt::NoModifier, {6, 6});
        QVERIFY(controller->current()->waitingForExit());
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!controller->running());
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        QTest::qWait(75);
        QCOMPARE(presses.load(), before);
    }

    auto statusAndRetry() -> void
    {
        auto *left = controller->leftButton();
        auto *right = controller->rightButton();
        failOpen[0] = true;
        controller->check();
        QCOMPARE(left->error(), QStringLiteral("模拟权限不足"));
        QCOMPARE(left->mouseCount(), 1);
        QVERIFY(right->error().isEmpty());
        failOpen[0] = false;
        controller->check();
        QVERIFY(left->error().isEmpty());
    }

    auto failedStartKeepsOtherButtonRunning() -> void
    {
        defaults();
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        auto *left = controller->leftButton();
        auto *right = controller->rightButton();
        controller->toggle(true);
        QTRY_VERIFY(right->total() > 0);
        const int before = sent[0].load();
        failOpen[0] = true;
        controller->toggle(false);
        QTRY_VERIFY(!left->running());
        failOpen[0] = false;
        QCOMPARE(sent[0].load(), before);
        QCOMPARE(left->error(), QStringLiteral("模拟权限不足"));
        QVERIFY(right->live() && right->error().isEmpty());
        controller->toggle(false);
        QTRY_VERIFY(left->total() > 0 && left->error().isEmpty());
        controller->stop();
        QTRY_VERIFY(!controller->running());
    }

    auto simulateBoost() -> void
    {
        const int before = presses.load();
        controller->setRight(true);
        controller->current()->setMultiply(true);
        controller->current()->setThreshold(3);
        controller->current()->setFactor(3);
        controller->toggle(controller->right());
        QEvent outside(QEvent::Leave);
        QCoreApplication::sendEvent(window, &outside);
        QTRY_VERIFY_WITH_TIMEOUT(!controller->current()->waitingForExit(), 350);
        QVERIFY(controller->running());
        QTRY_VERIFY(simulatedRight.load());
        controller->showMini();
        QTRY_VERIFY(mini() && mini()->isExposed());
        QCOMPARE(miniText("miniState"), QStringLiteral("等待达标"));
        QCOMPARE(miniText("miniMode"), QStringLiteral("右键 · 3× 倍增"));
        QEnterEvent enter(QPointF(2, 2), QPointF(2, 2), QPointF(2, 2));
        QCoreApplication::sendEvent(mini(), &enter);
        QCOMPARE(miniText("miniState"), QStringLiteral("已暂停"));
        for (int i = 0; i < 3; ++i)
            manual(BTN_RIGHT);
        QCOMPARE(controller->current()->physical(), 0);
        QCOMPARE(presses.load(), before);
        QCoreApplication::sendEvent(mini(), &outside);
        QCOMPARE(miniText("miniState"), QStringLiteral("等待达标"));
        manual(BTN_LEFT);
        manual(BTN_RIGHT);
        manual(BTN_RIGHT);
        QCOMPARE(presses.load(), before);
        manual(BTN_RIGHT);
        QTRY_COMPARE(presses.load(), before + 2);
        QTRY_COMPARE(releases.load(), before + 2);
        QCOMPARE(controller->current()->physical(), 3);
        QCOMPARE(miniText("miniState"), QStringLiteral("倍增中"));
        QCOMPARE(miniText("miniRate"), QStringLiteral("5"));
        QCOMPARE(miniText("miniDetail"), QStringLiteral("手动 3  补 2"));
        capture("mini-boost", mini());
        // Even if an unrelated button reaches the worker, it is neither a
        // physical click for this mode nor a stop command.
        manual(BTN_MIDDLE);
        QVERIFY(controller->running());
        QCOMPARE(controller->current()->physical(), 3);
        controller->hotkeys()->stopRequested();
        QTRY_VERIFY(!controller->running());
        QCOMPARE(controller->current()->total(), qulonglong(2));
        controller->showMain();
        QTRY_VERIFY(window->isExposed());
    }

    auto simulateFixed() -> void
    {
        defaults();
        controller->current()->setCps(20);
        const int before = presses.load();
        QTest::qWait(80);
        choose("runLeft");
        QVERIFY(controller->running());
        QVERIFY(controller->current()->waitingForExit());
        QTest::qWait(100);
        QCOMPARE(presses.load(), before);
        controller->current()->setCps(1);
        QCOMPARE(controller->current()->cps(), 20); // options frozen during the run
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        QTRY_VERIFY_WITH_TIMEOUT(presses.load() >= before + 4, 550);
        const int prior = presses.load();
        manual(BTN_MIDDLE);
        QTRY_VERIFY_WITH_TIMEOUT(presses.load() > prior, 350);
        QVERIFY(controller->running());
        QVERIFY(!simulatedRight.load());
        controller->showMini();
        QTRY_VERIFY(mini() && mini()->isExposed());
        QCOMPARE(miniText("miniState"), QStringLiteral("连点中"));
        QTest::qWait(1000);
        QVERIFY(miniText("miniRate").toInt() > 0);
        capture("mini-live", mini());
        QEnterEvent enter(QPointF(2, 2), QPointF(2, 2), QPointF(2, 2));
        QCoreApplication::sendEvent(mini(), &enter);
        QVERIFY(controller->current()->paused());
        QCOMPARE(miniText("miniState"), QStringLiteral("已暂停"));
        QCOMPARE(miniText("miniRate"), QStringLiteral("0"));
        QCOMPARE(miniText("miniDetail"), QStringLiteral("移出后继续"));
        QTRY_COMPARE(presses.load(), releases.load());
        const int onReturn = presses.load();
        capture("mini-paused", mini());
        QCOMPARE(presses.load(), onReturn);
        QCOMPARE(controller->current()->total(), qulonglong(onReturn - before));
        QCoreApplication::sendEvent(mini(), &leave);
        QTRY_VERIFY_WITH_TIMEOUT(presses.load() >= onReturn + 2, 450);
        QVERIFY(controller->current()->total() > qulonglong(onReturn - before));
        QCOMPARE(miniText("miniState"), QStringLiteral("连点中"));
        QCoreApplication::sendEvent(mini(), &enter);
        choose("miniRunLeft", mini());
        QTRY_VERIFY(!controller->running());
        QCOMPARE(miniText("miniState"), QStringLiteral("已停止"));
        QCOMPARE(presses.load(), releases.load());
        QCoreApplication::sendEvent(mini(), &leave);
        controller->showMain();
        const int stopped = presses.load();
        QTest::qWait(110);
        QCOMPARE(presses.load(), stopped);
    }

    auto miniThresholdFallback() -> void
    {
        defaults();
        controller->current()->setMultiply(true);
        controller->current()->setThreshold(2);
        controller->current()->setFactor(5);
        controller->current()->setLimitEnabled(true);
        controller->current()->setLimit(3);
        controller->showMini();
        QTRY_VERIFY(mini() && mini()->isExposed());
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(mini(), &leave);
        controller->toggle(controller->right());
        QTest::qWait(80);
        manual(BTN_LEFT);
        QTest::qWait(400);
        manual(BTN_LEFT);
        QTRY_COMPARE(controller->current()->generated(), 1);
        QCOMPARE(miniText("miniState"), "已达上限");
        QCOMPARE(item("status")->property("text").toString(), "左键 · 已达上限");
        QCOMPARE(miniText("miniRate"), "3");
        QTRY_COMPARE(controller->current()->physical(), 1);
        QCOMPARE(controller->current()->generated(), 1);
        QCOMPARE(miniText("miniState"), "等待达标");
        QCOMPARE(item("status")->property("text").toString(), "左键 · 等待达标");
        QCOMPARE(miniText("miniDetail"), "手速 1 / 2");
        QCOMPARE(miniText("miniRate"), "1");
        controller->stop();
        QTRY_VERIFY(!controller->running());
        controller->showMain();
        QTRY_VERIFY(window->isExposed());
        defaults();
    }

    auto independentButtons() -> void
    {
        defaults();
        auto *left = controller->leftButton();
        auto *right = controller->rightButton();
        const auto beforeLeft = sent[0].load();
        const auto beforeRight = sent[1].load();
        left->setCps(20);
        choose("runLeft");
        QVERIFY(left->waitingForExit());
        choose("button1");
        QVERIFY(controller->right());
        QVERIFY(item("mode1")->isEnabled());
        choose("mode1");
        right->setThreshold(2);
        right->setFactor(3);
        right->setLimitEnabled(true);
        right->setLimit(4);
        QVERIFY(right->multiply() && !left->multiply());
        choose("runRight");
        QVERIFY(left->waitingForExit() && right->waitingForExit());
        QCOMPARE(presses.load(), beforeLeft + beforeRight);
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        QTRY_VERIFY(sent[0].load() >= beforeLeft + 3);
        QVERIFY(left->live() && right->live());
        manual(BTN_RIGHT);
        QCOMPARE(sent[1].load(), beforeRight);
        manual(BTN_RIGHT);
        QTRY_COMPARE(sent[1].load(), beforeRight + 2);
        QTRY_VERIFY(right->limitReached());
        QVERIFY(left->physical() == 0 && right->physical() == 2);
        const auto running = sent[0].load();
        capture("dual-live");
        controller->showMini();
        QTRY_VERIFY(mini() && mini()->isExposed());
        QCOMPARE(miniText("miniState"), "已达上限");
        QCOMPARE(miniText("miniRate"), "4");
        QCOMPARE(item("miniStateLeft", mini()->contentItem())->property("text").toString(), "连点中");
        capture("mini-dual", mini());
        QVERIFY(sent[0].load() > running);
        QEnterEvent enter(QPointF(2, 2), QPointF(2, 2), QPointF(2, 2));
        QCoreApplication::sendEvent(mini(), &enter);
        QVERIFY(left->paused() && right->paused());
        QCOMPARE(miniText("miniState"), "已暂停");
        choose("miniRunRight", mini());
        QTRY_VERIFY(!right->running());
        QCOMPARE(right->total(), qulonglong(2));
        QVERIFY(left->paused());
        const auto count = sent[0].load();
        QTest::qWait(120);
        QCOMPARE(sent[0].load(), count);
        QCoreApplication::sendEvent(mini(), &leave);
        QTRY_VERIFY(sent[0].load() >= count + 2);
        QVERIFY(!right->running());
        QCOMPARE(sent[1].load(), beforeRight + 2);
        right->setMultiply(false);
        right->setCps(30);
        choose("miniRunRight", mini());
        QVERIFY(right->waitingForExit() && left->paused());
        QCoreApplication::sendEvent(mini(), &leave);
        QTRY_VERIFY(sent[1].load() >= beforeRight + 4);
        QVERIFY(!left->paused() && !right->paused());
        QVERIFY(left->total() > qulonglong(running - beforeLeft));
        choose("miniStopAll", mini());
        QTRY_VERIFY(!controller->running());
        QCOMPARE(sent[0].load(), released[0].load());
        QCOMPARE(sent[1].load(), released[1].load());
        controller->showMain();
        QTRY_VERIFY(window->isExposed());
        defaults();
    }

    auto expandPausedMini() -> void
    {
        defaults();
        controller->showMini();
        QTRY_VERIFY(mini() && mini()->isExposed());
        choose("miniRunLeft", mini());
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(mini(), &leave);
        auto *left = controller->leftButton();
        QTRY_VERIFY(left->total() > 0);
        QEnterEvent enter(QPointF(2, 2), QPointF(2, 2), QPointF(2, 2));
        QCoreApplication::sendEvent(mini(), &enter);
        QVERIFY(left->paused());
        choose("miniExpand", mini());
        QTRY_VERIFY(window->isExposed());
        QVERIFY(!left->paused());
        const auto before = left->total();
        QTRY_VERIFY(left->total() > before);
        controller->stop();
        QTRY_VERIFY(!controller->running());
    }

    auto independentHoldsAndStop() -> void
    {
        defaults();
        auto *left = controller->leftButton();
        auto *right = controller->rightButton();
        left->setCps(40);
        right->setCps(20);
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        controller->toggle(false);
        QTRY_VERIFY(left->total() >= 3);
        simulatedHeld[1] = true;
        controller->toggle(true);
        QTRY_VERIFY(!right->running());
        simulatedHeld[1] = false;
        QVERIFY(right->message().contains("松开"));
        QVERIFY(left->live());
        const auto original = left->total();
        controller->toggle(true);
        QTRY_VERIFY(right->total() > 1);
        QVERIFY(left->total() > original);
        button(BTN_LEFT, true);
        QTest::qWait(60);
        const auto held = sent[0].load();
        const auto other = sent[1].load();
        QTRY_VERIFY(sent[1].load() >= other + 3);
        QCOMPARE(sent[0].load(), held);
        button(BTN_LEFT, false);
        QTRY_VERIFY(sent[0].load() >= held + 2);
        const auto stillRunning = right->total();
        controller->toggle(false);
        QTRY_VERIFY(!left->running());
        QCOMPARE(sent[0].load(), released[0].load());
        choose("button0");
        choose("ratePlus");
        QCOMPARE(left->cps(), 41);
        right->setCps(60);
        QCOMPARE(right->cps(), 20);
        QTRY_VERIFY(right->total() > stillRunning);
        choose("runLeft");
        QVERIFY(left->waitingForExit() && right->live());
        choose("stopAll");
        QTRY_VERIFY(!controller->running());
        const auto stopped = presses.load();
        QCoreApplication::sendEvent(window, &leave);
        QTest::qWait(110);
        QCOMPARE(presses.load(), stopped);
        QCOMPARE(sent[1].load(), released[1].load());
        defaults();
    }

    auto independentRateWindows() -> void
    {
        defaults();
        auto *left = controller->leftButton();
        auto *right = controller->rightButton();
        for (auto *side : {left, right}) {
            side->setMultiply(true);
            side->setLimitEnabled(true);
            side->setThreshold(2);
            side->setFactor(5);
        }
        left->setLimit(3);
        right->setLimit(4);
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        controller->toggle(false);
        controller->toggle(true);
        QTest::qWait(80);
        manual(BTN_LEFT);
        manual(BTN_RIGHT);
        QCOMPARE(left->total(), qulonglong(0));
        QCOMPARE(right->total(), qulonglong(0));
        manual(BTN_LEFT);
        QTRY_COMPARE(left->total(), qulonglong(1));
        QCOMPARE(right->total(), qulonglong(0));
        manual(BTN_RIGHT);
        QTRY_COMPARE(right->total(), qulonglong(2));
        QVERIFY(left->limitReached() && right->limitReached());
        controller->toggle(true);
        QTRY_VERIFY(!right->running());
        QVERIFY(left->limitReached());
        QCOMPARE(left->physical(), 2);
        QCOMPARE(left->generated(), 1);
        controller->toggle(true);
        QTest::qWait(75);
        manual(BTN_RIGHT);
        QCOMPARE(right->total(), qulonglong(0));
        QCOMPARE(right->physical(), 1);
        QVERIFY(left->limitReached());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!controller->running());
        defaults();
    }

    auto rapidDualStop() -> void
    {
        defaults();
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        for (int i = 0; i < 12; ++i) {
            controller->toggle(false);
            controller->toggle(true);
            if (i % 2)
                QTest::qWait(2);
            controller->stop();
            QTRY_VERIFY_WITH_TIMEOUT(!controller->running(), 500);
            for (bool right : {false, true})
                QCOMPARE(sent[right].load(), released[right].load());
        }
        const auto stopped = presses.load();
        QTest::qWait(120);
        QCOMPARE(presses.load(), stopped);
    }

    auto droppedInputStopsBoth() -> void
    {
        defaults();
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        controller->toggle(false);
        controller->toggle(true);
        QTRY_VERIFY(controller->leftButton()->total() && controller->rightButton()->total());

        input_event dropped{};
        dropped.type = EV_SYN;
        dropped.code = SYN_DROPPED;
        QCOMPARE(::write(events[0][1], &dropped, sizeof(dropped)), ssize_t(sizeof(dropped)));
        QTRY_VERIFY(!controller->running());
        for (bool right : {false, true}) {
            QVERIFY(controller->button(right)->error().contains("事件丢失"));
            QCOMPARE(sent[right].load(), released[right].load());
        }
        controller->check();
    }

    auto sharedOutputFailure() -> void
    {
        defaults();
        auto *left = controller->leftButton();
        auto *right = controller->rightButton();
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        controller->toggle(false);
        controller->toggle(true);
        QTRY_VERIFY(left->total() && right->total());
        failNextPress[1] = true;
        QTRY_VERIFY(!controller->running());
        QVERIFY(left->error().contains("写入失败") && right->error().contains("写入失败"));
        for (bool side : {false, true})
            QCOMPARE(sent[side].load(), released[side].load());

        controller->toggle(false);
        QTRY_VERIFY(left->total() && left->error().isEmpty());
        controller->startFromTray(true);
        QVERIFY(right->trayCountdown());
        failNextPress[0] = true;
        QTRY_VERIFY_WITH_TIMEOUT(!controller->running(), 1000);
        QVERIFY(left->error().contains("写入失败"));
        QVERIFY(!right->trayCountdown());
        controller->check();
        QVERIFY(left->error().isEmpty() && right->error().isEmpty());
    }

    auto portalLossStopsTask() -> void
    {
        if (!qEnvironmentVariableIsSet("PULSE_PRIVATE_BUS"))
            QSKIP("Needs a private test bus");
        Desktop desktop;
        QVERIFY(desktop.bus.registerVirtualObject(root, &desktop, QDBusConnection::SubPath));
        QVERIFY(desktop.bus.registerService(service));
        auto *keys = controller->hotkeys();
        defaults();
        controller->current()->setCps(20);
        QVERIFY(keys->apply("F8", "F9", "F10").isEmpty());
        QTRY_VERIFY(keys->globalEnabled());
        QVERIFY(item("hint")->property("text").toString().contains("Alt+F7"));
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        const auto start = presses.load();
        desktop.key("Activated", "left");
        desktop.key("Deactivated", "left");
        QTRY_VERIFY(presses.load() >= start + 2);
        const auto beforeRight = sent[1].load();
        desktop.key("Activated", "right");
        desktop.key("Deactivated", "right");
        QTRY_VERIFY(sent[1].load() > beforeRight);
        QVERIFY(controller->leftButton()->live());
        desktop.key("Activated", "left");
        desktop.key("Deactivated", "left");
        QTRY_VERIFY(!controller->leftButton()->running());
        QVERIFY(controller->rightButton()->live());
        desktop.key("Activated", "left");
        desktop.key("Deactivated", "left");
        QTRY_VERIFY(controller->leftButton()->total() >= 1 && controller->leftButton()->live());
        QVERIFY(controller->rightButton()->live());
        desktop.key("Activated", "stop");
        desktop.key("Deactivated", "stop");
        QTRY_VERIFY(!controller->running());
        QCOMPARE(presses.load(), releases.load());
        for (const auto *id : {"left", "right"}) {
            desktop.key("Activated", id);
            desktop.key("Deactivated", id);
        }
        QTRY_VERIFY(controller->leftButton()->live() && controller->rightButton()->live());
        auto closed = QDBusMessage::createSignal(desktop.path, "org.freedesktop.portal.Session", "Closed");
        closed << QVariantMap{};
        QVERIFY(desktop.bus.send(closed));
        QTRY_VERIFY(!keys->globalEnabled() && !controller->running());
        QVERIFY(controller->stoppedForShortcut());
        QVERIFY(item("hint")->property("text").toString().contains("快捷键"));
        controller->showMini();
        QTRY_VERIFY(mini() && mini()->isExposed());
        QCOMPARE(miniText("miniState"), "热键失效");
        auto *other = item("miniStateRight", mini()->contentItem());
        QVERIFY(other);
        QCOMPARE(other->property("text").toString(), "热键失效");
        controller->leftButton()->setCps(21);
        QVERIFY(other->property("text").toString() != "热键失效");
        controller->showMain();
        QTRY_VERIFY(window->isExposed());
        QCOMPARE(presses.load(), releases.load());
        const auto stopped = presses.load();
        QTest::qWait(150);
        QCOMPARE(presses.load(), stopped);
        choose("shortcuts");
        choose("saveShortcuts");
        QTRY_VERIFY(keys->globalEnabled());
        QTRY_VERIFY(!keys->editing);
        QCOMPARE(desktop.requested.size(), 3);
        QVERIFY(!controller->running());
        QVERIFY(!controller->stoppedForShortcut());
        controller->setCloseToTray(true);
        window->close();
        QVERIFY(!window->isVisible());
        controller->startFromTray(false);
        controller->startFromTray(true);
        QVERIFY(controller->rightButton()->trayCountdown());
        QVERIFY(controller->current()->trayCountdown() && !mini()->isVisible());
        desktop.key("Activated", "stop");
        desktop.key("Deactivated", "stop");
        QTRY_VERIFY(!controller->running());
        QCOMPARE(presses.load(), stopped);
        controller->showMain();
        QTRY_VERIFY(window->isExposed());
        controller->setCloseToTray(false);
        choose("runLeft");
        QVERIFY(controller->current()->waitingForExit());
        QVERIFY(desktop.bus.unregisterService(service));
        QTRY_VERIFY(!keys->globalEnabled() && !controller->running());
        QCoreApplication::sendEvent(window, &leave);
        QTest::qWait(80);
        QCOMPARE(presses.load(), stopped);
        desktop.bus.unregisterObject(root);
        QVERIFY(keys->apply({}, {}, {}).isEmpty());
        defaults();
    }

    auto trayControls() -> void
    {
        Tray tray(*controller);
        auto *icon = tray.findChild<QSystemTrayIcon *>();
        QVERIFY(icon && icon->contextMenu());
        const auto menu = icon->contextMenu()->actions();
        auto *picker = menu.at(2)->menu();
        auto *start = icon->contextMenu()->findChild<QAction *>("trayLeft");
        auto *second = icon->contextMenu()->findChild<QAction *>("trayRight");
        auto *stop = icon->contextMenu()->findChild<QAction *>("trayStop");
        QVERIFY(start && second && stop);
        QVERIFY(picker && picker->isEnabled());
        QVERIFY(start->isEnabled() && !stop->isEnabled());
        picker->actions().at(1)->trigger();
        QCOMPARE(controller->current()->cps(), 30);
        QCOMPARE(controller->presetIndex(), 1);
        QVERIFY(picker->actions().at(1)->isChecked());
        QCOMPARE(icon->toolTip(), QStringLiteral("PulseClick · 快速连点 · 就绪"));
        const auto before = presses.load();
        start->trigger();
        QVERIFY(controller->current()->trayCountdown());
        QCOMPARE(icon->toolTip(), QStringLiteral("PulseClick · 快速连点 · 左键即将启动 · 右键就绪"));
        icon->activated(QSystemTrayIcon::MiddleClick);
        QVERIFY(controller->current()->trayCountdown());
        QVERIFY(!picker->isEnabled() && start->isEnabled() && stop->isEnabled());
        QVERIFY(start->text().contains("取消左键"));
        second->trigger();
        QVERIFY(controller->rightButton()->trayCountdown());
        QCOMPARE(icon->toolTip(), QStringLiteral("PulseClick · 快速连点 · 双键即将启动"));
        second->trigger();
        QVERIFY(!controller->rightButton()->running());
        QVERIFY(controller->leftButton()->trayCountdown());
        controller->selectPreset(0);
        QVERIFY(!controller->copyPreset("运行时复制").isEmpty());
        QVERIFY(!controller->renamePreset("运行时改名").isEmpty());
        controller->deletePreset();
        QCOMPARE(controller->presetIndex(), 1);
        QCOMPARE(controller->presetNames().size(), 3);
        QCOMPARE(presses.load(), before);
        stop->trigger();
        QVERIFY(!controller->running());
        controller->setCloseToTray(true);
        window->close();
        QTRY_VERIFY(!window->isVisible());
        start->trigger();
        QTRY_VERIFY(mini() && mini()->isExposed());
        QVERIFY(controller->current()->trayCountdown());
        QTRY_VERIFY_WITH_TIMEOUT(presses.load() > before, 3100);
        QVERIFY(!controller->current()->trayCountdown());
        stop->trigger();
        QTRY_VERIFY(!controller->running());
        QCOMPARE(presses.load(), releases.load());
        icon->activated(QSystemTrayIcon::Trigger);
        QTRY_VERIFY(window->isExposed());
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        const int resumed = presses.load();
        controller->toggle(controller->right());
        QTRY_VERIFY(presses.load() > resumed);
        window->close();
        QTRY_VERIFY(!controller->running() && !window->isVisible());
        QCOMPARE(presses.load(), releases.load());
        start->trigger();
        QTRY_VERIFY(mini() && mini()->isExposed());
        QVERIFY(controller->current()->trayCountdown());
        stop->trigger();
        QVERIFY(!controller->running());
        icon->activated(QSystemTrayIcon::Trigger);
        QTRY_VERIFY(window->isExposed());
        menu.at(1)->trigger();
        QTRY_VERIFY(mini() && mini()->isExposed());
        mini()->close();
        QVERIFY(!mini()->isVisible());
        controller->trayUnavailable();
        QTRY_VERIFY(window->isExposed());
        QVERIFY(!controller->closeToTray());
        controller->selectPreset(0);
        defaults();
    }

    auto lastPreset() -> void
    {
        controller->selectPreset(1);
        controller->deletePreset();
        controller->deletePreset();
        QCOMPARE(controller->presetNames().size(), 1);
        controller->deletePreset();
        QCOMPARE(controller->presetIndex(), 0);
        QCOMPARE(controller->presetNames(), QStringList{"默认预设"});
        choose("presetPicker");
        QVERIFY(!item("deletePreset")->isEnabled());
        choose("closePresets");
        QSettings().sync();
        Controller restored;
        QCOMPARE(restored.presetNames(), controller->presetNames());
        QCOMPARE(restored.presetIndex(), 0);
    }

    auto trayCountdownInsideWindow() -> void
    {
        const auto before = presses.load();
        controller->startFromTray(false);
        QEnterEvent enter(QPointF(2, 2), QPointF(2, 2), QPointF(2, 2));
        QCoreApplication::sendEvent(window, &enter);
        QVERIFY(controller->current()->trayCountdown());
        QTRY_VERIFY_WITH_TIMEOUT(controller->current()->waitingForExit(), 3100);
        QCOMPARE(presses.load(), before);
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        QTRY_VERIFY_WITH_TIMEOUT(presses.load() > before, 450);
        controller->stop();
        QTRY_VERIFY(!controller->running());
        QCOMPARE(presses.load(), releases.load());
    }

    auto pointerReturnKeepsRunning() -> void
    {
        defaults();
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window, &leave);
        const auto before = presses.load();
        controller->toggle(controller->right());
        QTRY_VERIFY(presses.load() > before);
        QEnterEvent enter(QPointF(2, 2), QPointF(2, 2), QPointF(2, 2));
        QCoreApplication::sendEvent(window, &enter);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, {6, 6});
        const auto inside = presses.load();
        QTRY_VERIFY_WITH_TIMEOUT(presses.load() >= inside + 2, 500);
        QVERIFY(controller->running());
        QVERIFY(item("hint")->property("text").toString().contains("Esc"));
        QCoreApplication::sendEvent(window, &leave);
        const auto outside = presses.load();
        QTRY_VERIFY_WITH_TIMEOUT(presses.load() >= outside + 2, 500);
        QCoreApplication::sendEvent(window, &enter);
        choose("runLeft");
        QTRY_VERIFY(!controller->running());
        choose("runLeft");
        QVERIFY(controller->current()->waitingForExit());
        choose("runLeft");
        QVERIFY(!controller->running());
        QCOMPARE(presses.load(), releases.load());
    }

    auto cleanupTestCase() -> void
    {
        engine.reset();
        controller.reset();
        for (auto &pipe : events) {
            ::close(pipe[0]);
            ::close(pipe[1]);
        }
        for (bool right : {false, true})
            QCOMPARE(sent[right].load(), released[right].load());
        QCOMPARE(warnings, 0);
    }
};

QTEST_MAIN(TestUi)
#include "test_ui.moc"
