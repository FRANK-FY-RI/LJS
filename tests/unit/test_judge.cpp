#include <gtest/gtest.h>
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include "../../include/judge.hpp"
#include "../../include/request_validator.hpp"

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
    const std::vector<std::vector<std::string>> invalid_cases = {
        {},
        {"run", "1", "1"},
        {"run", "1", "1", "int main() {}", "extra"},
        {"custom_run", "1", "1", "int main() {}"},
        {"RUN", "1", "1", "int main() {}"},
        {"", "1", "1", "int main() {}"},
        {"run", "", "1", "int main() {}"},
        {"run", "1", "", "int main() {}"},
        {"run", "../1", "1", "int main() {}"},
        {"run", "1", "../2", "int main() {}"},
        {"submit", "1/../../etc", "1", "int main() {}"},
        {"submit", "1", "1_2", "int main() {}"},
        {"submit", "1-2", "1", "int main() {}"},
        {"submit", "1 2", "1", "int main() {}"},
        {"run", "1", "1", ""},
    };

    for (size_t i = 0; i < invalid_cases.size(); ++i) {
        SCOPED_TRACE("invalid_cases index " + std::to_string(i));
        EXPECT_TRUE(validate_request(invalid_cases[i]).has_value());
    }
}
