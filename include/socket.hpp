#pragma once

#include <sys/types.h>
#include <sys/un.h>
#include <sys/socket.h>
#include <cstdio>
#include "verdict.hpp"

constexpr int MAXDATASIZE = 100;
constexpr int BACKLOG = 10;


// send complete message
Verdict send_all(const int fd, const void *msg, size_t n, const int flags);

// recv complete message
Verdict recv_all(const int fd, void *buffer, size_t n, const int flags);

