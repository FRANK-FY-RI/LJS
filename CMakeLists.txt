cmake_minimum_required(VERSION 3.16)
project(LJS LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

# SQLite3 static library
add_library(sqlite3 STATIC
    third_party/sqlite3/sqlite3.c
)
target_include_directories(sqlite3 PUBLIC third_party/sqlite3)

# Server executable
add_executable(LJS_server
    src/LJS_server.cpp
    src/socket.cpp
    src/transmission_protocol.cpp
    src/isolate_utils.cpp
    src/process_utils.cpp
    src/judge.cpp
    src/database/database.cpp
    src/database/table.cpp
)
target_include_directories(LJS_server PRIVATE include)
target_compile_options(LJS_server PRIVATE -Wall -Wextra)
target_link_libraries(LJS_server PRIVATE sqlite3 Threads::Threads ${CMAKE_DL_LIBS})

# Client executable
add_executable(LJS
    src/LJS_client.cpp
    src/socket.cpp
    src/transmission_protocol.cpp
)
target_include_directories(LJS PRIVATE include)
target_compile_options(LJS PRIVATE -Wall -Wextra)

# Unit tests
enable_testing()
find_package(GTest REQUIRED)

add_executable(test_procUtils
    tests/unit/test_procUtils.cpp
    src/process_utils.cpp
)
target_include_directories(test_procUtils PRIVATE include)
target_compile_options(test_procUtils PRIVATE -Wall -Wextra)
target_link_libraries(test_procUtils PRIVATE GTest::gtest_main Threads::Threads)
add_test(NAME test_procUtils COMMAND test_procUtils)

add_executable(test_sandbox
    tests/unit/test_sandbox.cpp
    src/isolate_utils.cpp
    src/process_utils.cpp
)
target_include_directories(test_sandbox PRIVATE include)
target_compile_options(test_sandbox PRIVATE -Wall -Wextra)
target_link_libraries(test_sandbox PRIVATE GTest::gtest_main Threads::Threads)
add_test(NAME test_sandbox COMMAND test_sandbox)

add_executable(test_judge
    tests/unit/test_judge.cpp
    src/judge.cpp
    src/socket.cpp
    src/transmission_protocol.cpp
    src/isolate_utils.cpp
    src/process_utils.cpp
    src/database/database.cpp
    src/database/table.cpp
)
target_include_directories(test_judge PRIVATE include)
target_compile_options(test_judge PRIVATE -Wall -Wextra)
target_link_libraries(test_judge PRIVATE sqlite3 GTest::gtest_main Threads::Threads ${CMAKE_DL_LIBS})
add_test(NAME test_judge COMMAND test_judge)

set_tests_properties(test_procUtils test_sandbox test_judge PROPERTIES LABELS "unit")
