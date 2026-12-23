#include <benchmark/benchmark.h>

#include <atomic>
#include <csignal>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>
#include <vector>

#include "config.hpp"
#include "response_protocol.hpp"
#include "transmission_protocol.hpp"

#ifndef LJS_BENCH_SAMPLE_DIR
#define LJS_BENCH_SAMPLE_DIR "benchmark/sample_src"
#endif

static std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Returns: 0 = completed, 1 = server busy, -1 = connection/protocol error
static int send_one_request(const std::string& payload) {
    int sfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sfd == -1) return -1;

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, SV_SOCK_ADDR, sizeof(addr.sun_path) - 1);

    if (connect(sfd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1) {
        close(sfd);
        return -1;
    }

    if (sendProtocol(sfd, payload) != Verdict::SUCCESS) {
        close(sfd);
        return -1;
    }
    shutdown(sfd, SHUT_WR);

    bool busy = false;
    std::string resp;
    while (recvProtocol(sfd, resp) == Verdict::SUCCESS) {
        ResponseEvent ev{};
        if (decode_response_event(resp, ev) && ev.code == ResponseCode::SERVER_BUSY) {
            busy = true;
        }
    }

    close(sfd);
    return busy ? 1 : 0;
}

static void BM_Concurrent_AC(benchmark::State& state) {
    std::signal(SIGPIPE, SIG_IGN);

    const std::string source = read_file(std::string(LJS_BENCH_SAMPLE_DIR) + "/ac.cpp");
    if (source.empty()) {
        state.SkipWithError("Could not read benchmark/sample_src/ac.cpp");
        return;
    }

    std::string payload;
    if (Encoder({"run", "1", "1", source}, payload) != Verdict::SUCCESS) {
        state.SkipWithError("Failed to encode request");
        return;
    }

    const int num_clients = static_cast<int>(state.range(0));
    std::atomic<int> completed{0};
    std::atomic<int> busy{0};
    std::atomic<int> errors{0};

    for (auto _ : state) {
        std::vector<std::thread> threads;
        threads.reserve(num_clients);

        for (int i = 0; i < num_clients; ++i) {
            threads.emplace_back([&]() {
                int res = send_one_request(payload);
                if (res == 0) ++completed;
                else if (res == 1) ++busy;
                else ++errors;
            });
        }

        for (auto& t : threads) {
            t.join();
        }
    }

    state.SetItemsProcessed(state.iterations() * num_clients);
    state.counters["completed"] = completed.load();
    state.counters["busy"] = busy.load();
    state.counters["errors"] = errors.load();
}

BENCHMARK(BM_Concurrent_AC)
    ->Arg(50)
    ->Arg(100)
    ->Arg(200)
    ->Arg(300)
    ->Arg(400)
    ->Arg(600)
    ->Arg(1000)
    ->UseRealTime()
    ->Unit(benchmark::kMillisecond)
    ->Iterations(5);

BENCHMARK_MAIN();
