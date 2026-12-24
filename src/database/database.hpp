#ifndef __DATABASE_HPP
#define __DATABASE_HPP


#include "../../third_party/sqlite3/sqlite3.h"
#include <functional>
#include <mutex>
#include <string>

class Database{
    sqlite3 *db = nullptr;
    mutable std::mutex mtx;
public:
    //Constructor creates a new database or connects to an existing one if already exists
    Database(const std::string& database_name); 

    //For simplicity, delete copy and move constructors
    Database(const Database&)=delete;
    Database(Database&&)=delete;

    //Also delete copy and move assignment operators for now
    Database& operator=(const Database&)=delete;
    Database& operator=(Database&&)=delete;

    //Destructor
    ~Database(); 

    //Get Handle
    sqlite3* handle() const;

    /*
    Initialize Schema
    Takes schema file(.sql) path and initializes the schema
    Returns 0 on success and 1 otherwise
    */
    int schema_init(const std::string& file_path) const;

    /*
    Execute a series of operations atomically inside a serialized SQLite transaction.
    Returns 0 on commit success and 1 on failure (automatically rolled back).
    */
    int run_transaction(const std::function<int()>& fn) const;
};

#endif
