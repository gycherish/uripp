set_project("uripp")
set_version("0.1.0")
set_languages("c++26")
set_warnings("allextra", "pedantic", "error")
set_policy("build.warning", true)
add_rules("mode.debug", "mode.release")

add_repositories("gycherish-xrepo https://gitee.com/gycherish/xrepo.git")
add_includedirs("include")

includes("src")
includes("examples")
includes("tests")
