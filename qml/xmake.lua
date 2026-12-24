target("pulseui")
    set_default(false)
    add_rules("qt.static", "qt.qml", "qt.qml.resource")
    add_deps("pulsecore", "pulseshortcuts")
    add_frameworks("QtGui", "QtQml", "QtQuick", "QtQuickControls2", "QtWidgets", "QtDBus", {public = true})
    add_frameworks("QtConcurrent", "QtNetwork")
    add_files("../src/ui/controller.cppm", {public = true, rules = "pulse.moc"})
    add_files("../src/desktop/*.cppm", {public = true})
    add_files("../src/ui/*.cpp", "../src/desktop/*.cpp", "../packaging/install.qrc")

    -- Keep the resource and type registration initializers in both executables.
    add_linkgroups("pulseui", {whole = true, interface = true})
    add_values("qt.qml.uri", "PulseClick")
    add_files("*.qml|LayerMini.qml|LayerPanel.qml", "components/*.qml", "dialogs/*.qml", "icons/*.svg")
    -- LayerShellQt is optional and only imported on compatible desktops.
    add_files("qmldir", "LayerMini.qml", "LayerPanel.qml", {rules = {"qt.qml.resource", override = true}})

    on_config(function (target)
        import("lib.detect.find_package")
        local wayland = find_package("pkgconfig::wayland-client", {verbose = true})
        if wayland then
            target:add("defines", "PULSE_WAYLAND_CLIENT=1")
            target:add("sysincludedirs", wayland.includedirs)
            target:add("linkdirs", wayland.linkdirs, {interface = true})
            target:add("syslinks", wayland.links, {interface = true})
        end
    end)

    -- qmltyperegistrar emits #include directives for .cppm inputs. Generate only
    -- the editor metadata here and register the imported types in src/ui/qmltypes.cpp.
    after_build(function (target)
        import("core.project.depend")
        local qt = target:data("qt")
        local tool = path.join(qt.libexecdir_host or qt.libexecdir, "qmltyperegistrar")
        local types = path.join(target:targetdir(), "PulseClick", "plugin.qmltypes")
        local inputs = {
            path.join(target:autogendir(), "moc/controller.moc.json"),
            path.join(target:dep("pulseshortcuts"):autogendir(), "moc/hotkeys.moc.json")
        }
        depend.on_changed(function ()
            os.mkdir(path.directory(types))
            os.vrunv(tool, table.join({"--generate-qmltypes=" .. types, "--import-name=PulseClick",
                                      "--major-version=1", "--minor-version=0", "-o", os.nuldev()}, inputs))
        end, {files = table.join(inputs, tool), dependfile = target:dependfile(types), lastmtime = os.mtime(types)})
    end)
target_end()
