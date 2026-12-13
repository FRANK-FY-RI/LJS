#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "verdict.hpp"

constexpr size_t MAX_PAYLOAD_SIZE = 102400;

/*
Encoder

Input: List of strings
Output: Payload
*/
Verdict Encoder(const std::vector<std::string>&, std::string&);


/*
Decoder

Input: Payload
Output: List of strings
*/
Verdict Decoder(const std::string&, std::vector<std::string>&);


/*
Protocol
*/

// Send Protocol
Verdict sendProtocol(const int fd, const std::string&);

// Recieve Protocol
Verdict recvProtocol(const int fd, std::string&);
