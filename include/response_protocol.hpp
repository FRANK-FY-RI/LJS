#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <iostream>

#include "transmission_protocol.hpp"
#include "verdict.hpp"

enum class ResponseCode : uint8_t {
    // 0x01 - 0x0F: Lifecycle / Queue
    IN_QUEUE            = 0x01,
    JUDGING             = 0x02,
    SERVER_BUSY         = 0x03,

    // 0x10 - 0x1F: Request Validation / CLI Help
    HELP                = 0x10,
    INVALID_REQUEST     = 0x11,
    BAD_ARG_COUNT       = 0x12,
    UNKNOWN_COMMAND     = 0x13,
    INVALID_IDENTIFIER  = 0x14,
    EMPTY_SOURCE        = 0x15,

    // 0x20 - 0x2F: Compilation & Per-Test-Case Verdicts
    AC                  = 0x20,
    WA                  = 0x21,
    TLE                 = 0x22,
    MLE                 = 0x23,
    RUNTIME_ERROR       = 0x24,
    COMPILATION_ERROR   = 0x25,
    COMPILATION_TLE     = 0x26,
    MISSING_ANSWER_FILE = 0x27,

    // 0x30 - 0x3F: Run / Submit Summary
    NO_TEST_CASES       = 0x30,
    FINAL_SUMMARY       = 0x31,

    // 0x40 - 0x4F: Internal / Sandbox / Process Errors
    SANDBOX_INIT_ERROR    = 0x40,
    SANDBOX_COPY_ERROR    = 0x41, // arg1: 0 = binary, 1 = input
    SANDBOX_RUN_ERROR     = 0x42,
    SANDBOX_COMPILE_ERROR = 0x43,
    METADATA_ERROR        = 0x44,
    DIFF_ERROR            = 0x45,
    CHILD_PROCESS_ERROR   = 0x46,
    PROCESS_ERROR         = 0x47,
    PERSISTENCE_ERROR     = 0x48,
    UNKNOWN_ERROR         = 0x4F
};

inline constexpr uint8_t EVENT_FLAG_NONE         = 0x00;
inline constexpr uint8_t EVENT_FLAG_TEST_CASE    = 0x01;
inline constexpr uint8_t EVENT_FLAG_RE_EXIT_CODE = 0x02;
inline constexpr uint8_t EVENT_FLAG_RE_SIGNAL    = 0x04;

inline constexpr size_t RESPONSE_EVENT_SIZE = 12;

struct ResponseEvent {
    ResponseCode code = ResponseCode::UNKNOWN_ERROR;
    uint8_t flags = EVENT_FLAG_NONE;
    int32_t arg1 = 0;
    int32_t arg2 = 0;
};

inline std::string encode_response_event(const ResponseEvent& ev) {
    std::string buf(RESPONSE_EVENT_SIZE, '\0');
    const uint8_t raw_code = static_cast<uint8_t>(ev.code);
    const uint16_t reserved = 0;

    std::memcpy(&buf[0], &raw_code, sizeof(raw_code));
    std::memcpy(&buf[1], &ev.flags, sizeof(ev.flags));
    std::memcpy(&buf[2], &reserved, sizeof(reserved));
    std::memcpy(&buf[4], &ev.arg1, sizeof(ev.arg1));
    std::memcpy(&buf[8], &ev.arg2, sizeof(ev.arg2));
    return buf;
}

inline bool decode_response_event(const std::string& payload, ResponseEvent& out) {
    if (payload.size() < RESPONSE_EVENT_SIZE) {
        return false;
    }

    uint8_t raw_code = 0;
    std::memcpy(&raw_code, &payload[0], sizeof(raw_code));
    out.code = static_cast<ResponseCode>(raw_code);
    std::memcpy(&out.flags, &payload[1], sizeof(out.flags));
    std::memcpy(&out.arg1, &payload[4], sizeof(out.arg1));
    std::memcpy(&out.arg2, &payload[8], sizeof(out.arg2));
    return true;
}

inline Verdict send_event(
    int cfd,
    ResponseCode code,
    int32_t arg1 = 0,
    int32_t arg2 = 0,
    uint8_t flags = EVENT_FLAG_NONE
) {
    const std::string frame = encode_response_event(ResponseEvent{code, flags, arg1, arg2});
    if (sendProtocol(cfd, frame) != Verdict::SUCCESS) {
        perror("server: send");
        return Verdict::CONNECTION_ERROR;
    }
    return Verdict::SUCCESS;
}


inline void render_event(const ResponseEvent& ev) {
    const auto print_boxed = [](const char* color, const std::string& text) {
        const size_t inner_width = std::max<size_t>(38, text.size());
        const size_t pad = inner_width - text.size();
        std::string border;
        border.reserve((inner_width + 2) * 3);
        for (size_t i = 0; i < inner_width + 2; ++i) {
            border += "─";
        }
        std::cout << "\n  " << color << "╭" << border << "╮\033[0m\n"
                  << "  " << color << "│ " << text << std::string(pad, ' ') << " │\033[0m\n"
                  << "  " << color << "╰" << border << "╯\033[0m\n";
    };

    const auto event_badge = [&ev]() -> const char* {
        switch (ev.code) {
            case ResponseCode::AC:                  return "\033[1;32m[OK]\033[0m";
            case ResponseCode::WA:                  return "\033[1;31m[WA]\033[0m";
            case ResponseCode::TLE:                 return "\033[1;33m[TLE]\033[0m";
            case ResponseCode::MLE:                 return "\033[1;35m[MLE]\033[0m";
            case ResponseCode::RUNTIME_ERROR:       return "\033[1;91m[RE]\033[0m";
            case ResponseCode::MISSING_ANSWER_FILE: return "\033[33m[!]\033[0m";
            case ResponseCode::CHILD_PROCESS_ERROR:
            case ResponseCode::PROCESS_ERROR:       return "\033[1;34m[!]\033[0m";
            default:                                return "\033[1;34m[*]\033[0m";
        }
    };

    if ((ev.flags & EVENT_FLAG_TEST_CASE) != 0) {
        std::cout << "  " << event_badge() << " \033[2mTest " << ev.arg1 << ":\033[0m ";
    }

    switch (ev.code) {
        case ResponseCode::IN_QUEUE:
            std::cout << "  \033[36m[..]\033[0m \033[36mIn queue...\033[0m\n";
            break;
        case ResponseCode::JUDGING:
            std::cout << "  \033[1;36m[>>]\033[0m \033[1;36mJudging...\033[0m\n\n";
            break;
        case ResponseCode::SERVER_BUSY:
            std::cout << "\n  \033[1;33m[BUSY]\033[0m Server busy \033[2m- please try again later\033[0m\n";
            break;
        case ResponseCode::HELP:
            std::cout << "\n  \033[1;36m╭──────────────────────────────────────────╮\033[0m\n"
                         "  \033[1;36m│\033[0m \033[1mLJS - Lab Judge System\033[0m    \033[2mby Omkar Singh\033[0m \033[1;36m│\033[0m\n"
                         "  \033[1;36m╰──────────────────────────────────────────╯\033[0m\n\n"
                         "  \033[1mUsage:\033[0m\n"
                         "    LJS <run|submit> <lab> <problem> <source>\n\n"
                         "  \033[1mCommands:\033[0m\n"
                         "    \033[36mrun\033[0m      Test solution against public example cases\n"
                         "    \033[36msubmit\033[0m   Evaluate solution against hidden test cases\n\n"
                         "  \033[1mExample:\033[0m\n"
                         "    \033[2m$ LJS run 1 1 prob_1.cpp\033[0m\n\n";
            break;
        case ResponseCode::INVALID_REQUEST:
            std::cout << "  \033[1;31m[ERR]\033[0m Invalid request\n";
            break;
        case ResponseCode::BAD_ARG_COUNT:
            std::cout << "  \033[1;31m[ERR]\033[0m Incorrect number of arguments. Expected: \033[1mLJS <run|submit> <lab> <problem> <source>\033[0m\n";
            break;
        case ResponseCode::UNKNOWN_COMMAND:
            std::cout << "  \033[1;31m[ERR]\033[0m Unknown command. Use \033[1m'run'\033[0m or \033[1m'submit'\033[0m.\n";
            break;
        case ResponseCode::INVALID_IDENTIFIER:
            std::cout << "  \033[1;31m[ERR]\033[0m Lab and problem numbers must be nonempty alphanumeric values.\n";
            break;
        case ResponseCode::EMPTY_SOURCE:
            std::cout << "  \033[1;31m[ERR]\033[0m Source code must not be empty.\n";
            break;
        case ResponseCode::AC:
            std::cout << "\033[1;32mAccepted\033[0m\n";
            break;
        case ResponseCode::WA:
            std::cout << "\033[1;31mWrong Answer\033[0m\n";
            break;
        case ResponseCode::TLE:
            std::cout << "\033[1;33mTime Limit Exceeded\033[0m\n";
            break;
        case ResponseCode::MLE:
            std::cout << "\033[1;35mMemory Limit Exceeded\033[0m\n";
            break;
        case ResponseCode::RUNTIME_ERROR:
            if ((ev.flags & EVENT_FLAG_RE_EXIT_CODE) != 0) {
                std::cout << "\033[1;91mProgram exited with exit code " << ev.arg2 << "\033[0m\n";
            } else if ((ev.flags & EVENT_FLAG_RE_SIGNAL) != 0) {
                const char* sig_name = strsignal(ev.arg2);
                std::cout << "\033[1;91m" << (sig_name ? sig_name : "Unknown signal") << "\033[0m\n";
            } else {
                std::cout << "\033[1;91mProgram exited with unknown error\033[0m\n";
            }
            break;
        case ResponseCode::COMPILATION_ERROR:
            print_boxed("\033[1;33m", "[CE] Compilation error");
            break;
        case ResponseCode::COMPILATION_TLE:
            print_boxed("\033[1;33m", "[TLE] Compilation Time Limit Exceeded");
            break;
        case ResponseCode::MISSING_ANSWER_FILE:
            std::cout << "  \033[33m[!]\033[0m \033[2mTest " << ev.arg1 << ":\033[0m \033[33mAnswer file " << ev.arg1 << " not present\033[0m\n";
            break;
        case ResponseCode::NO_TEST_CASES:
            print_boxed("\033[1;34m", "[--] No Test cases found");
            break;
        case ResponseCode::FINAL_SUMMARY: {
            const std::string counts = std::to_string(ev.arg1) + "/" + std::to_string(ev.arg2) + " Passed";
            if (ev.arg1 == ev.arg2) {
                print_boxed("\033[1;32m", "[PASS] Accepted - " + counts);
            } else {
                print_boxed("\033[1;31m", "[FAIL] Wrong Answer - " + counts);
            }
            break;
        }
        case ResponseCode::SANDBOX_INIT_ERROR:
            std::cout << "  \033[1;34m[ERR]\033[0m Unable to Initialize a new sandbox\n";
            break;
        case ResponseCode::SANDBOX_COPY_ERROR:
            if (ev.arg1 == 0) {
                std::cout << "  \033[1;34m[ERR]\033[0m Unable to copy binary file into the sandbox\n";
            } else {
                std::cout << "  \033[1;34m[ERR]\033[0m Unable to copy input file into the sandbox\n";
            }
            break;
        case ResponseCode::SANDBOX_RUN_ERROR:
            std::cout << "  \033[1;34m[ERR]\033[0m Unable to run the sandbox\n";
            break;
        case ResponseCode::SANDBOX_COMPILE_ERROR:
            std::cout << "  \033[1;34m[ERR]\033[0m sandbox error: Unable to compile\n";
            break;
        case ResponseCode::METADATA_ERROR:
            std::cout << "  \033[1;34m[ERR]\033[0m Unable to open metadata file\n";
            break;
        case ResponseCode::DIFF_ERROR:
            std::cout << "  \033[1;34m[ERR]\033[0m Unable to open output or answer files\n";
            break;
        case ResponseCode::CHILD_PROCESS_ERROR:
            std::cout << "\033[34mUnable to run some program\033[0m\n";
            break;
        case ResponseCode::PROCESS_ERROR:
            std::cout << "\033[34mProcess Error\033[0m\n";
            break;
        case ResponseCode::PERSISTENCE_ERROR:
            std::cout << "  \033[1;34m[ERR]\033[0m Unable to save submission\n";
            break;
        case ResponseCode::UNKNOWN_ERROR:
            std::cout << "\033[34mUnknown Error\033[0m\n";
            break;
        default:
            std::cout << "  \033[34m[*] Unknown response code ("
                      << static_cast<unsigned>(ev.code) << ")\033[0m\n";
            break;
    }

    std::cout << std::flush;
}

