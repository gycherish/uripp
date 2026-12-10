#include "test_support.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/path.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace {

using uripp::detail::component;
using uripp::detail::parse_offsets;

// Path transformations (design section 7)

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
    using uripp::detail::path_head;
    using uripp::detail::path_head_of;
    const auto facts = [](const path_head& head) -> std::string {
        return std::string{head.empty ? "e" : "-"} + (head.starts_with_slash ? "s" : "-") +
            (head.starts_with_double_slash ? "d" : "-") + (head.colon_in_first_segment ? "c" : "-");
    };
    EXPECT_EQ(facts(path_head_of("")), "e---");
    EXPECT_EQ(facts(path_head_of("a")), "----");
    EXPECT_EQ(facts(path_head_of("/")), "-s--");
    EXPECT_EQ(facts(path_head_of("//")), "-sd-");
    EXPECT_EQ(facts(path_head_of("/a:b")), "-s--");
    EXPECT_EQ(facts(path_head_of("a:b")), "---c");
    EXPECT_EQ(facts(path_head_of("ab:")), "---c");
    EXPECT_EQ(facts(path_head_of("a/b:c")), "----");
    EXPECT_EQ(facts(path_head_of(":")), "---c");
}

TEST(detail_path, path_head_scanner_gives_the_head_of_bytes_given_one_at_a_time) {
    using uripp::detail::path_head_of;
    using uripp::detail::path_head_scanner;
    const std::string alphabet = "/:a";
    // Every path of up to 5 bytes from the alphabet.
    std::vector<std::string> paths{""};
    for (std::size_t i = 0; i < paths.size() && paths[i].size() < 5; ++i) {
        for (const char c : alphabet) {
            paths.push_back(paths[i] + c);
        }
    }
    for (const std::string& path : paths) {
        path_head_scanner scanner;
        for (const char c : path) {
            if (scanner.done()) {
                break;
            }
            scanner.add(c);
        }
        const auto a = scanner.head();
        const auto b = path_head_of(path);
        EXPECT_TRUE(a.empty == b.empty && a.starts_with_slash == b.starts_with_slash &&
            a.starts_with_double_slash == b.starts_with_double_slash &&
            a.colon_in_first_segment == b.colon_in_first_segment)
            << path;
        // The facts by their definitions.
        const std::string_view first_segment = std::string_view{path}.substr(0, path.find('/'));
        EXPECT_EQ(b.empty, path.empty()) << path;
        EXPECT_EQ(b.starts_with_slash, path.starts_with('/')) << path;
        EXPECT_EQ(b.starts_with_double_slash, path.starts_with("//")) << path;
        EXPECT_EQ(b.colon_in_first_segment, first_segment.contains(':')) << path;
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
    constexpr std::string_view alphabet = "./a";
    std::vector<std::string> paths{""};
    for (std::size_t length = 1; length <= 9; ++length) {
        std::vector<std::string> longer;
        for (const std::string& path : paths) {
            if (path.size() + 1 == length) {
                for (const char c : alphabet) {
                    longer.push_back(path + c);
                }
            }
        }
        for (const std::string& path : longer) {
            ASSERT_EQ(uripp::detail::remove_dot_segments(path), reference_remove_dot_segments(path)) << path;
        }
        paths.insert(paths.end(), longer.begin(), longer.end());
    }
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

} // namespace
