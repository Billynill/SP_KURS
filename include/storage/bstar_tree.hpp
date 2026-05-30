#pragma once

#include "storage/types.hpp"

#include <cstdint>

namespace sp::storage { class StringPool; }
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace sp::storage {

// Index key: int or interned string id (resolved via pool for ordering).
struct IndexKey {
    ColumnType type = ColumnType::Int;
    int64_t i = 0;
    uint32_t str_ref = 0;

    static IndexKey from_value(const Value& v, ColumnType col_type);
    int compare(const IndexKey& other, const StringPool& pool) const;
};

// B*-tree: nodes at least 2/3 full; overflow redistributes to sibling before split.
// Values are file offsets (no record duplication).
class BStarTree {
public:
    explicit BStarTree(std::size_t order = 12);
    ~BStarTree();

    StorageResult insert(const IndexKey& key, uint64_t offset, const StringPool& pool);
    StorageResult remove(const IndexKey& key, uint64_t offset, const StringPool& pool);

    std::vector<uint64_t> search_eq(const IndexKey& key, const StringPool& pool) const;
    std::vector<uint64_t> search_range(const IndexKey& lo, const IndexKey& hi,
                                       const StringPool& pool) const;

    StorageResult save(const std::filesystem::path& path) const;
    StorageResult load(const std::filesystem::path& path);

    std::size_t order() const { return order_; }
    std::size_t size() const { return size_; }

private:
    struct Entry {
        IndexKey key;
        uint64_t offset = 0;
    };

    struct Node {
        bool leaf = true;
        std::vector<Entry> keys;
        std::vector<uint64_t> children;  // internal only
        std::vector<Node*> child_ptrs;   // runtime only
    };

    std::size_t order_;
    std::size_t max_keys_;
    std::size_t min_keys_;  // ceil(2/3 * max_keys_) for non-root
    std::unique_ptr<Node> root_;
    std::size_t size_ = 0;

    Node* find_leaf(Node* node, const IndexKey& key, const StringPool& pool,
                    std::vector<Node*>& path) const;
    StorageResult insert_into_leaf(Node* leaf, const Entry& entry, const StringPool& pool,
                                   std::vector<Node*>& path);
    StorageResult insert_into_internal(Node* node, const Entry& entry, uint64_t new_child,
                                       const StringPool& pool, std::vector<Node*>& path);
    bool try_redistribute(std::vector<Node*>& path, int key_idx, Entry& entry,
                          const StringPool& pool);
    StorageResult split_node(std::vector<Node*>& path, Entry& entry, const StringPool& pool);
    StorageResult remove_from_leaf(Node* leaf, const IndexKey& key, uint64_t offset,
                                   const StringPool& pool, std::vector<Node*>& path);

    void collect_range(Node* node, const IndexKey& lo, const IndexKey& hi,
                       const StringPool& pool, std::vector<uint64_t>& out) const;
    static auto insert_pos(std::vector<Entry>& keys, const Entry& entry, const StringPool& pool);
    void destroy(Node* node);
    static void serialize_node(const Node* node, std::vector<uint8_t>& buf);
    static Node* deserialize_node(const uint8_t*& ptr, const uint8_t* end);
};

}  // namespace sp::storage
