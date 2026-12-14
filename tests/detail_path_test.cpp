#include "test_support.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/path.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace {

using uripp::detail::component;
using uripp::detail::parse_offsets;
using uripp_test::head_facts;

TEST(detail_path, legality_prefix_table) {
    using uripp::detail::legality_prefix;
    EXPECT_EQ(legality_prefix(true, true, "a"), "/");
    EXPECT_EQ(legality_prefix(false, true, "a:b"), "/");
    EXPECT_EQ(legality_prefix(true, true, ""), "");
    EXPECT_EQ(legality_prefix(true, true, "/a"), "");
    EXPECT_EQ(legality_prefix(true, true, "//a"), "");
    EXPECT_EQ(legality_prefix(true, false, "//a"), "/.");
    EXPECT_EQ(legality_prefix(false, false, "//a"), "/.");
    EXPECT_EQ(legality_prefix(false, false, "//"), "/.");
    EXPECT_EQ(legality_prefix(false, false, "a:b"), "./");
    EXPECT_EQ(legality_prefix(false, false, ":"), "./");
    EXPECT_EQ(legality_prefix(true, false, "a:b"), "");
    EXPECT_EQ(legality_prefix(false, false, "a/b:c"), "");
    EXPECT_EQ(legality_prefix(false, false, "/a:b"), "");
    EXPECT_EQ(legality_prefix(false, false, "a"), "");
    EXPECT_EQ(legality_prefix(false, false, ""), "");
}

TEST(detail_path, legality_prefix_keeps_the_boundaries_of_assembled_text) {
    using uripp::detail::legality_prefix;
    const std::vector<std::string_view> paths{
        "", "/", "a", "a:b", ":", "//x", "//", "/x", "a/b:c", "./a:b", "x//y", ".", "..", "/.//a", "a@b", "%3A:"};
    for (const bool has_scheme : {false, true}) {
        for (const bool has_authority : {false, true}) {
            for (const std::string_view path : paths) {
                const std::string_view prefix = legality_prefix(has_scheme, has_authority, path);
                std::string text;
                if (has_scheme) {
                    text += "s:";
                }
                if (has_authority) {
                    text += "//h";
                }
                const std::size_t path_begin = text.size();
                text.append(prefix).append(path).append("?q#f");
                SCOPED_TRACE(text);
                const auto table = parse_offsets(text);
                ASSERT_TRUE(table.has_value()) << ::testing::PrintToString(table);
                EXPECT_EQ(table->has(component::scheme, text.size()), has_scheme);
                EXPECT_EQ(table->has(component::authority, text.size()), has_authority);
                EXPECT_EQ(table->range(component::path, text.size()).begin, path_begin);
                EXPECT_EQ(table->slice(component::path, text), std::string{prefix} + std::string{path});
                EXPECT_EQ(table->slice(component::query, text), "q");
                EXPECT_EQ(table->slice(component::fragment, text), "f");
            }
        }
    }
}

TEST(detail_path, path_head_of_finds_the_four_facts) {
    using uripp::detail::path_head_of;
    EXPECT_EQ(head_facts(path_head_of("")), "e---");
    EXPECT_EQ(head_facts(path_head_of("a")), "----");
    EXPECT_EQ(head_facts(path_head_of("/")), "-s--");
    EXPECT_EQ(head_facts(path_head_of("//")), "-sd-");
    EXPECT_EQ(head_facts(path_head_of("/a:b")), "-s--");
    EXPECT_EQ(head_facts(path_head_of("a:b")), "---c");
    EXPECT_EQ(head_facts(path_head_of("ab:")), "---c");
    EXPECT_EQ(head_facts(path_head_of("a/b:c")), "----");
    EXPECT_EQ(head_facts(path_head_of(":")), "---c");
}

TEST(detail_path, path_head_scanner_gives_the_head_of_bytes_given_one_at_a_time) {
    using uripp::detail::path_head_of;
    using uripp::detail::path_head_scanner;
    for (const std::string& path : uripp_test::all_texts("/:a", 5)) {
        path_head_scanner by_byte;
        for (const char c : path) {
            if (by_byte.done()) {
                break;
            }
            by_byte.add(c);
        }
        path_head_scanner by_text;
        by_text.add(path);
        const auto head = path_head_of(path);
        EXPECT_EQ(head_facts(by_byte.head()), head_facts(head)) << path;
        EXPECT_EQ(head_facts(by_text.head()), head_facts(head)) << path;
        const std::string_view first_segment = std::string_view{path}.substr(0, path.find('/'));
        EXPECT_EQ(head.empty, path.empty()) << path;
        EXPECT_EQ(head.starts_with_slash, path.starts_with('/')) << path;
        EXPECT_EQ(head.starts_with_double_slash, path.starts_with("//")) << path;
        EXPECT_EQ(head.colon_in_first_segment, first_segment.contains(':')) << path;
    }
}

TEST(detail_path, merge_paths) {
    using uripp::detail::merge_paths;
    EXPECT_EQ(merge_paths(true, "", "g"), "/g");
    EXPECT_EQ(merge_paths(true, "", ""), "/");
    EXPECT_EQ(merge_paths(true, "/b/c/d;p", "g"), "/b/c/g");
    EXPECT_EQ(merge_paths(true, "/b/c/d;p", ""), "/b/c/");
    EXPECT_EQ(merge_paths(true, "/", "x"), "/x");
    EXPECT_EQ(merge_paths(false, "a", "g"), "g");
    EXPECT_EQ(merge_paths(false, "", "g"), "g");
    EXPECT_EQ(merge_paths(false, "a/b", "g"), "a/g");
    EXPECT_EQ(merge_paths(false, "/a", "../g"), "/../g");
}

TEST(detail_path, remove_dot_segments_table) {
    using uripp::detail::remove_dot_segments;
    EXPECT_EQ(remove_dot_segments("/a/b/c/./../../g"), "/a/g");
    EXPECT_EQ(remove_dot_segments("mid/content=5/../6"), "mid/6");
    for (const std::string_view empty : {"", ".", ".."}) {
        EXPECT_EQ(remove_dot_segments(empty), "") << empty;
    }
    for (const std::string_view root : {"/.", "/..", "/../.."}) {
        EXPECT_EQ(remove_dot_segments(root), "/") << root;
    }
    EXPECT_EQ(remove_dot_segments("a/.."), "/");
    EXPECT_EQ(remove_dot_segments("../a"), "a");
    EXPECT_EQ(remove_dot_segments("./a"), "a");
    EXPECT_EQ(remove_dot_segments("/a/./"), "/a/");
    EXPECT_EQ(remove_dot_segments("//a/../b"), "//b");
    EXPECT_EQ(remove_dot_segments("/a/%2E%2E/b"), "/a/%2E%2E/b");
    EXPECT_EQ(remove_dot_segments("/a/.b/..c/b."), "/a/.b/..c/b.");
}

TEST(detail_path, merge_and_remove_dot_segments_give_the_paths_of_rfc_3986_examples) {
    using uripp::detail::merge_paths;
    using uripp::detail::remove_dot_segments;
    // RFC 3986 section 5.4, base "http://a/b/c/d;p?q": the paths of references without authority.
    const auto resolved = [](std::string_view ref) -> std::string {
        if (ref.starts_with('/')) {
            return remove_dot_segments(ref);
        }
        return remove_dot_segments(merge_paths(true, "/b/c/d;p", ref));
    };
    EXPECT_EQ(resolved("g"), "/b/c/g");
    EXPECT_EQ(resolved("./g"), "/b/c/g");
    EXPECT_EQ(resolved("g/"), "/b/c/g/");
    EXPECT_EQ(resolved("/g"), "/g");
    EXPECT_EQ(resolved(";x"), "/b/c/;x");
    EXPECT_EQ(resolved("."), "/b/c/");
    EXPECT_EQ(resolved("./"), "/b/c/");
    EXPECT_EQ(resolved(".."), "/b/");
    EXPECT_EQ(resolved("../"), "/b/");
    EXPECT_EQ(resolved("../g"), "/b/g");
    EXPECT_EQ(resolved("../.."), "/");
    EXPECT_EQ(resolved("../../"), "/");
    EXPECT_EQ(resolved("../../g"), "/g");
    EXPECT_EQ(resolved("../../../g"), "/g");
    EXPECT_EQ(resolved("../../../../g"), "/g");
    EXPECT_EQ(resolved("/./g"), "/g");
    EXPECT_EQ(resolved("/../g"), "/g");
    EXPECT_EQ(resolved("g."), "/b/c/g.");
    EXPECT_EQ(resolved(".g"), "/b/c/.g");
    EXPECT_EQ(resolved("g.."), "/b/c/g..");
    EXPECT_EQ(resolved("..g"), "/b/c/..g");
    EXPECT_EQ(resolved("./../g"), "/b/g");
    EXPECT_EQ(resolved("./g/."), "/b/c/g/");
    EXPECT_EQ(resolved("g/./h"), "/b/c/g/h");
    EXPECT_EQ(resolved("g/../h"), "/b/c/h");
    EXPECT_EQ(resolved("g;x=1/./y"), "/b/c/g;x=1/y");
    EXPECT_EQ(resolved("g;x=1/../y"), "/b/c/y");
}

/// RFC 3986 section 5.2.4 as written: an input buffer that shrinks from the front.
auto reference_remove_dot_segments(std::string_view path) -> std::string {
    std::string in{path};
    std::string out;
    const auto remove_last_segment = [&out]() -> void {
        const std::size_t slash = out.rfind('/');
        out.erase(slash == std::string::npos ? 0 : slash);
    };
    while (!in.empty()) {
        if (in.starts_with("../")) {
            in.erase(0, 3);
        } else if (in.starts_with("./")) {
            in.erase(0, 2);
        } else if (in.starts_with("/./")) {
            in.replace(0, 3, "/");
        } else if (in == "/.") {
            in = "/";
        } else if (in.starts_with("/../")) {
            in.replace(0, 4, "/");
            remove_last_segment();
        } else if (in == "/..") {
            in = "/";
            remove_last_segment();
        } else if (in == "." || in == "..") {
            in.clear();
        } else {
            const std::size_t slash = in.find('/', in[0] == '/' ? 1 : 0);
            const std::size_t length = slash == std::string::npos ? in.size() : slash;
            out.append(in, 0, length);
            in.erase(0, length);
        }
    }
    return out;
}

TEST(detail_path, remove_dot_segments_matches_rfc_3986_on_every_short_path) {
    for (const std::string& path : uripp_test::all_texts("./a", 9)) {
        ASSERT_EQ(uripp::detail::remove_dot_segments(path), reference_remove_dot_segments(path)) << path;
    }
}

TEST(detail_path, remove_dot_segments_to_writes_over_the_path_it_reads) {
    for (const std::string& path : uripp_test::all_texts("./a", 9)) {
        std::string buffer = path;
        buffer.resize(uripp::detail::remove_dot_segments_to(buffer, buffer.data()));
        ASSERT_EQ(buffer, reference_remove_dot_segments(path)) << path;
    }
    constexpr auto removes_to = [](std::string_view path, std::string_view expected) -> bool {
        std::array<char, 16> buffer{};
        const std::size_t length = uripp::detail::remove_dot_segments_to(path, buffer.data());
        return std::string_view{buffer.data(), length} == expected;
    };
    static_assert(removes_to("/a/./b/../c", "/a/c"));
    static_assert(removes_to("../a/..", "/"));
}

TEST(detail_path, remove_dot_segments_takes_linear_time_on_many_dot_segments) {
    std::string path;
    for (int i = 0; i < 200'000; ++i) {
        path += "/a/..";
    }
    EXPECT_EQ(uripp::detail::remove_dot_segments(path), "/");
    std::string deep;
    for (int i = 0; i < 200'000; ++i) {
        deep += "/a";
    }
    for (int i = 0; i < 200'000; ++i) {
        deep += "/..";
    }
    EXPECT_EQ(uripp::detail::remove_dot_segments(deep), "/");
}

TEST(detail_path, has_dot_segments_finds_segments_that_are_dots) {
    using uripp::detail::has_dot_segments;
    for (const std::string_view path :
        {".", "..", "/.", "/..", "./a", "../a", "a/.", "a/..", "/a/./b", "//../b", "a/./"}) {
        EXPECT_TRUE(has_dot_segments(path)) << path;
    }
    for (const std::string_view path : {"", "/", "//", "a", "/a", ".a", "a.", "...", "/.../b", "/%2E/b", "/a./.b"}) {
        EXPECT_FALSE(has_dot_segments(path)) << path;
    }
    static_assert(has_dot_segments("/a/../b"));
    static_assert(!has_dot_segments("/a/b"));
}

TEST(detail_path, without_dot_segments_remove_dot_segments_changes_nothing) {
    for (const std::string& path : uripp_test::all_texts("./a", 9)) {
        if (!uripp::detail::has_dot_segments(path)) {
            ASSERT_EQ(uripp::detail::remove_dot_segments(path), path) << path;
        } else if (path.starts_with('/')) {
            ASSERT_NE(uripp::detail::remove_dot_segments(path), path) << path;
        }
    }
}

} // namespace
