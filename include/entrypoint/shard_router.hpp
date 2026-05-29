#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace sp::entrypoint {

struct StorageNode {
    std::string id;
    std::string host{"127.0.0.1"};
    uint16_t port{9101};
    std::string spawn_command;  // command to restart this node
    bool alive{true};
};

class ShardRouter {
public:
    void set_nodes(std::vector<StorageNode> nodes);

    // Add/remove node at runtime without stopping entrypoint.
    void add_node(StorageNode node);
    bool remove_node(const std::string& node_id);

    StorageNode* pick_for_key(const std::string& shard_key);
    std::vector<StorageNode> alive_nodes() const;

    void mark_dead(const std::string& node_id);
    void mark_alive(const std::string& node_id);

private:
    mutable std::mutex mu_;
    std::vector<StorageNode> nodes_;
    size_t round_robin_{0};

    static size_t shard_index(const std::string& key, size_t n);
};

}  // namespace sp::entrypoint
