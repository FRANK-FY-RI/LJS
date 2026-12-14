#include <cerrno>
#include <string.h>

#include "../include/socket.hpp"
#include "../include/transmission_protocol.hpp"

// send all
Verdict send_all(
    const int fd,
    const void *msg,
    size_t n,
    const int flags
)
{
    const char* ptr = static_cast<const char*>(msg);

    while(n > 0) {
        ssize_t sent = send(fd, ptr, n, flags);

        if(sent == -1 && errno == EINTR) continue;
        if(sent <= 0) return Verdict::FAILURE;

        ptr += sent;
        n -= static_cast<size_t>(sent);
    }

    return Verdict::SUCCESS;
}


// recv all
Verdict recv_all(
    const int fd,
    void *buffer,
    size_t n,
    const int flags
)
{
    char* ptr = static_cast<char*>(buffer);

    while(n > 0) {
        ssize_t received = recv(fd, ptr, n, flags);

        if(received == -1 && errno == EINTR) continue;
        else if(received < 0) return Verdict::CONNECTION_ERROR;
        else if(received == 0) {
            return (ptr == static_cast<char*>(buffer))
                ? Verdict::FAILURE
                : Verdict::CONNECTION_ERROR;
        }

        ptr += received;
        n -= static_cast<size_t>(received);
    }

    return Verdict::SUCCESS;
}


// send to client
Verdict send_client(int cfd, const std::string& msg) {
    if(sendProtocol(cfd, msg) != Verdict::SUCCESS) {
        perror("server: send");
        return Verdict::CONNECTION_ERROR;
    }
    return Verdict::SUCCESS;
}
