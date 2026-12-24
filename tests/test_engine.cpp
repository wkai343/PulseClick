#include <QTest>
#include <cstdint>

import pulse.engine;

using namespace pulse;

class TestEngine final : public QObject {
    Q_OBJECT
    static auto click(Engine &engine, Time at) -> void
    {
        QCOMPARE(engine.physical(true, at - 10'000), Edge::None);
        QCOMPARE(engine.physical(false, at), Edge::None);
    }

    static auto expectPulses(Engine &engine, int count) -> void
    {
        for (int i = 0; i < count; ++i) {
            QVERIFY(engine.deadline() != never);
            QCOMPARE(engine.tick(engine.deadline()), Edge::Press);
            QCOMPARE(engine.tick(engine.deadline()), Edge::Release);
        }
    }

private slots:
    auto clampValues() -> void
    {
        Options o{.cps = -2, .jitter = 130, .threshold = 0, .factor = 23, .limit = 900};
        o.normalize();
        QCOMPARE(o.cps, 1);
        QCOMPARE(o.jitter, 50);
        QCOMPARE(o.threshold, 1);
        QCOMPARE(o.factor, 5);
        QCOMPARE(o.limit, 100);
        o.limit = 0;
        o.normalize();
        QCOMPARE(o.limit, 1);
    }

    auto fixedCadence() -> void
    {
        Engine engine({.cps = 20}, 50);
        QCOMPARE(engine.tick(49), Edge::None);
        for (int i = 0; i < 20; ++i) {
            QCOMPARE(engine.deadline(), 50 + i * 50'000);
            expectPulses(engine, 1);
        }
        QCOMPARE(engine.stats(second).generated, 20);
        QCOMPARE(engine.stats(second).physical, 0);
        QCOMPARE(engine.stats(second + 50).generated, 19);
        QCOMPARE(engine.deadline(), second + 50);
    }

    auto jitterBounds() -> void
    {
        Engine engine({.cps = 10, .jitter = 25}, 0, 876);
        bool shorter = false, longer = false;
        for (int n = 0; n < 500; ++n) {
            const Time before = engine.deadline();
            expectPulses(engine, 1);
            const Time interval = engine.deadline() - before;
            QVERIFY(interval >= 75'000 && interval <= 125'000);
            shorter |= interval < 100'000;
            longer |= interval > 100'000;
        }
        QVERIFY(shorter && longer);
    }

    auto exactlyAtThreshold() -> void
    {
        for (int factor = 2; factor <= 5; ++factor) {
            Engine engine({.multiply = true, .threshold = 3, .factor = factor}, 0);
            click(engine, 50'000);
            click(engine, 200'000);
            QCOMPARE(engine.deadline(), never);
            QCOMPARE(engine.tick(300'000), Edge::None);
            click(engine, 400'000);
            expectPulses(engine, factor - 1);
            QCOMPARE(engine.deadline(), never);
            click(engine, 600'000);
            expectPulses(engine, factor - 1);
            QCOMPARE(engine.stats(700'000).total, std::uint64_t(2 * (factor - 1)));
            QCOMPARE(engine.stats(700'000).physical, 4);
            QCOMPARE(engine.stats(1'200'000).physical, 2);
            QCOMPARE(engine.tick(1'300'000), Edge::None);
            click(engine, 2'000'000);
            QCOMPARE(engine.deadline(), never);
        }
    }

    auto thresholdExpiresBeforeSupplement() -> void
    {
        Engine engine({.multiply = true, .threshold = 2}, 0);
        click(engine, 10'000);
        click(engine, 1'005'000);
        QVERIFY(engine.deadline() != never);
        QCOMPARE(engine.tick(engine.deadline()), Edge::None);
        QCOMPARE(engine.stats(1'070'000).physical, 1);
        QCOMPARE(engine.deadline(), never);
    }

    auto holdingAndOverlap() -> void
    {
        Engine engine({.multiply = true, .threshold = 1, .factor = 5}, 0);
        QCOMPARE(engine.physical(false, 1), Edge::None);
        QCOMPARE(engine.physical(true, 2), Edge::None);
        QCOMPARE(engine.physical(true, 3), Edge::None);
        QCOMPARE(engine.tick(second), Edge::None);
        QCOMPARE(engine.stats(second).physical, 0);
        engine.physical(false, second);
        QCOMPARE(engine.deadline(), never);
        QCOMPARE(engine.stats(second).physical, 0);
        click(engine, second + 20'000);
        const auto first = engine.deadline();
        QCOMPARE(engine.tick(first), Edge::Press);
        QCOMPARE(engine.physical(true, first + 500), Edge::Release);
        QCOMPARE(engine.deadline(), never);
        QCOMPARE(engine.tick(first + second), Edge::None);
        QCOMPARE(engine.stats(first + second).total, std::uint64_t(1));
    }

    auto longPressGuard() -> void
    {
        for (Time duration : {249'999, 250'000, 250'001, 420'000}) {
            Engine engine({.multiply = true}, 0);
            for (Time time : {20'000, 120'000, 220'000, 320'000})
                click(engine, time);
            engine.physical(true, 400'000);
            const auto release = 400'000 + duration;
            engine.physical(false, release);
            const bool tap = duration <= 250'000;
            QCOMPARE(engine.stats(release).physical, tap ? 5 : 4);
            QCOMPARE(engine.deadline() != never, tap);
            if (tap)
                expectPulses(engine, 1);
            else {
                QCOMPARE(engine.tick(release + 40'000), Edge::None);
                click(engine, release + 80'000);
                expectPulses(engine, 1);
            }
        }
    }

    auto rollingLimit() -> void
    {
        Engine engine({.multiply = true, .threshold = 1, .factor = 5,
                       .limitEnabled = true, .limit = 3}, 0);
        click(engine, 10'000);
        expectPulses(engine, 2);
        QCOMPARE(engine.tick(55'000), Edge::None);
        QCOMPARE(engine.deadline(), never);
        QCOMPARE(engine.stats(100'000).generated, 2);
        click(engine, 200'000); // Physical clicks are never suppressed.
        QCOMPARE(engine.stats(200'000).physical, 2);
        QCOMPARE(engine.tick(220'000), Edge::None);
        QCOMPARE(engine.deadline(), never);
        QCOMPARE(engine.tick(1'100'000), Edge::None); // No catch-up.
        click(engine, 1'150'000);
        expectPulses(engine, 1);
        QCOMPARE(engine.tick(1'180'000), Edge::None);
        QCOMPARE(engine.deadline(), never);
        QCOMPARE(engine.stats(1'180'000).total, std::uint64_t(3));
    }

    auto pulseExpiresAtDeadline() -> void
    {
        Engine engine({.multiply = true, .threshold = 1, .factor = 2,
                       .limitEnabled = true, .limit = 2}, 0);
        click(engine, 10'000);
        expectPulses(engine, 1);
        click(engine, 1'010'000);
        QCOMPARE(engine.stats(1'020'000).generated, 1);
        expectPulses(engine, 1); // Old pulse expired before the new one was due.
        QCOMPARE(engine.stats(1'060'000).total, std::uint64_t(2));

        // An older manual click can also expire before the scheduled press.
        Engine manual({.multiply = true, .threshold = 1, .factor = 2,
                       .limitEnabled = true, .limit = 2}, 0);
        click(manual, 10'000);
        expectPulses(manual, 1);
        click(manual, 1'005'000);
        QCOMPARE(manual.stats(1'005'000).physical, 2);
        expectPulses(manual, 1);
        QCOMPARE(manual.stats(1'070'000).total, std::uint64_t(2));
    }

    auto limitDoesNotBecomeATarget() -> void
    {
        Engine below({.multiply = true, .threshold = 2, .factor = 2, .limitEnabled = true, .limit = 50}, 0);
        click(below, 50'000);
        QCOMPARE(below.deadline(), never);
        click(below, 200'000);
        expectPulses(below, 1);
        QCOMPARE(below.deadline(), never);

        Engine capped({.multiply = true, .threshold = 2, .limitEnabled = true, .limit = 2}, 0);
        click(capped, 50'000);
        click(capped, 200'000);
        QCOMPARE(capped.deadline(), never);
        QCOMPARE(capped.stats(200'000).physical, 2);
        Engine unlimited({.multiply = true, .threshold = 1, .factor = 5, .limit = 1}, 0);
        click(unlimited, 50'000);
        expectPulses(unlimited, 4);
        Engine fixed({.cps = 50, .limitEnabled = true, .limit = 1}, 0);
        expectPulses(fixed, 50);
    }

    auto jitteredLimitAndReleases() -> void
    {
        Engine engine({.multiply = true, .jitter = 50, .threshold = 3, .factor = 5,
                       .limitEnabled = true, .limit = 13}, 0, 19);
        bool down = false;
        int count = 0;
        for (Time t = 0; t < 10 * second; t += 500) {
            if (t % 110'000 == 0 && engine.physical(true, t) == Edge::Release) {
                QVERIFY(down);
                down = false;
            }
            if (t % 110'000 == 20'000)
                engine.physical(false, t);
            const auto edge = engine.tick(t);
            if (edge == Edge::Press) {
                QVERIFY(!down);
                down = true;
                ++count;
                const auto stats = engine.stats(t);
                QVERIFY(stats.physical + stats.generated <= 13);
            } else if (edge == Edge::Release) {
                QVERIFY(down);
                down = false;
            }
        }
        QVERIFY(count > 10);
        QVERIFY(!down);
    }

    auto manualPriority() -> void
    {
        Engine engine({.cps = 50}, 0);
        QCOMPARE(engine.tick(0), Edge::Press);
        QCOMPARE(engine.physical(true, 200), Edge::Release);
        QCOMPARE(engine.deadline(), never);
        engine.physical(false, 800'000);
        QCOMPARE(engine.deadline(), 820'000);
        QCOMPARE(engine.tick(2 * second), Edge::Press);
        QCOMPARE(engine.tick(2 * second + 20'000), Edge::Release);
        QVERIFY(engine.deadline() >= 2 * second + 21'000);
    }

    auto pauseFixed() -> void
    {
        Engine engine({.cps = 20}, 0);
        QCOMPARE(engine.tick(0), Edge::Press);
        QCOMPARE(engine.setPaused(true, 500), Edge::Release);
        QCOMPARE(engine.deadline(), never);
        click(engine, 30'000);
        QCOMPARE(engine.tick(second), Edge::None);
        QCOMPARE(engine.stats(second).physical, 0);
        QCOMPARE(engine.stats(second).total, std::uint64_t(1));
        QCOMPARE(engine.setPaused(false, second), Edge::None);
        QCOMPARE(engine.deadline(), second + 50'000);
        expectPulses(engine, 1);

        // A drag that leaves the window still holds the physical button.
        engine.setPaused(true, second + 70'000);
        engine.physical(true, second + 90'000);
        engine.setPaused(false, second + 110'000);
        QCOMPARE(engine.deadline(), never);
        QCOMPARE(engine.tick(2 * second), Edge::None);
        engine.physical(false, 2 * second);
        QCOMPARE(engine.deadline(), 2 * second + 50'000);
        expectPulses(engine, 1);
        QCOMPARE(engine.stats(3 * second).total, std::uint64_t(3));
    }

    auto pauseBoost() -> void
    {
        Engine engine({.multiply = true, .threshold = 1, .factor = 4,
                       .limitEnabled = true, .limit = 4}, 0);
        click(engine, 20'000);
        expectPulses(engine, 1);
        QCOMPARE(engine.setPaused(true, 45'000), Edge::None);
        QCOMPARE(engine.deadline(), never);
        click(engine, 70'000);
        QCOMPARE(engine.tick(100'000), Edge::None);
        engine.setPaused(false, 150'000);
        // Input queued while paused, including a press that spans resume.
        click(engine, 120'000);
        click(engine, 155'000);
        QCOMPARE(engine.deadline(), never);
        QCOMPARE(engine.stats(180'000).physical, 1);
        QCOMPARE(engine.stats(180'000).total, std::uint64_t(1));
        click(engine, 200'000);
        expectPulses(engine, 1);
        // Pre-pause clicks still count towards the rolling limit.
        QCOMPARE(engine.tick(engine.deadline()), Edge::None);
        QCOMPARE(engine.deadline(), never);
        QCOMPARE(engine.stats(300'000).total, std::uint64_t(2));
    }
};

QTEST_APPLESS_MAIN(TestEngine)
#include "test_engine.moc"
