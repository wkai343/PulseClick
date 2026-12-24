set_xmakever("3.1.3")
set_project("PulseClick")
local version = "1.4.0"
set_version(version)
set_license("MIT")
set_allowedplats("linux")
set_languages("c++23")

-- GCC 16 rejects Qt's translation-unit-local helpers in module interfaces.
set_config("toolchain", "clang", {readonly = false})
set_policy("build.c++.modules", true)
set_policy("build.c++.modules.std", false)
set_defaultmode("release")
add_rules("mode.debug", "mode.release")

-- Prefer qmake6 even when the unversioned qmake belongs to Qt 5.
set_config("qt_sdkver", "6", {readonly = false})

includes("xmake/qt_moc.lua")
add_rules("pulse.moc")

includes("src/core")
includes("src/shortcuts")
includes("qml")

target("pulseclick")
    add_rules("qt.quickapp")
    add_deps("pulseui")
    add_files("src/main.cpp", {rules = "pulse.moc"})
    -- The UI tests link a simulated implementation of pulse.devices instead.
    add_files("src/core/devices.cpp")
    add_defines('PULSE_VERSION="' .. version .. '"')

    local appid = "io.github.pulseclick.PulseClick"
    add_installfiles("LICENSE", {prefixdir = "share/licenses/pulseclick"})
    add_installfiles("packaging/" .. appid .. ".desktop", {prefixdir = "share/applications"})
    add_installfiles("qml/icons/brand.svg", {
        prefixdir = "share/icons/hicolor/scalable/apps", filename = appid .. ".svg"
    })
target_end()

includes("tests")
