#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "../../include/process_utils.hpp"
#include "../../include/threadpool/threadsafe_queue.hpp"
#include "../../include/verdict.hpp"

// Expose private members of Isolate for unit testing without modifying production headers.
#define class struct
#include "../../include/isolate_utils.hpp"
#undef class

namespace fs = std::filesystem;

// --- init_free_box_ids() ---

TEST(IsolateSandboxTest, InitFreeBoxIdsPopulatesUniqueRangeOnce) {
    Isolate::init_free_box_ids();

    std::vector<int> ids;
    ids.reserve(1000);
    int id = 0;
    while (Isolate::free_box_ids.try_pop(id)) {
        ids.push_back(id);
    }

    ASSERT_EQ(ids.size(), 1000u);

    // Calling init_free_box_ids() again must be a no-op.
    Isolate::init_free_box_ids();
    EXPECT_TRUE(Isolate::free_box_ids.empty());

    // Restore original order before sorting a copy for range validation.
    for (int v : ids) {
        Isolate::free_box_ids.push(v);
    }

    std::sort(ids.begin(), ids.end());
    EXPECT_EQ(ids.front(), 0);
    EXPECT_EQ(ids.back(), 999);
    EXPECT_EQ(std::adjacent_find(ids.begin(), ids.end()), ids.end());
}

// --- metadata_verdict() ---

class IsolateMetadataTest : public ::testing::Test {
protected:
    fs::path meta_dir;

    void SetUp() override {
        std::string tmpl = (fs::temp_directory_path() / "ljs_meta_XXXXXX").string();
        char* created = mkdtemp(tmpl.data());
        ASSERT_NE(created, nullptr);
        meta_dir = created;
    }

    void TearDown() override {
        std::error_code ec;
        if (!meta_dir.empty()) fs::remove_all(meta_dir, ec);
    }

    Verdict verdict_for(std::string_view content) {
        fs::path meta_file = meta_dir / "run.meta";
        std::ofstream(meta_file, std::ios::trunc) << content;
        Isolate sandbox;
        return sandbox.metadata_verdict(meta_file.string());
    }
};

TEST_F(IsolateMetadataTest, CleanExitReturnsSuccess) {
    EXPECT_EQ(verdict_for("time:0.002\ntime-wall:0.010\nmax-rss:3200\ncg-mem:1024\nexitcode:0\n"),
              Verdict::SUCCESS);
    EXPECT_TRUE(exitsig.empty());
}

TEST_F(IsolateMetadataTest, OomKilledReturnsMLE) {
    EXPECT_EQ(verdict_for("cg-mem:10240\ncg-oom-killed:1\nstatus:SG\nexitsig:9\n"),
              Verdict::MLE);
}

TEST_F(IsolateMetadataTest, TimeoutReturnsTLE) {
    EXPECT_EQ(verdict_for("time:2.001\nstatus:TO\nmessage:Time limit exceeded\n"),
              Verdict::TLE);
}

TEST_F(IsolateMetadataTest, NonZeroExitCodeReturnsRuntimeError) {
    EXPECT_EQ(verdict_for("exitcode:2\nstatus:RE\n"), Verdict::RUNTIME_ERROR);
    EXPECT_EQ(exitsig, "-2");
}

TEST_F(IsolateMetadataTest, SignalTerminationReturnsRuntimeError) {
    EXPECT_EQ(verdict_for("exitsig:11\nstatus:SG\n"), Verdict::RUNTIME_ERROR);
    EXPECT_EQ(exitsig, "11");
}

TEST_F(IsolateMetadataTest, MissingFileReturnsProcessError) {
    Isolate sandbox;
    EXPECT_EQ(sandbox.metadata_verdict((meta_dir / "missing.meta").string()),
              Verdict::PROCESS_ERROR);
}

TEST_F(IsolateMetadataTest, EmptyFileReturnsProcessError) {
    EXPECT_EQ(verdict_for(""), Verdict::PROCESS_ERROR);
}
