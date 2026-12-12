# Lab Judge System (LJS)

A lightweight programming judge built in C++17 for programming labs and coding examinations.

LJS uses a persistent client-server architecture over UNIX domain sockets. Submissions are queued and processed concurrently by a custom thread pool. Both compilation and execution take place inside IOI's `isolate` sandbox with controlled resource limits. Submission metadata and source code are persisted using SQLite.

## Features

* **Persistent Client-Server Architecture** - A long-running `LJS_server` accepts requests from lightweight CLI clients over POSIX UNIX domain sockets.
* **Concurrent Submission Handling** - A custom thread pool and thread-safe queue process multiple submissions concurrently.
* **Sandboxed Compilation and Execution** - Both compilation and execution use IOI's `isolate` sandbox with resource limits.
* **Resource Limits** - CPU time, memory, wall time, file size, and process-related resources are restricted to contain runaway or resource-intensive programs.
* **Server-Side Request Validation** - The server validates command names, argument counts, lab/problem identifiers, and source paths before dispatching requests.
* **Source File Validation** - Client credentials are obtained through `SO_PEERCRED`. Source paths are canonicalized, restricted to the client's home directory, and checked for regular-file type and ownership.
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

Security-sensitive validation is performed by the server rather than trusting the client.

1. The server obtains the connecting process credentials using `SO_PEERCRED`.
2. The client's UID is resolved to its system user and home directory.
3. The requested source path is canonicalized and verified to remain within that home directory.
4. The source is checked to be a regular file owned by the authenticated UID.
5. The server validates the command and its arguments before dispatching the request.
6. Compilation and execution are performed inside an `isolate` sandbox under configured resource limits.

This prevents clients from submitting arbitrary filesystem paths or directly using the judge to execute unauthorized programs. Hidden test data and internal judging details are not intended to be exposed through client-facing error messages.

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

## Robustness and Stress Testing

LJS includes an automated robustness suite covering:

- Resource exhaustion and compiler failures
- Malformed protocol requests and missing arguments
- Absolute and relative path traversal attempts
- Client disconnects during compilation and execution
- SIGKILL of sandboxed descendant processes
- Sandbox ID lifecycle and reuse
- Concurrent submission load with 100 simultaneous requests
- Post-test checks for leaked processes, threads, file descriptors, binaries, and sandbox state

The suite verifies verdict handling as well as process and resource cleanup after failures and adversarial workloads.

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
