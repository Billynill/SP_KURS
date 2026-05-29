#include "server/tcp_server.hpp"

#include "common/protocol.hpp"
#include "common/safe.hpp"
#include "net/socket.hpp"

#include <iostream>
#include <thread>

namespace sp::server {

TcpServer::TcpServer(uint16_t port, RequestHandlerFn handler)
    : port_(port), handler_(std::move(handler)) {}

TcpServer::~TcpServer() { stop(); }

bool TcpServer::start() {
    listen_fd_ = sp::net::listen_tcp(port_);
    if (listen_fd_ < 0) {
        std::cerr << "Failed to listen on port " << port_ << '\n';
        return false;
    }
    running_ = true;
    accept_thread_ = std::thread([this]() { accept_loop(); });
    return true;
}

void TcpServer::stop() {
    running_ = false;
    if (listen_fd_ >= 0) {
        sp::net::close_socket(listen_fd_);
        listen_fd_ = -1;
    }
    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }
}

void TcpServer::accept_loop() {
    while (running_) {
        const int client = sp::net::accept_connection(listen_fd_);
        if (client < 0) {
            continue;
        }
        std::thread([this, client]() {
            serve_client(client);
        }).detach();
    }
}

void TcpServer::serve_client(int client_fd) {
    sp::common::run_safe(
        [&]() {
            if (!handler_) {
                return;
            }
            const auto msg = sp::net::recv_json(client_fd);
            if (!msg) {
                return;
            }
            const auto req = sp::common::parse_request_json(*msg);
            const auto resp = handler_(req);
            sp::net::send_json(client_fd, sp::common::serialize_response(resp));
        },
        nullptr);
    sp::net::close_socket(client_fd);
}

}  // namespace sp::server
