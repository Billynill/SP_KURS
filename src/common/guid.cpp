#include "common/guid.hpp"

#include <array>
#include <random>
#include <sstream>
#include <iomanip>

namespace sp::common {

std::string generate_uuid_v4() {
    static thread_local std::mt19937_64 rng{std::random_device{}()};
    std::uniform_int_distribution<uint64_t> dist;

    const uint64_t a = dist(rng);
    const uint64_t b = dist(rng);

    // Set version 4 and variant bits per RFC 4122.
    uint8_t bytes[16];
    for (int i = 0; i < 8; ++i) {
        bytes[i] = static_cast<uint8_t>((a >> (i * 8)) & 0xFF);
        bytes[8 + i] = static_cast<uint8_t>((b >> (i * 8)) & 0xFF);
    }
    bytes[6] = static_cast<uint8_t>((bytes[6] & 0x0F) | 0x40);
    bytes[8] = static_cast<uint8_t>((bytes[8] & 0x3F) | 0x80);

    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) {
            oss << '-';
        }
        oss << std::setw(2) << static_cast<int>(bytes[i]);
    }
    return oss.str();
}

}  // namespace sp::common
