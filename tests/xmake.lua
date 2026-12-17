add_requires("gtest 1.18.0", {configs = {main = true, gmock = false}})

local unit_test_files = "unit/*_test.cpp"

local function gtest_target()
    set_kind("binary")
    set_default(false)
    add_deps("uripp")
    add_packages("gtest")
    add_includedirs(os.scriptdir())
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

add_requires("nlohmann_json 3.12.0")

target("whatwg_difference_test")
    gtest_target()
    add_files("whatwg_difference_test.cpp")
    add_packages("nlohmann_json")
    add_defines(format('URIPP_URLTESTDATA="%s"', path.join(os.scriptdir(), "urltestdata.json"):gsub("\\", "/")))
target_end()

target("linear_time_test")
    gtest_target()
    add_files("linear_time_test.cpp")
target_end()

-- Each compile_pass_*.cpp differs from its compile_fail_*.cpp twin only in the code that must not compile, so that
-- the failure has no other cause.
target("compile_test")
    set_kind("object")
    set_default(false)
    add_deps("uripp")
    for _, file in ipairs(os.files(path.join(os.scriptdir(), "compile", "compile_fail_*.cpp"))) do
        add_tests(path.basename(file), {files = file, build_should_fail = true})
    end
    for _, file in ipairs(os.files(path.join(os.scriptdir(), "compile", "compile_pass_*.cpp"))) do
        add_tests(path.basename(file), {files = file, build_should_pass = true})
    end
target_end()

option("fuzz")
    set_default(false)
    set_showmenu(true)
    set_description("Build the libFuzzer targets of tests/fuzz/fuzz_*.cpp")
option_end()

-- xmake has no policy for libFuzzer, so the flags are given here, for the two compilers that have it. MSVC has only
-- AddressSanitizer, and a failed check of its standard library ends in __fastfail, which libFuzzer cannot catch, unless
-- it is made to end in abort(); Clang adds UndefinedBehaviorSanitizer. Every finding aborts, so that libFuzzer keeps
-- the input. Build in debug mode, so that assert checks the assembly of components.
if has_config("fuzz") then
    for _, file in ipairs(os.files(path.join(os.scriptdir(), "fuzz", "fuzz_*.cpp"))) do
        target(path.basename(file))
            set_kind("binary")
            set_default(false)
            add_deps("uripp")
            add_files(file)
            add_includedirs(os.scriptdir())
            add_cxflags("/fsanitize=address", "/fsanitize=fuzzer", "/D_MSVC_STL_USE_ABORT_AS_DOOM_FUNCTION",
                {force = true, tools = "cl"})
            add_ldflags("/INCREMENTAL:NO", {force = true, tools = "link"})
            add_cxflags("-fsanitize=fuzzer,address,undefined", "-fno-sanitize-recover=undefined",
                {force = true, tools = "clang"})
            add_ldflags("-fsanitize=fuzzer,address,undefined", {force = true, tools = "clang"})
        target_end()
    end
end

includes("benchmark")
