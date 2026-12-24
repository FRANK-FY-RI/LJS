#include <gtest/gtest.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "../../include/judge.hpp"
#include "../../include/request_validator.hpp"
#include "../../include/response_protocol.hpp"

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
    EXPECT_EQ(validate_request({"run", "1", "1", "int main() { return 0; }"}), std::nullopt);
    EXPECT_EQ(validate_request({"submit", "Lab2A", "Prob3", "int main() {}"}), std::nullopt);
}

TEST(JudgeValidateRequestTest, RejectsMalformedRequests) {
    struct InvalidCase {
        std::vector<std::string> args;
        ResponseCode expected;
    };

    const std::vector<InvalidCase> invalid_cases = {
        {{"--help"}, ResponseCode::HELP},
        {{}, ResponseCode::BAD_ARG_COUNT},
        {{"run", "1", "1"}, ResponseCode::BAD_ARG_COUNT},
        {{"run", "1", "1", "int main() {}", "extra"}, ResponseCode::BAD_ARG_COUNT},
        {{"custom_run", "1", "1", "int main() {}"}, ResponseCode::UNKNOWN_COMMAND},
        {{"RUN", "1", "1", "int main() {}"}, ResponseCode::UNKNOWN_COMMAND},
        {{"", "1", "1", "int main() {}"}, ResponseCode::UNKNOWN_COMMAND},
        {{"run", "", "1", "int main() {}"}, ResponseCode::INVALID_IDENTIFIER},
        {{"run", "1", "", "int main() {}"}, ResponseCode::INVALID_IDENTIFIER},
        {{"run", "../1", "1", "int main() {}"}, ResponseCode::INVALID_IDENTIFIER},
        {{"run", "1", "../2", "int main() {}"}, ResponseCode::INVALID_IDENTIFIER},
        {{"submit", "1/../../etc", "1", "int main() {}"}, ResponseCode::INVALID_IDENTIFIER},
        {{"submit", "1", "1_2", "int main() {}"}, ResponseCode::INVALID_IDENTIFIER},
        {{"submit", "1-2", "1", "int main() {}"}, ResponseCode::INVALID_IDENTIFIER},
        {{"submit", "1 2", "1", "int main() {}"}, ResponseCode::INVALID_IDENTIFIER},
        {{"run", "1", "1", ""}, ResponseCode::EMPTY_SOURCE},
    };

    for (size_t i = 0; i < invalid_cases.size(); ++i) {
        SCOPED_TRACE("invalid_cases index " + std::to_string(i));
        EXPECT_EQ(validate_request(invalid_cases[i].args), invalid_cases[i].expected);
    }
}

// --- response_protocol ---

TEST(ResponseProtocolTest, EncodesAndDecodesRoundTrip) {
    const std::vector<ResponseEvent> cases = {
        {ResponseCode::IN_QUEUE, EVENT_FLAG_NONE, 0, 0},
        {ResponseCode::AC, EVENT_FLAG_TEST_CASE, 1, 0},
        {ResponseCode::RUNTIME_ERROR, EVENT_FLAG_TEST_CASE | EVENT_FLAG_RE_SIGNAL, 2, 11},
        {ResponseCode::RUNTIME_ERROR, EVENT_FLAG_TEST_CASE | EVENT_FLAG_RE_EXIT_CODE, 3, 255},
        {ResponseCode::FINAL_SUMMARY, EVENT_FLAG_NONE, 7, 10},
        {ResponseCode::UNKNOWN_ERROR, EVENT_FLAG_NONE, -42, -1},
    };

    for (size_t i = 0; i < cases.size(); ++i) {
        SCOPED_TRACE("case index " + std::to_string(i));
        const std::string encoded = encode_response_event(cases[i]);
        ASSERT_EQ(encoded.size(), RESPONSE_EVENT_SIZE);

        ResponseEvent decoded{};
        ASSERT_TRUE(decode_response_event(encoded, decoded));
        EXPECT_EQ(decoded.code, cases[i].code);
        EXPECT_EQ(decoded.flags, cases[i].flags);
        EXPECT_EQ(decoded.arg1, cases[i].arg1);
        EXPECT_EQ(decoded.arg2, cases[i].arg2);
    }
}

TEST(ResponseProtocolTest, RejectsTruncatedAndAcceptsExtendedPayloads) {
    ResponseEvent decoded{};
    EXPECT_FALSE(decode_response_event("", decoded));
    EXPECT_FALSE(decode_response_event(std::string(RESPONSE_EVENT_SIZE - 1, '\0'), decoded));

    std::string extended = encode_response_event({ResponseCode::COMPILATION_ERROR, EVENT_FLAG_NONE, 0, 0});
    extended += "extra diagnostic detail";
    ASSERT_TRUE(decode_response_event(extended, decoded));
    EXPECT_EQ(decoded.code, ResponseCode::COMPILATION_ERROR);
    EXPECT_EQ(decoded.flags, EVENT_FLAG_NONE);
    EXPECT_EQ(decoded.arg1, 0);
    EXPECT_EQ(decoded.arg2, 0);
}

// --- Database persistence & transactions ---

class DatabasePersistenceTest : public ::testing::Test {
protected:
    std::filesystem::path tmp_dir;
    std::filesystem::path db_path;
    std::filesystem::path schema_path;

    void SetUp() override {
        std::string tmpl = (std::filesystem::temp_directory_path() / "ljs_db_test_XXXXXX").string();
        char* created = mkdtemp(tmpl.data());
        ASSERT_NE(created, nullptr);
        tmp_dir = created;
        db_path = tmp_dir / "test.db";
        schema_path = tmp_dir / "schema.sql";

        std::ofstream out(schema_path);
        out << "CREATE TABLE IF NOT EXISTS submissions ("
               "submissions_id INTEGER PRIMARY KEY, "
               "user_id TEXT, code_id TEXT, verdict TEXT);\n"
               "CREATE TABLE IF NOT EXISTS codes ("
               "code_id TEXT PRIMARY KEY, code TEXT);\n";
    }

    void TearDown() override {
        std::error_code ec;
        if (!tmp_dir.empty()) std::filesystem::remove_all(tmp_dir, ec);
    }

    int count_rows(const Database& db, const std::string& table) {
        sqlite3_stmt* stmt = nullptr;
        const std::string q = "SELECT COUNT(*) FROM " + table;
        EXPECT_EQ(sqlite3_prepare_v2(db.handle(), q.c_str(), -1, &stmt, nullptr), SQLITE_OK);
        int count = -1;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
        return count;
    }
};

TEST_F(DatabasePersistenceTest, TransactionCommitsAndRollsBackAtomically) {
    Database db(db_path.string());
    ASSERT_EQ(db.schema_init(schema_path.string()), 0);
    LJSdatabase ljs_db(db, "submissions", "codes");

    // Duplicate code_id succeeds with ignore_conflicts=true
    ASSERT_EQ(db.run_transaction([&]() {
        if (ljs_db.codes.insert_row({{"code_id", "abc"}, {"code", "/tmp/abc.cpp"}}, true) != 0) return 1;
        if (ljs_db.submissions.insert_row({{"user_id", "u1"}, {"code_id", "abc"}, {"verdict", "AC"}}) != 0) return 1;
        return 0;
    }), 0);

    ASSERT_EQ(db.run_transaction([&]() {
        if (ljs_db.codes.insert_row({{"code_id", "abc"}, {"code", "/tmp/abc.cpp"}}, true) != 0) return 1;
        if (ljs_db.submissions.insert_row({{"user_id", "u2"}, {"code_id", "abc"}, {"verdict", "WA"}}) != 0) return 1;
        return 0;
    }), 0);

    EXPECT_EQ(count_rows(db, "codes"), 1);
    EXPECT_EQ(count_rows(db, "submissions"), 2);

    // Failed transaction rolls back partial insert
    ASSERT_NE(db.run_transaction([&]() {
        if (ljs_db.codes.insert_row({{"code_id", "xyz"}, {"code", "/tmp/xyz.cpp"}}, true) != 0) return 1;
        return 1; // force failure before commit
    }), 0);

    EXPECT_EQ(count_rows(db, "codes"), 1);
    EXPECT_EQ(count_rows(db, "submissions"), 2);
}

TEST_F(DatabasePersistenceTest, ConcurrentTransactionsSucceedWithoutContentionErrors) {
    Database db(db_path.string());
    ASSERT_EQ(db.schema_init(schema_path.string()), 0);
    LJSdatabase ljs_db(db, "submissions", "codes");

    constexpr int num_threads = 8;
    constexpr int per_thread = 15;
    std::atomic<int> failures{0};
    std::vector<std::thread> workers;

    for (int t = 0; t < num_threads; ++t) {
        workers.emplace_back([&, t]() {
            for (int i = 0; i < per_thread; ++i) {
                const std::string cid = "code_" + std::to_string(i % 5);
                const int rc = db.run_transaction([&]() {
                    if (ljs_db.codes.insert_row({{"code_id", cid}, {"code", "/tmp/" + cid + ".cpp"}}, true) != 0) return 1;
                    if (ljs_db.submissions.insert_row({{"user_id", "u" + std::to_string(t)}, {"code_id", cid}, {"verdict", "AC"}}) != 0) return 1;
                    return 0;
                });
                if (rc != 0) ++failures;
            }
        });
    }
    for (auto& w : workers) w.join();

    EXPECT_EQ(failures.load(), 0);
    EXPECT_EQ(count_rows(db, "codes"), 5);
    EXPECT_EQ(count_rows(db, "submissions"), num_threads * per_thread);
}
