#ifndef __JUDGE_HPP
#define __JUDGE_HPP


#include "process_utils.hpp"
#include "response_protocol.hpp"
#include "socket.hpp"
#include "verdict.hpp"
#include <pwd.h>
#include <sys/stat.h>
#include <string>
#include "../src/database/database.hpp"
#include "../src/database/table.hpp"


struct ClientContext {
    int cfd;
    uid_t uid;
    std::string username;
};



struct LJSdatabase {
    const Database& db;
    const Table submissions;
    const Table codes;
    LJSdatabase(const Database& database, const std::string& sub, const std::string& cod) : 
        db(database),
        submissions(db, sub),
        codes(db, cod)
    {}
};



//Hashing Function
std::string hash(const std::string&);


//judge function
Verdict judge(
    int cfd,
    const std::string& binary_file,
    const std::string& binary_file_path,
    const std::string& input_file,
    const std::string& input_file_path,
    const std::string& answer_file_path
); 


//run function
Verdict runfn(int cfd, const std::string& tc_path, const std::string& source_code); 


//run command
Verdict run(
    ClientContext& client,
    const std::vector<std::string>& argv,
    const std::string& source_code
); 


//submit
Verdict submit(
    ClientContext& client,
    const std::vector<std::string>& argv,
    const std::string& source_code,
    const LJSdatabase& database
);


#endif
