#include "UdpSocket.h"
#include <iostream>
#include <cstring>
#include <unistd.h>

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cout << "Usage:\n";
        std::cout << "./udp_test server\n";
        std::cout << "./udp_test client\n";
        return 0;
    }

    std::string mode = argv[1];

    if (mode == "server") {
        UdpSocket s;
        s.create();
        s.bind(9000);

        char buf[1024];

        while (true) {
            int n = s.recv(buf, sizeof(buf));
            if (n > 0) {
                buf[n] = '\0';
                std::cout << "Server received: " << buf << std::endl;
            }
        }
    }

    else if (mode == "client") {
        UdpSocket c;
        c.create();
        c.connect("127.0.0.1", 9000);

        std::string msg = "hello from client";

        while (true) {
            c.send(msg.c_str(), msg.size());
            std::cout << "Client sent message\n";
            sleep(1);
        }
    }

    return 0;
}
