#include <sys/socket.h>
#include <sys/un.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <iostream>
#include <vector>
#include "../include/config.hpp"
#include "../include/transmission_protocol.hpp"
#include "../include/request_validator.hpp"

int main(int argc, char *argv[]) {
    if(argc == 1) {
        std::cout<<"Incorrect number of arguments. Expected: LJS <run|submit> <lab> <problem> <source>\n";

        return 0;
    }

    std::vector<std::string> args(argv + 1, argv + argc);

    auto request_error = validate_request(args);
    if(request_error) {
        std::cout << *request_error;
        return (args.size() == 1 && args[0] == "--help") ? 0 : 1;
    }

    std::error_code ec;
    const std::filesystem::path source_path(argv[4]);
    if(!std::filesystem::is_regular_file(source_path, ec) || ec) {
        std::cerr<<"Invalid source file: "<<argv[4]<<"\n";
        return 1;
    }

    std::ifstream source_file(source_path, std::ios::binary);
    if(!source_file) {
        std::cerr<<"Unable to open source file: "<<argv[4]<<"\n";
        return 1;
    }
    std::ostringstream source_buffer;
    source_buffer << source_file.rdbuf();
    std::string source_code = source_buffer.str();
    if(source_code.empty()) {
        std::cerr<<"Source file is empty\n";
        return 1;
    }

    std::vector<std::string> request;
    request.emplace_back(argv[1]);
    request.emplace_back(argv[2]);
    request.emplace_back(argv[3]);
    request.emplace_back(std::move(source_code));

    std::string payload;
    if(Encoder(request, payload) != Verdict::SUCCESS) {
        std::cerr<<"Failed to encode request (source file may exceed maximum payload size)\n";
        return 1;
    }

    int sfd;
    if((sfd = socket(AF_UNIX, SOCK_STREAM, 0)) == -1) {
        perror("socket");
        return 1;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SV_SOCK_ADDR, sizeof(addr.sun_path)-1);

    if(connect(
        sfd, reinterpret_cast<sockaddr*>(&addr),
        sizeof(addr))==-1)
    {
        perror("connect");
        return 1;
    }

    std::cout<<"connection established\n";

    if(sendProtocol(sfd, payload) != Verdict::SUCCESS) {
        perror("send");
        close(sfd);
        return 1;
    }

    shutdown(sfd, SHUT_WR);

    //print the verdict from the judge
    std::string resp;
    Verdict recv_status;
    while((recv_status = recvProtocol(sfd, resp)) == Verdict::SUCCESS) {
        std::cout << resp << std::flush;
    }
    if(recv_status != Verdict::FAILURE) {
        perror("recv");
    }
    close(sfd);
    return 0;
}
