#include "net/socket.hpp"

#include <array>
#include <optional>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")
using socket_len_t = int;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_len_t = socklen_t;
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
using SOCKET = int;
#endif

#include <cstring>

namespace sp::net {

namespace {

#ifdef _WIN32
bool g_wsa_started = false;
#endif

void close_fd(int fd) {
#ifdef _WIN32
    closesocket(fd);
#else
    close(fd);
#endif
}

}  // namespace

bool init_network() {
#ifdef _WIN32
    if (g_wsa_started) {
        return true;
    }
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return false;
    }
    g_wsa_started = true;
#endif
    return true;
}

void shutdown_network() {
#ifdef _WIN32
    if (g_wsa_started) {
        WSACleanup();
        g_wsa_started = false;
    }
#endif
}

bool send_all(int fd, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
#ifdef _WIN32
        const int n = ::send(fd, data + sent, static_cast<int>(len - sent), 0);
#else
        const ssize_t n = ::send(fd, data + sent, len - sent, 0);
#endif
        if (n <= 0) {
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

bool recv_all(int fd, char* data, size_t len) {
    size_t got = 0;
    while (got < len) {
#ifdef _WIN32
        const int n = ::recv(fd, data + got, static_cast<int>(len - got), 0);
#else
        const ssize_t n = ::recv(fd, data + got, len - got, 0);
#endif
        if (n <= 0) {
            return false;
        }
        got += static_cast<size_t>(n);
    }
    return true;
}

int connect_tcp(const std::string& host, uint16_t port) {
    const SOCKET fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd == INVALID_SOCKET) {
        return -1;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
        close_fd(static_cast<int>(fd));
        return -1;
    }

    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        close_fd(static_cast<int>(fd));
        return -1;
    }
    return static_cast<int>(fd);
}

int listen_tcp(uint16_t port, int backlog) {
    const SOCKET fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd == INVALID_SOCKET) {
        return -1;
    }

    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        close_fd(static_cast<int>(fd));
        return -1;
    }
    if (::listen(fd, backlog) == SOCKET_ERROR) {
        close_fd(static_cast<int>(fd));
        return -1;
    }
    return static_cast<int>(fd);
}

int accept_connection(int listen_fd) {
    sockaddr_in client{};
    socket_len_t len = sizeof(client);
    const SOCKET fd = ::accept(listen_fd, reinterpret_cast<sockaddr*>(&client), &len);
    if (fd == INVALID_SOCKET) {
        return -1;
    }
    return static_cast<int>(fd);
}

void close_socket(int fd) {
    if (fd >= 0) {
        close_fd(fd);
    }
}

bool send_json(int fd, const std::string& json) {
    const uint32_t len = static_cast<uint32_t>(json.size());
    std::array<char, 4> hdr{};
    hdr[0] = static_cast<char>((len >> 24) & 0xFF);
    hdr[1] = static_cast<char>((len >> 16) & 0xFF);
    hdr[2] = static_cast<char>((len >> 8) & 0xFF);
    hdr[3] = static_cast<char>(len & 0xFF);
    if (!send_all(fd, hdr.data(), hdr.size())) {
        return false;
    }
    return send_all(fd, json.data(), json.size());
}

std::optional<std::string> recv_json(int fd) {
    std::array<char, 4> hdr{};
    if (!recv_all(fd, hdr.data(), hdr.size())) {
        return std::nullopt;
    }
    const uint32_t len = (static_cast<uint32_t>(static_cast<unsigned char>(hdr[0])) << 24) |
                         (static_cast<uint32_t>(static_cast<unsigned char>(hdr[1])) << 16) |
                         (static_cast<uint32_t>(static_cast<unsigned char>(hdr[2])) << 8) |
                         static_cast<uint32_t>(static_cast<unsigned char>(hdr[3]));
    if (len == 0 || len > 16 * 1024 * 1024) {
        return std::nullopt;
    }
    std::string body(len, '\0');
    if (!recv_all(fd, body.data(), body.size())) {
        return std::nullopt;
    }
    return body;
}

}  // namespace sp::net
