#include "query/rbac/crypto.hpp"

#include <array>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <random>
#include <sstream>

namespace sp::query::rbac {
namespace {

// Minimal SHA-256 (public domain style implementation for course project).
struct Sha256 {
    uint32_t state[8]{};
    uint64_t bitlen = 0;
    uint8_t data[64]{};
    uint32_t datalen = 0;

    static uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }
    static uint32_t ch(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (~x & z); }
    static uint32_t maj(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (x & z) ^ (y & z); }
    static uint32_t sig0(uint32_t x) { return rotr(x, 7) ^ rotr(x, 18) ^ (x >> 3); }
    static uint32_t sig1(uint32_t x) { return rotr(x, 17) ^ rotr(x, 19) ^ (x >> 10); }
    static uint32_t ep0(uint32_t x) { return rotr(x, 2) ^ rotr(x, 13) ^ rotr(x, 22); }
    static uint32_t ep1(uint32_t x) { return rotr(x, 6) ^ rotr(x, 11) ^ rotr(x, 25); }

    Sha256() {
        state[0] = 0x6a09e667;
        state[1] = 0xbb67ae85;
        state[2] = 0x3c6ef372;
        state[3] = 0xa54ff53a;
        state[4] = 0x510e527f;
        state[5] = 0x9b05688c;
        state[6] = 0x1f83d9ab;
        state[7] = 0x5be0cd19;
    }

    void transform() {
        static const uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4,
            0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe,
            0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f,
            0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
            0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc,
            0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
            0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116,
            0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
            0xc67178f2};
        uint32_t m[64];
        for (int i = 0; i < 16; ++i) {
            m[i] = (data[i * 4] << 24) | (data[i * 4 + 1] << 16) | (data[i * 4 + 2] << 8) |
                   data[i * 4 + 3];
        }
        for (int i = 16; i < 64; ++i) m[i] = sig1(m[i - 2]) + m[i - 7] + sig0(m[i - 15]) + m[i - 16];
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t t1 = h + ep1(e) + ch(e, f, g) + k[i] + m[i];
            uint32_t t2 = ep0(a) + maj(a, b, c);
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
        state[5] += f;
        state[6] += g;
        state[7] += h;
    }

    void update(const uint8_t* chunk, std::size_t len) {
        for (std::size_t i = 0; i < len; ++i) {
            data[datalen++] = chunk[i];
            if (datalen == 64) {
                transform();
                bitlen += 512;
                datalen = 0;
            }
        }
    }

    void finalize(uint8_t hash[32]) {
        bitlen += datalen * 8;
        data[datalen++] = 0x80;
        if (datalen > 56) {
            while (datalen < 64) data[datalen++] = 0;
            transform();
            datalen = 0;
        }
        while (datalen < 56) data[datalen++] = 0;
        for (int i = 7; i >= 0; --i) data[63 - (7 - i)] = static_cast<uint8_t>((bitlen >> (i * 8)) & 0xff);
        transform();
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 8; ++j) {
                hash[i + j * 4] = static_cast<uint8_t>((state[j] >> (24 - i * 8)) & 0xff);
            }
        }
    }
};

std::array<uint8_t, 32> sha256_raw(const std::string& data) {
    Sha256 ctx;
    ctx.update(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    std::array<uint8_t, 32> hash{};
    ctx.finalize(hash.data());
    return hash;
}

}  // namespace

std::string random_salt(std::size_t bytes) {
    static std::mt19937_64 rng(static_cast<uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    std::ostringstream os;
    for (std::size_t i = 0; i < bytes; ++i) {
        os << std::hex << std::setw(2) << std::setfill('0') << (rng() & 0xff);
    }
    return os.str();
}

std::string sha256_hex(const std::string& data) {
    const auto hash = sha256_raw(data);
    std::ostringstream os;
    for (uint8_t b : hash) os << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(b);
    return os.str();
}

std::string hash_password(const std::string& password, const std::string& salt) {
    return sha256_hex(salt + ":" + password);
}

bool verify_password(const std::string& password, const std::string& salt,
                     const std::string& stored_hash) {
    return hash_password(password, salt) == stored_hash;
}

std::string hmac_sha256(const std::string& key, const std::string& message) {
    std::string k = key;
    if (k.size() > 64) {
        const auto h = sha256_raw(k);
        k.assign(reinterpret_cast<const char*>(h.data()), h.size());
    }
    while (k.size() < 64) k.push_back('\0');
    std::string ipad(64, static_cast<char>(0x36)), opad(64, static_cast<char>(0x5c));
    for (int i = 0; i < 64; ++i) {
        ipad[static_cast<std::size_t>(i)] =
            static_cast<char>(ipad[static_cast<std::size_t>(i)] ^ k[static_cast<std::size_t>(i)]);
        opad[static_cast<std::size_t>(i)] =
            static_cast<char>(opad[static_cast<std::size_t>(i)] ^ k[static_cast<std::size_t>(i)]);
    }
    const auto inner = sha256_raw(ipad + message);
    const std::string inner_str(reinterpret_cast<const char*>(inner.data()), inner.size());
    const auto outer = sha256_raw(opad + inner_str);
    return std::string(reinterpret_cast<const char*>(outer.data()), outer.size());
}

std::string base64url_encode(const std::vector<uint8_t>& data) {
    static const char* tbl =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, valb = -6;
    for (uint8_t c : data) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(tbl[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back(tbl[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    for (char& ch : out) {
        if (ch == '+') ch = '-';
        else if (ch == '/') ch = '_';
    }
    while (!out.empty() && out.back() == '=') out.pop_back();
    return out;
}

std::vector<uint8_t> base64url_decode(const std::string& in) {
    std::string s = in;
    for (char& ch : s) {
        if (ch == '-') ch = '+';
        else if (ch == '_') ch = '/';
    }
    while (s.size() % 4) s.push_back('=');
    static const int T[256] = {
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 62,
        -1, -1, -1, 63, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, -1, -1, -1, -1, -1, -1, -1, 0,  1,
        2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
        25, -1, -1, -1, -1, -1, -1, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41,
        42, 43, 44, 45, 46, 47, 48, 49, 50, 51, -1, -1, -1, -1, -1};
    std::vector<uint8_t> out;
    int val = 0, valb = -8;
    for (unsigned char c : s) {
        if (T[c] == -1) break;
        val = (val << 6) + T[c];
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<uint8_t>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return out;
}

}  // namespace sp::query::rbac
