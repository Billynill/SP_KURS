#pragma once

#include "entrypoint/shard_router.hpp"

#include <atomic>
#include <chrono>
#include <thread>

namespace sp::entrypoint {

class HeartbeatMonitor {
public:
    HeartbeatMonitor(ShardRouter* router, std::chrono::milliseconds interval);

    void start();
    void stop();

private:
    ShardRouter* router_;
    std::chrono::milliseconds interval_;
    std::atomic<bool> running_{false};
    std::thread thread_;

    void loop();
    bool ping_node(StorageNode& node);
    void restart_node(StorageNode& node);
};

}  // namespace sp::entrypoint
