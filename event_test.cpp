#include "UdpSocket.h"
#include "EventLoop.h"
#include "Packet.h"

#include <iostream>
#include <cstring>
#include <unistd.h>
#include <unordered_map>
#include <chrono>
#include <vector>
#include <set>
#include <cmath>

using Clock = std::chrono::steady_clock;


// ======================= SERVER =======================
UdpSocket serverSocket;

#include <sys/socket.h>
#include <arpa/inet.h>

static bool sessionActive = false;
static uint32_t next_expected = 1;
static std::set<uint32_t> outOfOrder;


void resetServerSession() {
    sessionActive = false;
    next_expected = 1;
    outOfOrder.clear();
    std::cout << "[SERVER] Session reset\n";
}


// ======================= SERVER CALLBACK =======================
void onReceive(int fd) {
    char buf[1500];

    sockaddr_in client{};
    socklen_t len = sizeof(client);

    int n = recvfrom(fd, buf, sizeof(buf), 0,
                     (sockaddr*)&client, &len);
    if (n <= 0) return;

    PacketHeader h{};
    memcpy(&h, buf, sizeof(h));

    // ---- HANDSHAKE ----
    if (h.flags & FLAG_SYN) {
        std::cout << "[SERVER] SYN received seq=" << h.seq << "\n";
        resetServerSession();

        sessionActive = true;
        next_expected = h.seq + 1;

        PacketHeader synack{};
        synack.flags = FLAG_SYN_ACK;
        synack.ack = next_expected;

        sendto(fd, &synack, sizeof(synack), 0,
               (sockaddr*)&client, len);

        std::cout << "[SERVER] Sent SYN-ACK ack=" << synack.ack << "\n";
        return;
    }

    if (!sessionActive) {
        std::cout << "[SERVER] Data before handshake ignored\n";
        return;
    }

    if (h.flags & FLAG_EST) {
        std::cout << "[SERVER] Session established\n";
        return;
    }

    // ---- Normal Data ----
    if (!(h.flags & FLAG_DATA))
        return;

    uint32_t seq = h.seq;
    std::cout << "Server received seq=" << seq << "\n";

    if (seq == next_expected) {
        next_expected++;
        while (outOfOrder.count(next_expected)) {
            outOfOrder.erase(next_expected);
            next_expected++;
        }
    }
    else if (seq > next_expected) {
        outOfOrder.insert(seq);
    }

    std::cout << "ACK state: next_expected=" << next_expected
              << " outOfOrder=" << outOfOrder.size() << "\n";

    PacketHeader ack{};
    ack.flags = FLAG_ACK;
    ack.ack = next_expected - 1;
    ack.sack_bits = 0;

    for (uint32_t s : outOfOrder) {
        if (s <= next_expected) continue;
        uint32_t offset = s - next_expected - 1;
        if (offset < 32)
            ack.sack_bits |= (1u << offset);
    }

    sendto(fd, &ack, sizeof(ack), 0,
           (sockaddr*)&client, len);
}



// ======================= CLIENT =======================
int main(int argc, char* argv[]) {

    if (argc < 2) {
        std::cout << "Usage:\n./event_test server\n./event_test client\n";
        return 0;
    }

    std::string mode = argv[1];

    // ================= SERVER =================
    if (mode == "server") {
        serverSocket.create();
        serverSocket.bind(9000);
        serverSocket.setNonBlocking();

        EventLoop loop;
        loop.addSocket(serverSocket.fd(), onReceive);

        std::cout << "[SERVER] Running...\n";
        loop.run();
        return 0;
    }

    // ================= CLIENT =================
    if (mode == "client") {

        UdpSocket c;
        c.create();
        c.connect("127.0.0.1", 9000);
        c.setNonBlocking();

        auto doHandshake = [&]() {
            uint32_t startSeq = 1;

            PacketHeader syn{};
            syn.flags = FLAG_SYN;
            syn.seq = startSeq;

            c.send(&syn, sizeof(syn));
            std::cout << "[CLIENT] Sent SYN seq=" << startSeq << "\n";

            while (true) {
                char buf[1500];
                int n = c.recv(buf, sizeof(buf));
                if (n <= 0) continue;

                PacketHeader h{};
                memcpy(&h, buf, sizeof(h));

                if (h.flags & FLAG_SYN_ACK) {
                    std::cout << "[CLIENT] Received SYN-ACK ack=" << h.ack << "\n";

                    PacketHeader est{};
                    est.flags = FLAG_EST;
                    c.send(&est, sizeof(est));

                    std::cout << "[CLIENT] Session established\n";
                    return h.ack;
                }
            }
        };

        uint32_t seq = doHandshake();

        struct Pending {
            std::vector<char> data;
            Clock::time_point lastSend;
        };

        std::unordered_map<uint32_t, Pending> pending;

        double cwnd = 1.0;
        double ssthresh = 8.0;

        bool rtt_init = false;
        double srtt = 300;
        double rttvar = 50;
        double RTO = 1000;
        const double ALPHA = 0.125;
        const double BETA  = 0.25;

        auto lastAckTime = Clock::now();

        while (true) {

            // ---- SEND respecting cwnd ----
            while (pending.size() < (size_t)cwnd) {

                PacketHeader h{};
                h.seq = seq++;
                h.flags = FLAG_DATA;

                char payload[] = "reliable udp";
                std::vector<char> buffer(sizeof(h) + sizeof(payload));

                memcpy(buffer.data(), &h, sizeof(h));
                memcpy(buffer.data() + sizeof(h), payload, sizeof(payload));

                c.send(buffer.data(), buffer.size());

                std::cout << "SEND seq=" << h.seq
                          << " cwnd=" << cwnd
                          << " RTO=" << RTO << "ms\n";

                Pending p;
                p.data = buffer;
                p.lastSend = Clock::now();
                pending[h.seq] = p;
            }

            // ---- DRAIN ACKs ----
            while (true) {
                char buf[1500];
                int n = c.recv(buf, sizeof(buf));
                if (n <= 0) break;

                PacketHeader ack{};
                memcpy(&ack, buf, sizeof(ack));

                if (!(ack.flags & FLAG_ACK))
                    continue;

                uint32_t cumulative = ack.ack;

                std::vector<uint32_t> done;

                for (auto &p : pending) {
                    uint32_t s = p.first;
                    if (s <= cumulative)
                        done.push_back(s);
                }

                for (auto s : done) {
                    auto it = pending.find(s);
                    if (it != pending.end()) {

                        double rtt_ms =
                          std::chrono::duration_cast<std::chrono::milliseconds>(
                              Clock::now() - it->second.lastSend).count();

                        std::cout << "ACK seq=" << s
                                  << " RTT=" << rtt_ms << "ms\n";

                        lastAckTime = Clock::now();

                        if (!rtt_init) {
                            srtt = rtt_ms;
                            rttvar = rtt_ms / 2;
                            rtt_init = true;
                        } else {
                            rttvar = (1 - BETA)*rttvar + BETA * fabs(srtt - rtt_ms);
                            srtt = (1 - ALPHA)*srtt + ALPHA * rtt_ms;
                        }

                        RTO = srtt + 4*rttvar;
                        if (RTO < 200) RTO = 200;

                        if (cwnd < ssthresh) cwnd += 1;
                        else cwnd += 1.0 / cwnd;

                        pending.erase(it);
                    }
                }
            }

            // ---- ONLY retransmit oldest ----
            if (!pending.empty()) {
                uint32_t oldest = pending.begin()->first;
                for (auto &p : pending)
                    if (p.first < oldest)
                        oldest = p.first;

                auto &pkt = pending[oldest];

                double age =
                  std::chrono::duration_cast<std::chrono::milliseconds>(
                      Clock::now() - pkt.lastSend).count();

                if (age >= RTO) {
                    ssthresh = std::max(2.0, cwnd / 2);
                    cwnd = 1;

                    c.send(pkt.data.data(), pkt.data.size());
                    pkt.lastSend = Clock::now();

                    std::cout << "TIMEOUT -> RETRANSMIT ONLY seq="
                              << oldest
                              << " NEW cwnd=" << cwnd
                              << " ssthresh=" << ssthresh
                              << "\n";
                }
            }

            // ---- SESSION LOSS DETECTION + REHANDSHAKE ----
            double dead =
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  Clock::now() - lastAckTime).count();

            if (dead > 5000) {
                std::cout << "[CLIENT] Session lost — re-handshaking\n";

                pending.clear();
                cwnd = 1;
                ssthresh = 8;

                seq = doHandshake();
                lastAckTime = Clock::now();
            }

            usleep(10000);
        }
    }

    return 0;
}
