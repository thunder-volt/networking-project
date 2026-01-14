#pragma once
#include <string>
#include <cstddef>
#include <cstdint>

class UdpSocket {
public:
    UdpSocket();
    ~UdpSocket();

    bool create();
    bool bind(uint16_t port);
    bool connect(const std::string& ip, uint16_t port);
    bool setNonBlocking();

    int send(const void* data, size_t len);
    int recv(void* buffer, size_t len);

    int fd() const { return sockfd; }

private:
    int sockfd;
};
