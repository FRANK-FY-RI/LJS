#include <gtest/gtest.h>
#include <pwd.h>
#include <unistd.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../../include/judge.hpp"

namespace fs = std::filesystem;

namespace {

bool is_within(const fs::path& child, const fs::path& parent) {
    std::error_code ec;
    fs::path rel = fs::relative(child, parent, ec);
    return !ec && !rel.empty() && *rel.begin() != "..";
}

}  // namespace

// --- hash() ---

TEST(JudgeHashTest, DeterministicAndFormat) {
    EXPECT_EQ(hash(""), "00");

    const std::string code = "int main() { return 0; }\n";
    const std::string h = hash(code);
    ASSERT_FALSE(h.empty());
    EXPECT_EQ(h, hash(code));
    EXPECT_TRUE(std::all_of(h.begin(), h.end(), [](unsigned char c) {
        return std::isdigit(c);
    }));
}

TEST(JudgeHashTest, DistinctOnEdits) {
    const std::string h1 = hash("int main() { return 0; }");
    const std::string h2 = hash("int main() { return 1; }");
    const std::string h3 = hash("int main() { return 0; }\n");

    EXPECT_NE(h1, h2);
    EXPECT_NE(h1, h3);
    EXPECT_NE(h2, h3);
}

// --- validate_request() ---

TEST(JudgeValidateRequestTest, AcceptsValidRequests) {
    EXPECT_EQ(validate_request({"run", "1", "1", "sol.cpp"}), std::nullopt);
    EXPECT_EQ(validate_request({"submit", "Lab2A", "Prob3", "sub/sol.cpp"}), std::nullopt);
}

TEST(JudgeValidateRequestTest, RejectsMalformedRequests) {
    const std::vector<std::vector<std::string>> invalid_cases = {
        {},
        {"run", "1", "1"},
        {"run", "1", "1", "sol.cpp", "extra"},
        {"custom_run", "1", "1", "sol.cpp"},
        {"RUN", "1", "1", "sol.cpp"},
        {"", "1", "1", "sol.cpp"},
        {"run", "", "1", "sol.cpp"},
        {"run", "1", "", "sol.cpp"},
        {"run", "../1", "1", "sol.cpp"},
        {"run", "1", "../2", "sol.cpp"},
        {"submit", "1/../../etc", "1", "sol.cpp"},
        {"submit", "1", "1_2", "sol.cpp"},
        {"submit", "1-2", "1", "sol.cpp"},
        {"submit", "1 2", "1", "sol.cpp"},
        {"run", "1", "1", ""},
    };

    for (size_t i = 0; i < invalid_cases.size(); ++i) {
        SCOPED_TRACE("invalid_cases index " + std::to_string(i));
        EXPECT_TRUE(validate_request(invalid_cases[i]).has_value());
    }
}

// --- resolve_source() ---

class ResolveSourceTest : public ::testing::Test {
protected:
    fs::path home_dir;
    fs::path test_dir;
    fs::path outside_dir;
    fs::path outside_file;
    ClientContext client{};

    void SetUp() override {
        const uid_t uid = getuid();
        const struct passwd* pw = getpwuid(uid);
        if (!pw || !pw->pw_dir) {
            GTEST_SKIP() << "Current UID has no passwd entry";
        }

        std::error_code ec;
        home_dir = fs::weakly_canonical(pw->pw_dir, ec);
        if (ec || home_dir.empty() || home_dir == home_dir.root_path()) {
            GTEST_SKIP() << "Unusable home directory for containment test: " << home_dir;
        }

        fs::path base_dir = fs::current_path(ec);
        if (ec || !is_within(base_dir, home_dir)) {
            base_dir = home_dir;
        }

        std::string home_tmpl = (base_dir / ".ljs_test_XXXXXX").string();
        char* created_home = mkdtemp(home_tmpl.data());
        if (!created_home) {
            GTEST_SKIP() << "No writable directory available inside home";
        }
        test_dir = created_home;

        fs::path ext_root = fs::temp_directory_path(ec);
        if (ec || is_within(ext_root, home_dir)) {
            ext_root = "/tmp";
        }
        if (!is_within(ext_root, home_dir)) {
            std::string ext_tmpl = (ext_root / "ljs_ext_XXXXXX").string();
            if (char* created_ext = mkdtemp(ext_tmpl.data())) {
                outside_dir = created_ext;
                outside_file = outside_dir / "outside.cpp";
                std::ofstream(outside_file) << "int main() {}\n";
            }
        }

        client = ClientContext{-1, uid, {}, test_dir.string()};
    }

    void TearDown() override {
        std::error_code ec;
        if (!test_dir.empty()) fs::remove_all(test_dir, ec);
        if (!outside_dir.empty()) fs::remove_all(outside_dir, ec);
    }

    fs::path create_file(const std::string& rel_name) {
        fs::path p = test_dir / rel_name;
        fs::create_directories(p.parent_path());
        std::ofstream(p) << "int main() {}\n";
        return p;
    }
};

TEST_F(ResolveSourceTest, ResolvesRelativeAbsoluteAndInHomeSymlink) {
    fs::path file = create_file("sub/sol.cpp");
    fs::path link = test_dir / "alias.cpp";
    fs::create_symlink(file, link);

    const std::string canonical = fs::weakly_canonical(file).string();

    auto rel_res = resolve_source(client, "sub/sol.cpp");
    ASSERT_TRUE(rel_res.has_value());
    EXPECT_EQ(*rel_res, canonical);
    EXPECT_FALSE(client.username.empty());

    EXPECT_EQ(resolve_source(client, file.string()), canonical);
    EXPECT_EQ(resolve_source(client, "alias.cpp"), canonical);
}

TEST_F(ResolveSourceTest, RejectsMissingAndNonRegularPaths) {
    fs::create_directories(test_dir / "folder");

    EXPECT_EQ(resolve_source(client, "missing.cpp"), std::nullopt);
    EXPECT_EQ(resolve_source(client, "folder"), std::nullopt);
}

TEST_F(ResolveSourceTest, RejectsPathsAndSymlinksOutsideHome) {
    if (outside_file.empty()) {
        GTEST_SKIP() << "Could not create temporary file outside home directory";
    }

    fs::path escape_link = test_dir / "escape.cpp";
    fs::create_symlink(outside_file, escape_link);

    std::error_code ec;
    fs::path rel_escape = fs::relative(outside_file, test_dir, ec);
    ASSERT_FALSE(ec);

    EXPECT_EQ(resolve_source(client, outside_file.string()), std::nullopt);
    EXPECT_EQ(resolve_source(client, rel_escape.string()), std::nullopt);
    EXPECT_EQ(resolve_source(client, "escape.cpp"), std::nullopt);
}

TEST_F(ResolveSourceTest, RejectsUnknownUid) {
    create_file("sol.cpp");

    uid_t unused_uid = 900000;
    while (getpwuid(unused_uid) != nullptr) {
        ++unused_uid;
    }
    client.uid = unused_uid;

    EXPECT_EQ(resolve_source(client, "sol.cpp"), std::nullopt);
}
