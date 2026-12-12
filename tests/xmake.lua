add_requires("gtest 1.18.0", {configs = {main = true, gmock = false}})

local unit_test_files = {"*_test.cpp|constexpr_test.cpp|conformance_test.cpp"}

local function gtest_target()
    set_kind("binary")
    set_default(false)
    add_deps("uripp")
    add_packages("gtest")
    if is_plat("windows") then
        -- gtest_main supplies main() from a library, so the linker cannot infer the subsystem.
        add_ldflags("/subsystem:console", {force = true})
    end
    add_tests("default")
end

target("unit_test")
    gtest_target()
    add_files(unit_test_files)
target_end()

target("unit_test_no_exceptions")
    gtest_target()
    add_files(unit_test_files)
    set_exceptions("no-cxx")
    if is_plat("windows") then
        add_defines("_HAS_EXCEPTIONS=0")
    end
target_end()

target("constexpr_test")
    gtest_target()
    add_files("constexpr_test.cpp")
target_end()

target("conformance_test")
    gtest_target()
    add_files("conformance_test.cpp")
target_end()

-- Each compile_pass_*.cpp differs from its compile_fail_*.cpp twin only in the code that must not compile, so that
-- the failure has no other cause.
target("compile_test")
    set_kind("object")
    set_default(false)
    add_deps("uripp")
    for _, file in ipairs(os.files(path.join(os.scriptdir(), "compile_fail_*.cpp"))) do
        add_tests(path.basename(file), {files = file, build_should_fail = true})
    end
    for _, file in ipairs(os.files(path.join(os.scriptdir(), "compile_pass_*.cpp"))) do
        add_tests(path.basename(file), {files = file, build_should_pass = true})
    end
target_end()
