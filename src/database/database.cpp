#include "database.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

//Constructor
Database::Database(const std::string& database_name) {
    if(sqlite3_open(database_name.c_str(), &db) != SQLITE_OK) {
        const std::string err = db ? sqlite3_errmsg(db) : "out of memory";
        if(db) {
            sqlite3_close(db);
            db = nullptr;
        }
        throw std::runtime_error(
            "Unable to connect to database " +
            database_name + ": " + err
        );
    }

    if(sqlite3_busy_timeout(db, 5000) != SQLITE_OK) {
        sqlite3_close(db);
        db = nullptr;
        throw std::runtime_error("Unable to set SQLite busy timeout");
    }

    // Enable WAL mode for safe concurrent reads/writes and durable commits.
    sqlite3_exec(db, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
    sqlite3_exec(db, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);
}

//Destructor
Database::~Database() {
    if(db) sqlite3_close(db);
}

//Get Handle
sqlite3* Database::handle() const {
    return db;
}

int Database::schema_init(const std::string& file_path) const {
    std::lock_guard<std::mutex> lock(mtx);
    std::ifstream file(file_path); 
    if(!file) return 1;
    std::stringstream buffer;
    buffer << file.rdbuf();
    if(sqlite3_exec(db, buffer.str().c_str(), nullptr, nullptr, nullptr) != SQLITE_OK) return 1;
    return 0;
}

int Database::run_transaction(const std::function<int()>& fn) const {
    std::lock_guard<std::mutex> lock(mtx);
    if(sqlite3_exec(db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        std::cerr << "[db] BEGIN IMMEDIATE failed: " << sqlite3_errmsg(db) << '\n';
        return 1;
    }

    int rc = 1;
    try {
        rc = fn();
    } catch (const std::exception& e) {
        std::cerr << "[db] transaction exception: " << e.what() << '\n';
        rc = 1;
    } catch (...) {
        std::cerr << "[db] transaction unknown exception\n";
        rc = 1;
    }

    if(rc != 0) {
        sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
        return 1;
    }

    if(sqlite3_exec(db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        std::cerr << "[db] COMMIT failed: " << sqlite3_errmsg(db) << '\n';
        sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
        return 1;
    }
    return 0;
}
