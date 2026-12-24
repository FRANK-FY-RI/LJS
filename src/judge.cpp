#include "../include/judge.hpp"
#include "../include/isolate_utils.hpp"
#include "../include/response_protocol.hpp"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

namespace {

Verdict send_verdict_event(int cfd, int32_t test_index, Verdict status) {
    switch (status) {
        case Verdict::AC:
            return send_event(cfd, ResponseCode::AC, test_index, 0, EVENT_FLAG_TEST_CASE);
        case Verdict::WA:
            return send_event(cfd, ResponseCode::WA, test_index, 0, EVENT_FLAG_TEST_CASE);
        case Verdict::TLE:
            return send_event(cfd, ResponseCode::TLE, test_index, 0, EVENT_FLAG_TEST_CASE);
        case Verdict::MLE:
            return send_event(cfd, ResponseCode::MLE, test_index, 0, EVENT_FLAG_TEST_CASE);
        case Verdict::CHILD_PROCESS_ERROR:
            return send_event(cfd, ResponseCode::CHILD_PROCESS_ERROR, test_index, 0, EVENT_FLAG_TEST_CASE);
        case Verdict::PROCESS_ERROR:
            return send_event(cfd, ResponseCode::PROCESS_ERROR, test_index, 0, EVENT_FLAG_TEST_CASE);
        case Verdict::RUNTIME_ERROR: {
            if (exitsig.empty()) {
                return send_event(cfd, ResponseCode::RUNTIME_ERROR, test_index, 0, EVENT_FLAG_TEST_CASE);
            }
            try {
                const int code = std::stoi(exitsig);
                if (code < 0) {
                    return send_event(
                        cfd,
                        ResponseCode::RUNTIME_ERROR,
                        test_index,
                        static_cast<int32_t>(-code),
                        EVENT_FLAG_TEST_CASE | EVENT_FLAG_RE_EXIT_CODE
                    );
                }
                return send_event(
                    cfd,
                    ResponseCode::RUNTIME_ERROR,
                    test_index,
                    static_cast<int32_t>(code),
                    EVENT_FLAG_TEST_CASE | EVENT_FLAG_RE_SIGNAL
                );
            } catch (...) {
                return send_event(cfd, ResponseCode::RUNTIME_ERROR, test_index, 0, EVENT_FLAG_TEST_CASE);
            }
        }
        default:
            return send_event(cfd, ResponseCode::UNKNOWN_ERROR, test_index, 0, EVENT_FLAG_TEST_CASE);
    }
}

bool persist_source_file(
    const std::string& code_id,
    const std::string& source_code,
    const std::filesystem::path& dest_path
) {
    namespace fs = std::filesystem;
    static std::atomic<uint64_t> tmp_seq{0};

    try {
        fs::create_directories(dest_path.parent_path());

        std::error_code ec;
        if (fs::is_regular_file(dest_path, ec) && !ec) {
            return true;
        }

        const uint64_t seq = tmp_seq.fetch_add(1, std::memory_order_relaxed);
        const fs::path tmp_path = dest_path.string() + ".tmp." +
            std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) +
            "." + std::to_string(seq);

        {
            std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
            if (!out) {
                std::cerr << "[storage] unable to open temp file for code_id=" << code_id << '\n';
                return false;
            }
            out.write(source_code.data(), static_cast<std::streamsize>(source_code.size()));
            out.flush();
            if (!out) {
                std::cerr << "[storage] write failed for code_id=" << code_id << '\n';
                out.close();
                fs::remove(tmp_path, ec);
                return false;
            }
        }

        fs::rename(tmp_path, dest_path);
        return true;
    } catch (const fs::filesystem_error& e) {
        std::cerr << "[storage] filesystem error for code_id=" << code_id
                  << ": " << e.what() << '\n';
        return false;
    }
}

} // namespace



//Hashing Function
std::string hash(const std::string& source_code) {
    constexpr uint64_t B1 = 131;
    constexpr uint64_t B2 = 137;

    uint64_t h1 = 0;
    uint64_t h2 = 0;

    for (const unsigned char c : source_code) {
        h1 = h1 * B1 + c;
        h2 = h2 * B2 + c;
    }
    
    std::string HASH = std::to_string(h1) + std::to_string(h2);
    return HASH;
}


//judge function
Verdict judge(
    int cfd,
    const std::string& binary_file,
    const std::string& binary_file_path,
    const std::string& input_file,
    const std::string& input_file_path,
    const std::string& answer_file_path
) { 
    
    //Initialize the sandbox
    Isolate sandbox;
    Verdict isolate_init_status = sandbox.isolate_init();
    if(isolate_init_status != Verdict::SUCCESS) {
        send_event(cfd, ResponseCode::SANDBOX_INIT_ERROR);
        return Verdict::PROCESS_ERROR;
    }

    //Populate the sandbox
    //copy the binary into the sandbox 
    if(sandbox.isolate_populate({
        binary_file_path,
        input_file_path
    }) != Verdict::SUCCESS) {
        send_event(cfd, ResponseCode::SANDBOX_COPY_ERROR, 1); 
        return Verdict::PROCESS_ERROR;
    }
 
    //run
    auto isolate_run_status = sandbox.isolate_run(binary_file, input_file);
    if(isolate_run_status == Verdict::CHILD_PROCESS_ERROR) {
        send_event(cfd, ResponseCode::SANDBOX_RUN_ERROR);
        return isolate_run_status;
    }  

    //check the metadata verdict
    std::string metadata_file = sandbox.box_id + (std::string)".meta";
    std::string metadata_file_path = temp_dir + metadata_file;
    auto metadata_status = sandbox.metadata_verdict(metadata_file_path);
    rm(metadata_file_path);
    if(metadata_status == Verdict::PROCESS_ERROR) {
        send_event(cfd, ResponseCode::METADATA_ERROR);
        return Verdict::PROCESS_ERROR;
    }
    if(metadata_status != Verdict::SUCCESS) return metadata_status;


    //check the output and answer  
    const std::string output_file = (std::string)"out" + sandbox.box_id + ".txt";
    const std::string output_file_path = sandbox.box_path + output_file; 
    auto diff_status = diff(answer_file_path, output_file_path);  
    if(diff_status == Verdict::PROCESS_ERROR) {
        send_event(cfd, ResponseCode::DIFF_ERROR);
        return Verdict::PROCESS_ERROR;
    } 
    else if(diff_status == Verdict::SUCCESS) return Verdict::AC;
    return Verdict::WA;
}



//run function
Verdict runfn(int cfd, const std::string& tc_path, const std::string& source_code) {
    
    //compile
    Isolate sandbox;
    const auto isolate_init_status = sandbox.isolate_init();
    if(isolate_init_status != Verdict::SUCCESS) {
        send_event(cfd, ResponseCode::SANDBOX_INIT_ERROR);
        return Verdict::PROCESS_ERROR;
    }

    //Populate the sandbox
    // Write source code directly into the sandbox and compile it from its sandbox path.
    const std::string sandbox_source_code = "main.cpp";
    {
        std::ofstream src_out(sandbox.box_path + sandbox_source_code, std::ios::binary);
        if(!src_out) {
            send_event(cfd, ResponseCode::PROCESS_ERROR);
            return Verdict::PROCESS_ERROR;
        }
        src_out.write(source_code.data(), static_cast<std::streamsize>(source_code.size()));
        if(!src_out) {
            send_event(cfd, ResponseCode::PROCESS_ERROR);
            return Verdict::PROCESS_ERROR;
        }
    }

    //run the compiler
    auto compile_status = sandbox.isolate_compile(sandbox_source_code);

    if(compile_status.status == Verdict::CHILD_PROCESS_ERROR) {
        send_event(cfd, ResponseCode::SANDBOX_COMPILE_ERROR);
        return Verdict::CHILD_PROCESS_ERROR;
    } 
    else if(compile_status.status == Verdict::TLE) {
        send_event(cfd, ResponseCode::COMPILATION_TLE);
        return Verdict::TLE;
    }
    else if(compile_status.status != Verdict::SUCCESS) {
        send_event(cfd, ResponseCode::COMPILATION_ERROR);
        return compile_status.status;
    }       

    //copy the binary into temporary dir
    if(copy_file(compile_status.binary_path, temp_dir) != Verdict::SUCCESS) {
        send_event(cfd, ResponseCode::PROCESS_ERROR);
        return Verdict::PROCESS_ERROR;
    }
    compile_status.binary_path = temp_dir + compile_status.binary;
    
    int i = 1;
    int ac = 0;
    Verdict final_verdict = Verdict::AC;
    while(true) {
        std::string input_file = std::to_string(i) + ".in";
        std::string input_file_path = tc_path + input_file;
        std::string answer_file = std::to_string(i) + ".ans";
        std::string answer_file_path = tc_path + answer_file;
        
        //Check if file exists
        bool file_exists = false;
        if(access(input_file_path.c_str(), F_OK) == 0 ) file_exists = true;
        if(!file_exists) {
            if ((i - 1) == 0) {
                final_verdict = Verdict::PROCESS_ERROR;
                send_event(cfd, ResponseCode::NO_TEST_CASES);
            }
            else {
                send_event(cfd, ResponseCode::FINAL_SUMMARY, ac, i - 1);
            }

            rm(compile_status.binary_path);
            return final_verdict; 
        }
        if(access(answer_file_path.c_str(), F_OK) != 0) {
            if(send_event(cfd, ResponseCode::MISSING_ANSWER_FILE, i) == Verdict::CONNECTION_ERROR) {
                rm(compile_status.binary_path);
                return Verdict::CONNECTION_ERROR;
            }
            i++;
            continue;
        }
        
        auto status = judge(
            cfd,
            compile_status.binary,
            compile_status.binary_path,
            input_file,
            input_file_path,
            answer_file_path
        );
         
        if(send_verdict_event(cfd, i, status) == Verdict::CONNECTION_ERROR) {
            rm(compile_status.binary_path);
            return Verdict::PROCESS_ERROR;
        }
        if(status == Verdict::AC) ac++;
        else if(final_verdict == Verdict::AC) final_verdict = status; 
        i++; 
    } 
    return Verdict::SUCCESS;
}


//run command
Verdict run(ClientContext& client, const std::vector<std::string>& argv, const std::string& source_code) {
    std::string lab = (std::string)"Lab" + argv[1];
    std::string prob = (std::string)"prob_" + argv[2]; 
    std::string tc_path = prob_dir + lab + (std::string)"/Problem/" + prob + (std::string)"/"; 
    return runfn(client.cfd, tc_path, source_code);
}


//submit
Verdict submit(ClientContext& client, const std::vector<std::string>& argv, const std::string& source_code, const LJSdatabase& database) {
    std::string lab = (std::string)"Lab" + argv[1];
    std::string prob = (std::string)"prob_" + argv[2]; 
    std::string tc_ex_path = prob_dir + lab + (std::string)"/Problem/" + prob + (std::string)"/";
    std::string tc_path = prob_dir + lab + (std::string)"/Hidden/" + prob + (std::string)"/"; 
    //first check if ex_tc passes
    Verdict verdict = runfn(client.cfd, tc_ex_path, source_code);
    if(verdict == Verdict::AC) verdict = runfn(client.cfd, tc_path, source_code);

    const std::string code_id = hash(source_code);

    namespace fs = std::filesystem;
    const std::string code_storage_path = persistent_code_dir + code_id + ".cpp";
    const fs::path destination_fs(code_storage_path);

    if (!persist_source_file(code_id, source_code, destination_fs)) {
        send_event(client.cfd, ResponseCode::PERSISTENCE_ERROR);
        return Verdict::PROCESS_ERROR;
    }

    const int db_rc = database.db.run_transaction([&]() -> int {
        if (database.codes.insert_row({
                {"code_id", code_id},
                {"code", code_storage_path}
            }, /*ignore_conflicts=*/true) != 0) {
            std::cerr << "[db] failed to insert code_id=" << code_id
                      << ": " << sqlite3_errmsg(database.db.handle()) << '\n';
            return 1;
        }
        if (database.submissions.insert_row({
                {"user_id", client.username},
                {"code_id", code_id},
                {"verdict", verdict_to_string(verdict)}
            }) != 0) {
            std::cerr << "[db] failed to insert submission for user=" << client.username
                      << " code_id=" << code_id
                      << ": " << sqlite3_errmsg(database.db.handle()) << '\n';
            return 1;
        }
        return 0;
    });

    if (db_rc != 0) {
        send_event(client.cfd, ResponseCode::PERSISTENCE_ERROR);
        return Verdict::PROCESS_ERROR;
    }

    return verdict;
}
