#include "entrypoint/shard_router.hpp"

#include <algorithm>
#include <functional>

namespace sp::entrypoint {

void ShardRouter::set_nodes(std::vector<StorageNode> nodes) {
    std::lock_guard lock(mu_);
    nodes_ = std::move(nodes);
    round_robin_ = 0;
}

void ShardRouter::add_node(StorageNode node) {
    std::lock_guard lock(mu_);
    nodes_.push_back(std::move(node));
}

bool ShardRouter::remove_node(const std::string& node_id) {
    std::lock_guard lock(mu_);
    const auto it =
        std::remove_if(nodes_.begin(), nodes_.end(), [&](const StorageNode& n) { return n.id == node_id; });
    if (it == nodes_.end()) {
        return false;
    }
    nodes_.erase(it, nodes_.end());
    return true;
}

size_t ShardRouter::shard_index(const std::string& key, size_t n) {
    if (n == 0) {
        return 0;
    }
    std::hash<std::string> h;
    return h(key) % n;
}

StorageNode* ShardRouter::pick_for_key(const std::string& shard_key) {
    std::lock_guard lock(mu_);
    if (nodes_.empty()) {
        return nullptr;
    }
    std::vector<size_t> alive_idx;
    for (size_t i = 0; i < nodes_.size(); ++i) {
        if (nodes_[i].alive) {
            alive_idx.push_back(i);
        }
    }
    if (alive_idx.empty()) {
        return nullptr;
    }
    size_t idx = 0;
    if (!shard_key.empty()) {
        idx = shard_index(shard_key, alive_idx.size());
    } else {
        idx = round_robin_++ % alive_idx.size();
    }
    return &nodes_[alive_idx[idx]];
}

std::vector<StorageNode> ShardRouter::alive_nodes() const {
    std::lock_guard lock(mu_);
    std::vector<StorageNode> out;
    for (const auto& n : nodes_) {
        if (n.alive) {
            out.push_back(n);
        }
    }
    return out;
}

void ShardRouter::mark_dead(const std::string& node_id) {
    std::lock_guard lock(mu_);
    for (auto& n : nodes_) {
        if (n.id == node_id) {
            n.alive = false;
        }
    }
}

void ShardRouter::mark_alive(const std::string& node_id) {
    std::lock_guard lock(mu_);
    for (auto& n : nodes_) {
        if (n.id == node_id) {
            n.alive = true;
        }
    }
}

}  // namespace sp::entrypoint
