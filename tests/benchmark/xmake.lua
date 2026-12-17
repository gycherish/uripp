option("benchmarks")
    set_default(false)
    set_showmenu(true)
    set_description("Build the benchmark of tests/benchmark, which downloads its data set when run")
option_end()

-- The top100 data set of ada-url/url-dataset: URLs collected from third-party sites, whose copyright is unclear, so it
-- is downloaded at a fixed commit and checked instead of committed.
if has_config("benchmarks") then
    add_requires("benchmark 1.9.5")

    target("benchmark")
        set_kind("binary")
        set_default(false)
        add_deps("uripp")
        add_packages("benchmark")
        add_files("benchmark.cpp")
        if is_plat("windows") then
            add_ldflags("/subsystem:console", {force = true})
        end
        on_load(function (target)
            local file = path.absolute(path.join(target:targetdir(), "top100.txt"))
            target:add("defines", format('URIPP_TOP100="%s"', (file:gsub("\\", "/"))))
        end)
        before_run(function (target)
            import("net.http")
            local url = "https://raw.githubusercontent.com/ada-url/url-dataset/ef7065196980ab7956bacc60b4bda663939f659c/out.txt"
            local sha256 = "b11a9be08fc3065413e60b1bcddcb2b50ee0eb4923158d1a1a9e251cf89970d3"
            local file = path.join(target:targetdir(), "top100.txt")
            if os.isfile(file) and hash.sha256(file) == sha256 then
                return
            end
            http.download(url, file)
            if hash.sha256(file) ~= sha256 then
                os.rm(file)
                raise("the downloaded top100 data set does not match its SHA-256: " .. url)
            end
        end)
    target_end()
end
