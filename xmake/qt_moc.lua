-- The C++ dependency scanner preprocesses sources, including their .moc files.
-- Generate them in the prepare phase and keep their definitions in the owning module.
rule("pulse.moc")
    add_deps("qt.moc")
    add_orders("pulse.moc", "c++.build.modules.scanner")
    on_config(function (target)
        target:add("includedirs", path.join(target:autogendir(), "moc"))
        -- clang-scan-deps cannot infer the builtin include path through ccache.
        if target:has_tool("cxx", "clang", "clangxx") then
            local resource = os.iorunv(target:tool("cxx"), {"-print-resource-dir"}):trim()
            target:add("cxxflags", "-resource-dir=" .. resource, {force = true})
        end
    end)
    before_preparecmd_file(function (target, batchcmds, sourcefile, opt)
        local outdir = path.join(target:autogendir(), "moc")
        local output = path.join(outdir, path.basename(sourcefile) .. ".moc")
        local args = {"-i", sourcefile, "-o", output}
        local mtime = os.mtime(output)
        if path.extension(sourcefile) == ".cppm" then
            table.insert(args, "--output-json")
            mtime = math.min(mtime, os.mtime(output .. ".json"))
        end
        for _, dir in ipairs(table.join(target:get("includedirs"), target:get("sysincludedirs"))) do
            table.insert(args, "-I" .. dir)
        end
        for _, define in ipairs(target:get("defines")) do
            table.insert(args, "-D" .. define)
        end
        batchcmds:show_progress(opt.progress, "moc %s", sourcefile)
        batchcmds:mkdir(outdir)
        batchcmds:vrunv(target:data("qt.moc"), args)
        batchcmds:add_depfiles(sourcefile, target:data("qt.moc"))
        batchcmds:add_depvalues(args)
        batchcmds:set_depmtime(mtime)
        batchcmds:set_depcache(target:dependfile(output))
    end)
rule_end()
