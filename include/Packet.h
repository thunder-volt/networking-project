#pragma once
#include <cstdint>

struct PacketHeader {
    uint32_t seq;
    uint32_t ack;
    uint32_t sack_bits;
    uint8_t flags;
};

// Existing
constexpr uint8_t FLAG_DATA    = 1;
constexpr uint8_t FLAG_ACK     = 2;

// New handshake flags
constexpr uint8_t FLAG_SYN     = 4;
constexpr uint8_t FLAG_SYN_ACK = 8;
constexpr uint8_t FLAG_EST     = 16;
