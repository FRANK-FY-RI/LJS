#include <gtest/gtest.h>

#include <csignal>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

#include "config.hpp"
#include "response_protocol.hpp"
#include "socket.hpp"
#include "transmission_protocol.hpp"

#ifndef LJS_BENCH_SAMPLE_DIR
#define LJS_BENCH_SAMPLE_DIR "benchmark/sample_src"
#endif

namespace {

std::string getenv_or(const char* key, const char* fallback) {
    const char* val = std::getenv(key);
    return (val && *val) ? std::string(val) : std::string(fallback);
}

std::string load_sample_source(const std::string& filename) {
    const std::filesystem::path dir = getenv_or("LJS_TEST_SAMPLE_DIR", LJS_BENCH_SAMPLE_DIR);
    const std::filesystem::path full_path = dir / filename;
    std::ifstream in(full_path, std::ios::binary);
    EXPECT_TRUE(in.is_open()) << "Failed to open sample file: " << full_path;
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string format_events(const std::vector<ResponseEvent>& events) {
    std::ostringstream ss;
    ss << "[";
    for (size_t i = 0; i < events.size(); ++i) {
        if (i > 0) ss << ", ";
        ss << "{code=0x" << std::hex << static_cast<unsigned>(events[i].code)
           << ", flags=0x" << static_cast<unsigned>(events[i].flags)
           << std::dec << ", arg1=" << events[i].arg1
           << ", arg2=" << events[i].arg2 << "}";
    }
    ss << "]";
    return ss.str();
}

class SampleVerdictTest : public ::testing::Test {
protected:
    std::string sock_addr;
    std::string command;
    std::string lab;
    std::string prob;

    void SetUp() override {
        std::signal(SIGPIPE, SIG_IGN);
        sock_addr = getenv_or("LJS_TEST_SOCK", SV_SOCK_ADDR);
        command = getenv_or("LJS_TEST_CMD", "run");
        lab = getenv_or("LJS_TEST_LAB", "1");
        prob = getenv_or("LJS_TEST_PROB", "1");

        if (access(sock_addr.c_str(), F_OK) != 0) {
            GTEST_SKIP() << "LJS_server socket not found at " << sock_addr
                         << " (start ./build/LJS_server to run integration verdict tests)";
        }
    }

    std::vector<ResponseEvent> submit_sample(const std::string& filename) {
        const std::string source_code = load_sample_source(filename);
        EXPECT_FALSE(source_code.empty()) << "Sample file is empty: " << filename;

        const std::vector<std::string> req = {command, lab, prob, source_code};
        std::string payload;
        EXPECT_EQ(Encoder(req, payload), Verdict::SUCCESS);

        const int sfd = socket(AF_UNIX, SOCK_STREAM, 0);
        EXPECT_NE(sfd, -1) << "socket() failed";
        if (sfd == -1) return {};

        struct timeval tv{};
        tv.tv_sec = 30;
        tv.tv_usec = 0;
        setsockopt(sfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(sfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        std::strncpy(addr.sun_path, sock_addr.c_str(), sizeof(addr.sun_path) - 1);

        const int conn_rc = connect(sfd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        EXPECT_EQ(conn_rc, 0) << "Failed to connect to LJS_server at " << sock_addr;
        if (conn_rc != 0) {
            close(sfd);
            return {};
        }

        EXPECT_EQ(sendProtocol(sfd, payload), Verdict::SUCCESS);
        shutdown(sfd, SHUT_WR);

        std::vector<ResponseEvent> events;
        std::string resp;
        Verdict recv_status = Verdict::FAILURE;
        while ((recv_status = recvProtocol(sfd, resp)) == Verdict::SUCCESS) {
            ResponseEvent ev{};
            EXPECT_TRUE(decode_response_event(resp, ev)) << "Malformed response frame";
            events.push_back(ev);
        }
        EXPECT_EQ(recv_status, Verdict::FAILURE) << "Unexpected socket error while receiving events";
        close(sfd);

        return events;
    }

    static bool has_code(const std::vector<ResponseEvent>& events, ResponseCode code) {
        for (const auto& ev : events) {
            if (ev.code == code) return true;
        }
        return false;
    }

    static bool has_runtime_signal(const std::vector<ResponseEvent>& events, int sig) {
        for (const auto& ev : events) {
            if (ev.code == ResponseCode::RUNTIME_ERROR &&
                (ev.flags & EVENT_FLAG_RE_SIGNAL) != 0 &&
                ev.arg2 == sig) {
                return true;
            }
        }
        return false;
    }
};

TEST_F(SampleVerdictTest, Accepted) {
    const auto events = submit_sample("ac.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(has_code(events, ResponseCode::IN_QUEUE));
    EXPECT_TRUE(has_code(events, ResponseCode::JUDGING));
    EXPECT_TRUE(has_code(events, ResponseCode::AC));

    bool summary_passed = false;
    for (const auto& ev : events) {
        if (ev.code == ResponseCode::FINAL_SUMMARY) {
            summary_passed = (ev.arg2 > 0 && ev.arg1 == ev.arg2);
        }
    }
    EXPECT_TRUE(summary_passed);
}

TEST_F(SampleVerdictTest, WrongAnswer) {
    const auto events = submit_sample("wa.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(has_code(events, ResponseCode::WA));
    bool summary_failed = false;
    for (const auto& ev : events) {
        if (ev.code == ResponseCode::FINAL_SUMMARY) {
            summary_failed = (ev.arg2 > 0 && ev.arg1 < ev.arg2);
        }
    }
    EXPECT_TRUE(summary_failed);
}

TEST_F(SampleVerdictTest, TimeLimitExceeded) {
    const auto events = submit_sample("tle.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(has_code(events, ResponseCode::TLE));
}

TEST_F(SampleVerdictTest, MemoryLimitExceeded) {
    const auto events = submit_sample("mle.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(has_code(events, ResponseCode::MLE));
}

TEST_F(SampleVerdictTest, Segfault) {
    const auto events = submit_sample("segfault.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(has_runtime_signal(events, SIGSEGV));
}

TEST_F(SampleVerdictTest, FloatingPointException) {
    const auto events = submit_sample("sigfpe.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(has_runtime_signal(events, SIGFPE));
}

TEST_F(SampleVerdictTest, AbortSignal) {
    const auto events = submit_sample("sigabrt.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(has_runtime_signal(events, SIGABRT));
}

TEST_F(SampleVerdictTest, CompilationError) {
    const auto events = submit_sample("ce.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(has_code(events, ResponseCode::COMPILATION_ERROR));
}

TEST_F(SampleVerdictTest, CompilerBomb) {
    const auto events = submit_sample("compiler_bomb.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(
        has_code(events, ResponseCode::COMPILATION_TLE) ||
        has_code(events, ResponseCode::COMPILATION_ERROR)
    );
}

TEST_F(SampleVerdictTest, ForkBomb) {
    const auto events = submit_sample("fork_bomb.cpp");
    SCOPED_TRACE(format_events(events));

    EXPECT_TRUE(
        has_code(events, ResponseCode::TLE) ||
        has_code(events, ResponseCode::MLE) ||
        has_code(events, ResponseCode::RUNTIME_ERROR) ||
        has_code(events, ResponseCode::PROCESS_ERROR) ||
        has_code(events, ResponseCode::CHILD_PROCESS_ERROR)
    );
}

} // namespace
