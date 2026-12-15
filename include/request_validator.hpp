#pragma once

#include <cctype>
#include <optional>
#include <string>
#include <vector>

#include "response_protocol.hpp"

inline std::optional<ResponseCode> validate_request(
    const std::vector<std::string>& argv
) {
    if (argv.size() == 1 && argv[0] == "--help") {
        return ResponseCode::HELP;
    }

    if (argv.size() != 4)
        return ResponseCode::BAD_ARG_COUNT;

    if (argv[0] != "run" && argv[0] != "submit")
        return ResponseCode::UNKNOWN_COMMAND;

    const auto is_alphanumeric = [](const std::string& value) {
        if (value.empty()) return false;
        for (unsigned char c : value) {
            if (!std::isalnum(c)) return false;
        }
        return true;
    };

    if (!is_alphanumeric(argv[1]) || !is_alphanumeric(argv[2]))
        return ResponseCode::INVALID_IDENTIFIER;
    if (argv[3].empty())
        return ResponseCode::EMPTY_SOURCE;

    return std::nullopt;
}
