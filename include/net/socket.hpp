#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace sp::net {

bool init_network();
void shutdown_network();

bool send_all(int fd, const char* data, size_t len);
bool recv_all(int fd, char* data, size_t len);

int connect_tcp(const std::string& host, uint16_t port);
int listen_tcp(uint16_t port, int backlog = 64);
int accept_connection(int listen_fd);
void close_socket(int fd);

// Send/receive length-prefixed JSON message.
bool send_json(int fd, const std::string& json);
std::optional<std::string> recv_json(int fd);

}  // namespace sp::net
