#include <cctype>
#include <cstdint>

#include "../include/transmission_protocol.hpp"
#include "../include/socket.hpp"


// Encoder
Verdict Encoder(const std::vector<std::string>& args, std::string& payload) {
    payload.clear();

    for(const auto &arg:args) {
        std::string len = std::to_string(arg.size());
        if(len.size() + 1 + arg.size() > MAX_PAYLOAD_SIZE - payload.size()) {
            payload.clear();
            return Verdict::FAILURE;
        }
        payload += len + '/' + arg;
    }
    
    return Verdict::SUCCESS;
}


// Decoder
Verdict Decoder(
        const std::string& payload,
        std::vector<std::string>& args
) {
    args.clear();

    if(payload.size() > MAX_PAYLOAD_SIZE) {
        return Verdict::FAILURE;
    }

    std::string len;
    for(size_t i = 0; i<payload.size(); i++) {
        if(std::isdigit(static_cast<unsigned char>(payload[i]))) {
            len += payload[i];
        }
        else {
            if(payload[i] != '/' || len.empty()) {
                args.clear();
                return Verdict::FAILURE;
            }
            size_t nlen = 0;
            try {
                nlen = std::stoull(len);
            } catch(...) {
                args.clear();
                return Verdict::FAILURE;
            }
            len.clear();
            if(nlen > payload.size() - (i + 1)) {
                args.clear();
                return Verdict::FAILURE;
            }
            args.emplace_back(payload.substr(i+1, nlen));
            i += nlen;
        }
    }

    if(!len.empty()) {
        args.clear();
        return Verdict::FAILURE;
    }

    return Verdict::SUCCESS;
}


// Send Protocol
Verdict sendProtocol(const int fd, const std::string& payload) {

    if(payload.size() > MAX_PAYLOAD_SIZE) return Verdict::FAILURE;

    uint32_t payload_size = static_cast<uint32_t>(payload.size());
    
    // send header 
    Verdict status = send_all(
            fd,
            &payload_size,
            sizeof(payload_size), 0
    );
    if(status != Verdict::SUCCESS) return Verdict::FAILURE;

    // send payload
    return send_all(
            fd,
            payload.data(),
            payload.size(),
            0
    );
}


// Recieve Protocol
Verdict recvProtocol(int fd, std::string& payload) {
    uint32_t payload_size = 0;

    // Read fixed-size header
    Verdict status = recv_all(
            fd,
            &payload_size,
            sizeof(payload_size), 0
    ); 
    if(status != Verdict::SUCCESS) return status;

    // Validate before allocating
    if (payload_size > MAX_PAYLOAD_SIZE) {
        return Verdict::FAILURE;
    }

    // Allocate exactly the required space
    payload.resize(payload_size);

    // Read complete payload (any failure after reading a header is a truncated/broken connection)
    if(recv_all(fd, payload.data(), payload_size, 0) != Verdict::SUCCESS) {
        payload.clear();
        return Verdict::CONNECTION_ERROR;
    }

    return Verdict::SUCCESS;
}
