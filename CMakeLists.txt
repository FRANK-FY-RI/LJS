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
)
target_include_directories(LJS PRIVATE include)
target_compile_options(LJS PRIVATE -Wall -Wextra)
