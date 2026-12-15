#include <gtest/gtest.h>
#include <algorithm>
#include <cctype>
#include <string>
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
