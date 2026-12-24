#include "table.hpp"
#include "../../third_party/sqlite3/sqlite3.h"
#include <stdexcept>
#include <iostream>
#include <stdexcept>

//Constructor
Table::Table(const Database& database_name, const std::string& tname) : db(database_name), table_name(tname) {  
    sqlite3_stmt *sql = nullptr;
    const std::string stmt = "PRAGMA table_info(" + table_name + ")";
    if(sqlite3_prepare_v2(db.handle(), stmt.c_str(), -1, &sql, nullptr) != SQLITE_OK) {
        const std::string errmsg = sqlite3_errmsg(db.handle());
        throw std::runtime_error(
                "Unable to inspect table " + 
                table_name + ": " + errmsg
        );
    }
    while(sqlite3_step(sql) == SQLITE_ROW) {
        column_size++;
    }
    sqlite3_finalize(sql);
}

void Table::display_table() const {
    const std::string stmt = "SELECT * FROM " + table_name;
    sqlite3_stmt *sql = nullptr;
    if(sqlite3_prepare_v2(db.handle(), stmt.c_str(), -1, &sql, nullptr) != SQLITE_OK) {
        const std::string errmsg = sqlite3_errmsg(db.handle());
        throw std::runtime_error(
                "Unable to prepare SELECT statement on table " + 
                table_name + ": " + errmsg
        );
    }
    int records = 0;
    while(sqlite3_step(sql) == SQLITE_ROW) {
        records++;
        for(size_t i = 0; i<column_size; i++) {
            if(i) std::cout<<" | ";
            const unsigned char *text = sqlite3_column_text(sql, i);
            if(text) std::cout<<text;
            else std::cout<<"NULL";
        }
        std::cout<<'\n';
    }
    sqlite3_finalize(sql);
    std::cout<<"Total No.of records: "<<records<<'\n';
}

int Table::insert_row(
    const std::vector<std::pair<std::string, std::string>>& values,
    bool ignore_conflicts
) const {

    if(values.empty()) return 1;

    std::string stmt = ignore_conflicts
        ? ("INSERT OR IGNORE INTO " + table_name + " (")
        : ("INSERT INTO " + table_name + " (");
    // Column names
    for (size_t i = 0; i < values.size(); ++i) {
        if (i) stmt += ", ";
        stmt += values[i].first;
    }

    stmt += ") VALUES (";
    // Placeholders
    for (size_t i = 0; i < values.size(); ++i) {
        if (i) stmt += ", ";
        stmt += "?";
    }
    stmt += ")";

    //prepare INSERT
    sqlite3_stmt *sql = nullptr;
    if(sqlite3_prepare_v2(
                db.handle(), 
                stmt.c_str(), 
                -1, 
                &sql, 
                nullptr
                ) != SQLITE_OK)
    {
        return 1; 
    }

    //Bind all values
    for(size_t i = 0; i<values.size(); i++) {
        if(sqlite3_bind_text(
                    sql,
                    static_cast<int>(i + 1),
                    values[i].second.data(),
                    static_cast<int>(values[i].second.size()),
                    SQLITE_TRANSIENT
                    ) != SQLITE_OK)
        {
            sqlite3_finalize(sql);
            return 1; 
        }
    }

    //Execute
    if(sqlite3_step(sql) != SQLITE_DONE) {
        sqlite3_finalize(sql);
        return 1;
    }
    sqlite3_finalize(sql);
    return 0;
}
