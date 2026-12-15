#pragma once

#include <cctype>
#include <optional>
#include <string>
#include <vector>

inline std::optional<std::string> validate_request(
    const std::vector<std::string>& argv
) {

    if(argv.size() == 1 && argv[0] == "--help") {
        return "LJS - Lab Judge System\n"
               "\t\t\t-By Omkar Singh\n\n"
               "Usage:\n"
               "\tLJS <run|submit> <lab> <problem> <source>\n";
    }

    if (argv.size() != 4)
        return "Incorrect number of arguments. Expected: LJS <run|submit> <lab> <problem> <source>\n";

    if (argv[0] != "run" && argv[0] != "submit")
        return "Unknown command. Use 'run' or 'submit'.\n";

    const auto is_alphanumeric = [](const std::string& value) {
        if (value.empty()) return false;
        for (unsigned char c : value) {
            if (!std::isalnum(c)) return false;
        }
        return true;
    };

    if (!is_alphanumeric(argv[1]) || !is_alphanumeric(argv[2]))
        return "Lab and problem numbers must be nonempty alphanumeric values.\n";
    if (argv[3].empty())
        return "Source code must not be empty.\n";

    return std::nullopt;
}
