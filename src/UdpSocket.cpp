#include "UdpSocket.h"
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <iostream>

UdpSocket::UdpSocket()
    : sockfd(-1)
{
}

UdpSocket::~UdpSocket() {
    if (sockfd != -1) {
        close(sockfd);
    }
}

bool UdpSocket::create() {
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd < 0) {
        perror("socket");
        return false;
    }
    return true;
}

bool UdpSocket::bind(uint16_t port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (::bind(sockfd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind");
        return false;
    }
    return true;
}

bool UdpSocket::connect(const std::string& ip, uint16_t port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) <= 0) {
        perror("inet_pton");
        return false;
    }

    if (::connect(sockfd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("connect");
        return false;
    }
    return true;
}

bool UdpSocket::setNonBlocking() {
    int flags = fcntl(sockfd, F_GETFL, 0);
    if (flags == -1) return false;

    if (fcntl(sockfd, F_SETFL, flags | O_NONBLOCK) == -1) {
        perror("fcntl");
        return false;
    }
    return true;
}

int UdpSocket::send(const void* data, size_t len) {
    int sent = ::send(sockfd, data, len, 0);
    if (sent < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return 0; // non-blocking and not ready yet
        perror("send");
    }
    return sent;
}

int UdpSocket::recv(void* buffer, size_t len) {
    int recvd = ::recv(sockfd, buffer, len, 0);
    if (recvd < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return 0;
        perror("recv");
    }
    return recvd;
}
