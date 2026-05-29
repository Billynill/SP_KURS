#include "entrypoint/heartbeat.hpp"

#include "common/protocol.hpp"
#include "net/socket.hpp"

#include <iostream>
#include <thread>

namespace sp::entrypoint {

HeartbeatMonitor::HeartbeatMonitor(ShardRouter* router, std::chrono::milliseconds interval)
    : router_(router), interval_(interval) {}

void HeartbeatMonitor::start() {
    running_ = true;
    thread_ = std::thread([this]() { loop(); });
}

void HeartbeatMonitor::stop() {
    running_ = false;
    if (thread_.joinable()) {
        thread_.join();
    }
}

bool HeartbeatMonitor::ping_node(StorageNode& node) {
    const int fd = sp::net::connect_tcp(node.host, node.port);
    if (fd < 0) {
        return false;
    }
    const std::string req =
        R"({"type":"ping","client_id":"entrypoint","handler_id":"heartbeat","body":""})";
    const bool sent = sp::net::send_json(fd, req);
    const auto resp = sent ? sp::net::recv_json(fd) : std::nullopt;
    sp::net::close_socket(fd);
    return resp.has_value();
}

void HeartbeatMonitor::restart_node(StorageNode& node) {
    if (node.spawn_command.empty()) {
        std::cerr << "[heartbeat] no spawn command for " << node.id << '\n';
        return;
    }
    std::cerr << "[heartbeat] restarting " << node.id << " via: " << node.spawn_command << '\n';
#ifdef _WIN32
    std::system(("start \"\" " + node.spawn_command).c_str());
#else
    std::system((node.spawn_command + " &").c_str());
#endif
    std::this_thread::sleep_for(std::chrono::seconds(2));
}

void HeartbeatMonitor::loop() {
    while (running_) {
        const auto nodes = router_->alive_nodes();
        for (const auto& node : nodes) {
            StorageNode copy = node;
            if (!ping_node(copy)) {
                std::cerr << "[heartbeat] node down: " << copy.id << '\n';
                router_->mark_dead(copy.id);
                restart_node(copy);
                router_->mark_alive(copy.id);
            }
        }
        std::this_thread::sleep_for(interval_);
    }
}

}  // namespace sp::entrypoint
