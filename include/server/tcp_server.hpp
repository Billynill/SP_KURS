#pragma once

#include "common/protocol.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <thread>

namespace sp::server {

class TcpServer {
public:
    using RequestHandlerFn = std::function<sp::common::Response(const sp::common::Request&)>;

    TcpServer(uint16_t port, RequestHandlerFn handler);
    ~TcpServer();

    bool start();
    void stop();

private:
    uint16_t port_;
    RequestHandlerFn handler_;
    std::atomic<bool> running_{false};
    int listen_fd_{-1};
    std::thread accept_thread_;

    void accept_loop();
    void serve_client(int client_fd);
};

}  // namespace sp::server
