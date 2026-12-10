for _, file in ipairs(os.files(path.join(os.scriptdir(), "*.cpp"))) do
    target(path.basename(file))
        set_kind("binary")
        add_deps("uripp")
        add_files(file)
        add_tests("default")
    target_end()
end
