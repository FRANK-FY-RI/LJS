# Lab Judge System (LJS)

A lightweight programming judge built in C++17 for programming labs and coding examinations.

LJS uses a persistent client-server architecture over UNIX domain sockets. Submissions are queued and processed concurrently by a custom thread pool. Both compilation and execution take place inside IOI's `isolate` sandbox with controlled resource limits. Submission metadata and source code are persisted using SQLite.

## Features

* **Persistent Client-Server Architecture** - A long-running `LJS_server` accepts requests from lightweight CLI clients over POSIX UNIX domain sockets.
* **Bounded Concurrent Scheduling** - A custom thread pool and bounded MPMC queue (`try_submit`) process submissions concurrently while rejecting overload bursts cleanly.
* **Sandboxed Compilation and Execution** - Both `g++` compilation and binary execution run inside IOI's `isolate` (`--cg`) sandbox under strict CPU, wall-clock, and cgroup memory limits.
* **Resource Limits** - CPU time, memory, wall time, file size, open descriptors, and process counts are restricted via `isolate` cgroups, `setrlimit`, and a process-group timeout watchdog.
* **Inline Source Delivery & `SO_PEERCRED` Auth** - Clients read source files locally under their own OS permissions and transmit source bytes inline, while the server authenticates caller identity (`UID` → username) via `SO_PEERCRED` without accessing client filesystem paths.
* **Shared Request Validation** - Client pre-flight checks and server ingress share a unified validator enforcing valid commands, argument counts, strict alphanumeric lab/problem identifiers, and non-empty source payloads.
* **Compact Binary Response Protocol** - The server streams fixed 12-byte binary `ResponseEvent` frames over a length-prefixed wire protocol, keeping all ANSI formatting and verdict presentation in the client.
* **Run & Submit Modes** - `run` tests against public example cases, while `submit` evaluates against the problem's test cases.
* **Persistent Submissions** - SQLite stores submission metadata, including user, content-derived code ID, and final verdict.
* **Persistent Source Storage** - Submitted source files are stored independently of the user's original filesystem path.
* **Content-Derived Code IDs** - Source code is assigned a deterministic 128-bit content identifier using two independent 64-bit rolling hashes.
* **Reusable Sandbox IDs** - A thread-safe ID pool allocates and reclaims isolate sandbox IDs across concurrent jobs.
* **Automatic Cleanup** - Temporary binaries, sandbox environments, and execution artifacts are cleaned up after judging.
* **Config-Driven Environment Setup** - Lab paths, compiler settings, and resource limits are configured centrally.
* **Robustness Testing** - The test suite covers resource exhaustion, malformed requests, path traversal, client disconnects, sandbox lifecycle, process termination, and concurrent submissions.

(Note: The `custom_run` feature has been deprecated in favor of the standard `run` and `submit` pipelines.)

## Architecture

### Judging Pipeline

LJS separates request handling, concurrent scheduling, judging, sandboxed compilation and execution, and persistence into distinct components:

![LJS Architecture Overview](assets/LJS_architecture_overview.png)

## Security Model

Security-sensitive validation and isolation are enforced by the server rather than trusting the client:

1. The client reads the solution file locally under the invoking user's OS permissions and transmits the source code bytes inline—the server never resolves or opens client-supplied host filesystem paths, eliminating symlink escapes and TOCTOU file-swap races.
2. The server authenticates the connecting process credentials (`UID`, `PID`) via `SO_PEERCRED`, resolves the system username, and applies socket read/write timeouts (`SO_RCVTIMEO` / `SO_SNDTIMEO`) to prevent stalled connections.
3. Bounded queue backpressure (`try_submit`) rejects excess concurrent connections immediately with `SERVER_BUSY`.
4. The server independently validates the command, strict alphanumeric lab and problem identifiers (preventing directory traversal into lab paths), and payload bounds (`MAX_PAYLOAD_SIZE`) before dispatching.
5. Inline source bytes are staged directly inside an ephemeral `isolate --cg` box as `main.cpp`, and both compilation and per-test execution run inside `isolate` under cgroup memory, CPU, wall-time, process, and `setrlimit` limits.

Hidden test data and internal server paths are never exposed through client-facing `ResponseEvent` codes.

## Filesystem Layout

### Lab Configuration

The following diagram shows the expected filesystem layout for configuring labs, including directory hierarchy and file permission organization.

![LJS Professor Filesystem Structure](assets/LJS_prof_file_structure.png)

### Professor-Side Structure

- `Problem/` Directory
  - Contains all problems for a lab.
  - `prob_x/` Directory
    - Individual problem directory containing:
      - Problem statement
      - Example test cases (`.in` and `.ans` files)
- `Hidden_data/` Directory
  - Contains data accessible only to authorized users and the judge process.
  - Stores hidden test cases.

## Testing and Benchmarking

LJS uses **GoogleTest** for unit and integration testing, and **Google Benchmark** for concurrent stress/throughput testing:

- **Unit tests (`tests/unit/`)**: `test_procUtils`, `test_sandbox`, and `test_judge` (run via `ctest -L unit`).
- **Integration verdict tests (`tests/integration/test_sample_verdicts.cpp`)**: Connects to a running `LJS_server` and verifies exact binary `ResponseEvent` verdicts for all sample programs in `benchmark/sample_src/` (`AC`, `WA`, `TLE`, `MLE`, `SIGSEGV`, `SIGFPE`, `SIGABRT`, `CE`, `compiler_bomb`, and `fork_bomb`) (run via `ctest -L integration`).
- **Concurrent stress benchmark (`benchmark/bench_concurrent.cpp`)**: Fires `50`–`1000` concurrent `AF_UNIX` requests against `LJS_server` and reports throughput, `completed`, `busy`, and `errors` counts (build with `-DCMAKE_BUILD_TYPE=Release -DLJS_BUILD_BENCHMARKS=ON`).

## Persistence

LJS persists completed submissions using SQLite.

Each submission records the user ID, code ID, and final verdict. Source code is stored separately using its content-derived `code_id`, allowing submission records to remain independent of the user's original source-file path.

The database schema is initialized automatically when the server starts, and SQLite's busy timeout provides basic contention handling for concurrent workers.

## Build

### Requirements

- Linux
- `g++` with C++17 support
- CMake (>= 3.16)
- [IOI isolate](https://github.com/ioi/isolate)

Configure and build LJS with:

```bash
cmake -S . -B build
cmake --build build
```

This produces `build/LJS_server` (server) and `build/LJS` (client).

Delete build artifacts with:

```bash
cmake --build build --target clean
# Or remove the build directory completely:
rm -rf build
```

## Usage

Because LJS uses a client-server model, the server must be running before submitting code.

### 1. Start the Judge Server

Run the server:

```bash
./build/LJS_server
```

### 2. Run a Solution (Client)

In a separate terminal, test a solution against the public example test cases:

```bash
./build/LJS run <lab number> <problem number> <solution file.cpp>
# Example:
./build/LJS run 1 1 prob_1.cpp
```

### 3. Submit a Solution (Client)

Submit the solution for evaluation:

```bash
./build/LJS submit <lab number> <problem number> <solution file.cpp>
```

The server must remain running while submissions are processed.

## Tech Stack

- Language: C++17
- Platform: Linux
- Build: CMake
- Concurrency: [Thread-Pool](https://github.com/FRANK-FY-RI/Thread-Pool) and [MPMC Concurrent Job Queue](https://github.com/FRANK-FY-RI/Concurrent-queues)
- Networking/IPC: POSIX UNIX Domain Sockets (`AF_UNIX`)
- Process Management: `fork()`, `exec*()`, `waitpid()`, `dup2()`
- Sandboxing: [IOI isolate](https://github.com/ioi/isolate)
- Persistence: [SQLite3](https://github.com/sqlite/sqlite)

## Motivation

Academic programming labs need a judge that is lightweight enough to deploy locally while still providing process isolation, resource control, concurrent execution, and persistent submission records. LJS is designed around these requirements rather than the broader feature set of a general-purpose online judge.

## Future Vision

The long-term goal of LJS is to evolve into a fully scalable programming lab platform with features like:

- Live monitoring and analytics
- Plagiarism detection
- Integrated feedback mechanisms to aid the learning journey of students

## License

LJS is licensed under the MIT License. See [LICENSE](LICENSE) for details.

Copyright (c) 2026 Omkar Singh
