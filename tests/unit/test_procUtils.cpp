#include <gtest/gtest.h>
#include <fcntl.h>
#include <unistd.h>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "../../include/process_utils.hpp"

namespace fs = std::filesystem;

namespace {

Verdict run_sh(const char* script,
               int in_fd = -1,
               int out_fd = -1,
               const ProcessLimits& limits = COMMON_LIMITS) {
    char sh[] = "sh";
    char flag[] = "-c";
    std::string cmd(script);
    char* args[] = {sh, flag, cmd.data(), nullptr};
    return new_process("/bin/sh", args, in_fd, out_fd, -1, limits);
}

}  // namespace

class ProcessUtilsTest : public ::testing::Test {
protected:
    fs::path temp_dir;

    void SetUp() override {
        std::string tmpl = (fs::temp_directory_path() / "ljs_proc_XXXXXX").string();
        char* created = mkdtemp(tmpl.data());
        ASSERT_NE(created, nullptr);
        temp_dir = created;
    }

    void TearDown() override {
        std::error_code ec;
        if (!temp_dir.empty()) fs::remove_all(temp_dir, ec);
    }

    fs::path write_file(const std::string& rel_path, const std::string& content) {
        fs::path p = temp_dir / rel_path;
        fs::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary) << content;
        return p;
    }

    static std::string read_file(const fs::path& p) {
        std::ifstream ifs(p, std::ios::binary);
        return {std::istreambuf_iterator<char>(ifs), {}};
    }
};

// --- new_process() ---

TEST_F(ProcessUtilsTest, NewProcessExitCodes) {
    EXPECT_EQ(run_sh("exit 0"), Verdict::SUCCESS);
    EXPECT_EQ(run_sh("exit 1"), Verdict::FAILURE);
}

TEST_F(ProcessUtilsTest, NewProcessNonExistentBinary) {
    char bin[] = "nonexistent";
    char* args[] = {bin, nullptr};
    EXPECT_EQ(new_process("/nonexistent/ljs_binary", args, -1, -1, -1), Verdict::FAILURE);
}

TEST_F(ProcessUtilsTest, NewProcessWallTimeout) {
    int pipe_fds[2] = {-1, -1};
    ASSERT_EQ(pipe(pipe_fds), 0);

    ProcessLimits zero_timeout = COMMON_LIMITS;
    zero_timeout.wall_timeout = std::chrono::seconds{0};

    // Child blocks reading from the open pipe (0% CPU) and times out immediately.
    Verdict v = run_sh("read -r _", pipe_fds[0], -1, zero_timeout);

    close(pipe_fds[0]);
    close(pipe_fds[1]);
    EXPECT_EQ(v, Verdict::TLE);
}

TEST_F(ProcessUtilsTest, NewProcessIoRedirection) {
    fs::path in_file = write_file("in.txt", "hello world\n");
    fs::path out_file = temp_dir / "out.txt";

    int in_fd = open(in_file.c_str(), O_RDONLY);
    int out_fd = open(out_file.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    ASSERT_GE(in_fd, 0);
    ASSERT_GE(out_fd, 0);

    Verdict v = run_sh("IFS= read -r line && printf '%s\\n' \"$line\"", in_fd, out_fd);
    close(in_fd);
    close(out_fd);

    EXPECT_EQ(v, Verdict::SUCCESS);
    EXPECT_EQ(read_file(out_file), "hello world\n");
}

// --- rm() ---

TEST_F(ProcessUtilsTest, RmExistingAndMissingFiles) {
    fs::path target = write_file("to_delete.txt", "data");
    ASSERT_TRUE(fs::exists(target));

    EXPECT_EQ(rm(target.string()), Verdict::SUCCESS);
    EXPECT_FALSE(fs::exists(target));
    EXPECT_EQ(rm(target.string()), Verdict::FAILURE);
}

// --- diff() ---

TEST_F(ProcessUtilsTest, DiffMatchingAndTrailingWhitespace) {
    fs::path base = write_file("base.txt", "42\nhello\n");
    fs::path same = write_file("same.txt", "42\nhello\n");
    fs::path trailing_ws = write_file("ws.txt", "42   \r\nhello\t \n");

    EXPECT_EQ(diff(base.string(), same.string()), Verdict::SUCCESS);
    EXPECT_EQ(diff(base.string(), trailing_ws.string()), Verdict::SUCCESS);
}

TEST_F(ProcessUtilsTest, DiffMismatchedContentAndLineCount) {
    fs::path base = write_file("base.txt", "line 1\nline 2\n");
    fs::path changed = write_file("changed.txt", "line 1\nline X\n");
    fs::path shorter = write_file("shorter.txt", "line 1\n");

    EXPECT_EQ(diff(base.string(), changed.string()), Verdict::FAILURE);
    EXPECT_EQ(diff(base.string(), shorter.string()), Verdict::FAILURE);
}

TEST_F(ProcessUtilsTest, DiffMissingFileReturnsProcessError) {
    fs::path existing = write_file("exists.txt", "abc\n");
    std::string missing = (temp_dir / "missing.txt").string();

    EXPECT_EQ(diff(existing.string(), missing), Verdict::PROCESS_ERROR);
    EXPECT_EQ(diff(missing, existing.string()), Verdict::PROCESS_ERROR);
}

// --- copy_file() ---

TEST_F(ProcessUtilsTest, CopyFileCreatesAndOverwrites) {
    fs::path dest_dir = temp_dir / "dest";
    fs::create_directories(dest_dir);

    fs::path src1 = write_file("src/item.txt", "first version");
    EXPECT_EQ(copy_file(src1.string(), dest_dir.string()), Verdict::SUCCESS);
    EXPECT_EQ(read_file(dest_dir / "item.txt"), "first version");

    fs::path src2 = write_file("other/item.txt", "second version");
    EXPECT_EQ(copy_file(src2.string(), dest_dir.string()), Verdict::SUCCESS);
    EXPECT_EQ(read_file(dest_dir / "item.txt"), "second version");
}

TEST_F(ProcessUtilsTest, CopyFileFailsOnInvalidPaths) {
    fs::path src = write_file("src.txt", "payload");
    fs::path ok_dir = temp_dir / "ok_dir";
    fs::create_directories(ok_dir);

    EXPECT_EQ(copy_file((temp_dir / "missing.txt").string(), ok_dir.string()),
              Verdict::PROCESS_ERROR);
    EXPECT_EQ(copy_file(src.string(), (temp_dir / "missing_dir").string()),
              Verdict::PROCESS_ERROR);
}
