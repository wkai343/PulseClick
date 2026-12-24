option("test_bus")
    set_description("Use dbus-run-session for isolated portal and UI tests")
    on_check(function (option)
        import("lib.detect.find_tool")
        option:enable(find_tool("dbus-run-session") ~= nil)
    end)
option_end()

local function run_on_private_bus(target, opt)
    local envs = table.join({PULSE_PRIVATE_BUS = "1", QT_FORCE_STDERR_LOGGING = "1"}, opt.runenvs)
    local config = path.join(target:scriptdir(), "support/session.conf")
    return os.execv("dbus-run-session", {"--config-file=" .. config, "--", target:targetfile()},
                    {envs = envs, try = true}) == 0
end

target("test_engine")
    set_default(false)
    add_rules("qt.console")
    add_deps("pulsecore")
    add_frameworks("QtTest")
    add_files("test_engine.cpp", {rules = "pulse.moc"})
    add_tests("default")
target_end()

target("test_ui")
    set_default(false)
    add_rules("qt.quickapp")
    add_deps("pulseui")
    add_frameworks("QtTest", "QtQuickTest", "QtNetwork")
    add_files("support/simulation.cppm", "support/fakedevices.cpp", "support/fakeportal.cppm")
    add_files("test_ui.cpp", {rules = "pulse.moc"})
    add_tests("default", {runenvs = {
        QT_QPA_PLATFORM = "offscreen", QT_QUICK_BACKEND = "software", QT_SCALE_FACTOR = "1"
    }})
    if has_config("test_bus") then
        on_test(run_on_private_bus)
    end
target_end()

if has_config("test_bus") then
    target("test_portal")
        set_default(false)
        add_rules("qt.console")
        add_deps("pulseshortcuts")
        add_frameworks("QtTest")
        add_files("support/fakeportal.cppm")
        add_files("test_portal.cpp", {rules = "pulse.moc"})
        add_tests("default")
        on_test(run_on_private_bus)
    target_end()
end
