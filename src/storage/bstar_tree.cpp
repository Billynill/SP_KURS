#include "storage/bstar_tree.hpp"
#include "storage/string_pool.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace sp::storage {
namespace {

constexpr char kMagic[] = {'S', 'P', 'B', '*'};

int cmp_keys(const IndexKey& a, const IndexKey& b, const StringPool& pool) {
    return a.compare(b, pool);
}

}  // namespace

// Expose Entry via friend isn't used; methods use private Entry inside class only.

IndexKey IndexKey::from_value(const Value& v, ColumnType col_type) {
    IndexKey k;
    k.type = col_type;
    if (col_type == ColumnType::Int) {
        k.i = v.i ? *v.i : 0;
    } else {
        k.str_ref = v.str_ref ? *v.str_ref : 0;
    }
    return k;
}

int IndexKey::compare(const IndexKey& other, const StringPool& pool) const {
    if (type != other.type) return static_cast<int>(type) < static_cast<int>(other.type) ? -1 : 1;
    if (type == ColumnType::Int) {
        if (i < other.i) return -1;
        if (i > other.i) return 1;
        return 0;
    }
    const auto& a = pool.resolve(str_ref);
    const auto& b = pool.resolve(other.str_ref);
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

auto BStarTree::insert_pos(std::vector<Entry>& keys, const Entry& entry, const StringPool& pool) {
    return std::lower_bound(keys.begin(), keys.end(), entry,
                            [&](const Entry& a, const Entry& b) {
                                return cmp_keys(a.key, b.key, pool) < 0;
                            });
}

BStarTree::BStarTree(std::size_t order)
    : order_(std::max<std::size_t>(3, order)),
      max_keys_(order_ - 1),
      min_keys_(static_cast<std::size_t>(std::ceil(2.0 * static_cast<double>(max_keys_) / 3.0))),
      root_(std::make_unique<Node>()) {}

void BStarTree::destroy(Node* node) {
    if (!node) return;
    for (auto* c : node->child_ptrs) destroy(c);
    delete node;
}

BStarTree::~BStarTree() {
    if (root_) destroy(root_.release());
}

BStarTree::Node* BStarTree::find_leaf(Node* node, const IndexKey& key, const StringPool& pool,
                                      std::vector<Node*>& path) const {
    path.push_back(node);
    if (node->leaf) return node;
    std::size_t i = 0;
    while (i < node->keys.size() && cmp_keys(key, node->keys[i].key, pool) >= 0) ++i;
    return find_leaf(node->child_ptrs[i], key, pool, path);
}

bool BStarTree::try_redistribute(std::vector<Node*>& path, int /*key_idx*/, Entry& entry,
                                 const StringPool& pool) {
    if (path.size() < 2) return false;
    Node* node = path.back();
    Node* parent = path[path.size() - 2];
    const int node_idx = static_cast<int>(std::find(parent->child_ptrs.begin(),
                                                    parent->child_ptrs.end(), node) -
                                          parent->child_ptrs.begin());

    if (node->leaf) {
        if (node_idx > 0) {
            Node* left = parent->child_ptrs[static_cast<std::size_t>(node_idx - 1)];
            if (left->keys.size() > min_keys_) {
                node->keys.insert(node->keys.begin(), left->keys.back());
                left->keys.pop_back();
                node->keys.insert(insert_pos(node->keys, entry, pool), entry);
                return true;
            }
        }
        if (static_cast<std::size_t>(node_idx + 1) < parent->child_ptrs.size()) {
            Node* right = parent->child_ptrs[static_cast<std::size_t>(node_idx + 1)];
            if (right->keys.size() > min_keys_) {
                node->keys.push_back(right->keys.front());
                right->keys.erase(right->keys.begin());
                node->keys.insert(insert_pos(node->keys, entry, pool), entry);
                return true;
            }
        }
        return false;
    }

    if (node_idx > 0) {
        Node* left = parent->child_ptrs[static_cast<std::size_t>(node_idx - 1)];
        if (left->keys.size() > min_keys_) {
            node->keys.insert(node->keys.begin(), parent->keys[static_cast<std::size_t>(node_idx - 1)]);
            parent->keys[static_cast<std::size_t>(node_idx - 1)] = left->keys.back();
            left->keys.pop_back();
            node->child_ptrs.insert(node->child_ptrs.begin(), left->child_ptrs.back());
            left->child_ptrs.pop_back();
            node->keys.insert(insert_pos(node->keys, entry, pool), entry);
            return true;
        }
    }
    if (static_cast<std::size_t>(node_idx + 1) < parent->child_ptrs.size()) {
        Node* right = parent->child_ptrs[static_cast<std::size_t>(node_idx + 1)];
        if (right->keys.size() > min_keys_) {
            node->keys.push_back(parent->keys[static_cast<std::size_t>(node_idx)]);
            parent->keys[static_cast<std::size_t>(node_idx)] = right->keys.front();
            right->keys.erase(right->keys.begin());
            node->child_ptrs.push_back(right->child_ptrs.front());
            right->child_ptrs.erase(right->child_ptrs.begin());
            node->keys.insert(insert_pos(node->keys, entry, pool), entry);
            return true;
        }
    }
    return false;
}

StorageResult BStarTree::split_node(std::vector<Node*>& path, Entry& entry,
                                    const StringPool& pool) {
    Node* node = path.back();
    node->keys.insert(insert_pos(node->keys, entry, pool), entry);

    const std::size_t mid = node->keys.size() / 2;
    auto* right = new Node();
    right->leaf = node->leaf;

    if (node->leaf) {
        right->keys.assign(node->keys.begin() + static_cast<std::ptrdiff_t>(mid), node->keys.end());
        node->keys.resize(mid);
        Entry promote = right->keys.front();
        right->keys.erase(right->keys.begin());

        if (path.size() == 1) {
            auto* new_root = new Node();
            new_root->leaf = false;
            new_root->keys.push_back(promote);
            new_root->child_ptrs = {node, right};
            root_.reset(new_root);
            ++size_;
            return std::monostate{};
        }
        path.pop_back();
        return insert_into_internal(path.back(), promote, reinterpret_cast<uint64_t>(right), pool,
                                    path);
    }

    right->keys.assign(node->keys.begin() + static_cast<std::ptrdiff_t>(mid + 1), node->keys.end());
    Entry promote = node->keys[mid];
    node->keys.resize(mid);
    right->child_ptrs.assign(node->child_ptrs.begin() + static_cast<std::ptrdiff_t>(mid + 1),
                             node->child_ptrs.end());
    node->child_ptrs.resize(mid + 1);

    if (path.size() == 1) {
        auto* new_root = new Node();
        new_root->leaf = false;
        new_root->keys.push_back(promote);
        new_root->child_ptrs = {node, right};
        root_.reset(new_root);
        ++size_;
        return std::monostate{};
    }
    path.pop_back();
    return insert_into_internal(path.back(), promote, reinterpret_cast<uint64_t>(right), pool,
                                path);
}

StorageResult BStarTree::insert_into_leaf(Node* leaf, const Entry& entry, const StringPool& pool,
                                          std::vector<Node*>& path) {
    for (const auto& e : leaf->keys) {
        if (cmp_keys(e.key, entry.key, pool) == 0 && e.offset == entry.offset) {
            return StorageError{"duplicate index key at offset"};
        }
        if (cmp_keys(e.key, entry.key, pool) == 0) {
            return StorageError{"unique index violation"};
        }
    }
    if (leaf->keys.size() < max_keys_) {
        leaf->keys.insert(insert_pos(leaf->keys, entry, pool), entry);
        ++size_;
        return std::monostate{};
    }
    Entry pending = entry;
    if (try_redistribute(path, 0, pending, pool)) {
        ++size_;
        return std::monostate{};
    }
    auto r = split_node(path, pending, pool);
    if (is_ok(r)) ++size_;
    return r;
}

StorageResult BStarTree::insert_into_internal(Node* node, const Entry& entry, uint64_t new_child_id,
                                              const StringPool& pool, std::vector<Node*>& path) {
    path.push_back(node);
    auto* new_child = reinterpret_cast<Node*>(new_child_id);
    auto it = insert_pos(node->keys, entry, pool);
    const std::size_t idx = static_cast<std::size_t>(it - node->keys.begin());
    node->keys.insert(it, entry);
    node->child_ptrs.insert(node->child_ptrs.begin() + static_cast<std::ptrdiff_t>(idx + 1),
                            new_child);

    if (node->keys.size() <= max_keys_) return std::monostate{};

    const std::size_t mid = node->keys.size() / 2;
    auto* right = new Node();
    right->leaf = false;
    Entry promote = node->keys[mid];
    right->keys.assign(node->keys.begin() + static_cast<std::ptrdiff_t>(mid + 1), node->keys.end());
    node->keys.resize(mid);
    right->child_ptrs.assign(node->child_ptrs.begin() + static_cast<std::ptrdiff_t>(mid + 1),
                             node->child_ptrs.end());
    node->child_ptrs.resize(mid + 1);

    if (path.size() == 1) {
        auto* new_root = new Node();
        new_root->leaf = false;
        new_root->keys.push_back(promote);
        new_root->child_ptrs = {node, right};
        root_.reset(new_root);
        return std::monostate{};
    }
    path.pop_back();
    return insert_into_internal(path.back(), promote, reinterpret_cast<uint64_t>(right), pool,
                                path);
}

StorageResult BStarTree::insert(const IndexKey& key, uint64_t offset, const StringPool& pool) {
    if (!root_) root_ = std::make_unique<Node>();
    std::vector<Node*> path;
    Node* leaf = find_leaf(root_.get(), key, pool, path);
    return insert_into_leaf(leaf, Entry{key, offset}, pool, path);
}

void BStarTree::collect_range(Node* node, const IndexKey& lo, const IndexKey& hi,
                              const StringPool& pool, std::vector<uint64_t>& out) const {
    if (!node) return;
    if (node->leaf) {
        for (const auto& e : node->keys) {
            if (cmp_keys(e.key, lo, pool) >= 0 && cmp_keys(e.key, hi, pool) <= 0) {
                out.push_back(e.offset);
            }
        }
        return;
    }
    for (std::size_t i = 0; i <= node->keys.size(); ++i) {
        if (i < node->keys.size() && cmp_keys(node->keys[i].key, lo, pool) < 0) continue;
        if (i > 0 && cmp_keys(node->keys[i - 1].key, hi, pool) > 0) break;
        collect_range(node->child_ptrs[i], lo, hi, pool, out);
    }
}

std::vector<uint64_t> BStarTree::search_eq(const IndexKey& key, const StringPool& pool) const {
    std::vector<uint64_t> out;
    if (!root_) return out;
    std::vector<Node*> path;
    Node* leaf = find_leaf(root_.get(), key, pool, path);
    for (const auto& e : leaf->keys) {
        if (cmp_keys(e.key, key, pool) == 0) out.push_back(e.offset);
    }
    return out;
}

std::vector<uint64_t> BStarTree::search_range(const IndexKey& lo, const IndexKey& hi,
                                              const StringPool& pool) const {
    std::vector<uint64_t> out;
    if (!root_) return out;
    collect_range(root_.get(), lo, hi, pool, out);
    return out;
}

StorageResult BStarTree::remove(const IndexKey& key, uint64_t offset, const StringPool& pool) {
    std::vector<Node*> path;
    Node* leaf = find_leaf(root_.get(), key, pool, path);
    for (auto it = leaf->keys.begin(); it != leaf->keys.end(); ++it) {
        if (cmp_keys(it->key, key, pool) == 0 && it->offset == offset) {
            leaf->keys.erase(it);
            if (size_ > 0) --size_;
            return std::monostate{};
        }
    }
    return StorageError{"index entry not found"};
}

void BStarTree::serialize_node(const Node* node, std::vector<uint8_t>& buf) {
    const uint8_t leaf = node->leaf ? 1 : 0;
    buf.push_back(leaf);
    const uint32_t kcount = static_cast<uint32_t>(node->keys.size());
    auto w32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) buf.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
    };
    w32(kcount);
    for (const auto& e : node->keys) {
        buf.push_back(static_cast<uint8_t>(e.key.type));
        if (e.key.type == ColumnType::Int) {
            for (int i = 0; i < 8; ++i) buf.push_back(static_cast<uint8_t>((e.key.i >> (8 * i)) & 0xFF));
        } else {
            w32(e.key.str_ref);
        }
        for (int i = 0; i < 8; ++i) buf.push_back(static_cast<uint8_t>((e.offset >> (8 * i)) & 0xFF));
    }
    if (!node->leaf) {
        w32(static_cast<uint32_t>(node->child_ptrs.size()));
        for (Node* c : node->child_ptrs) serialize_node(c, buf);
    }
}

BStarTree::Node* BStarTree::deserialize_node(const uint8_t*& ptr, const uint8_t* end) {
    if (ptr >= end) return nullptr;
    auto* node = new Node();
    node->leaf = *ptr++ != 0;
    auto r32 = [&]() -> uint32_t {
        if (ptr + 4 > end) return 0;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(*ptr++) << (8 * i);
        return v;
    };
    const uint32_t kcount = r32();
    for (uint32_t i = 0; i < kcount; ++i) {
        Entry e;
        if (ptr >= end) break;
        e.key.type = static_cast<ColumnType>(*ptr++);
        if (e.key.type == ColumnType::Int) {
            e.key.i = 0;
            for (int b = 0; b < 8 && ptr < end; ++b) e.key.i |= static_cast<int64_t>(*ptr++) << (8 * b);
        } else {
            e.key.str_ref = r32();
        }
        e.offset = 0;
        for (int b = 0; b < 8 && ptr < end; ++b) e.offset |= static_cast<uint64_t>(*ptr++) << (8 * b);
        node->keys.push_back(e);
    }
    if (!node->leaf) {
        const uint32_t cc = r32();
        for (uint32_t i = 0; i < cc; ++i) {
            Node* child = deserialize_node(ptr, end);
            if (child) node->child_ptrs.push_back(child);
        }
    }
    return node;
}

StorageResult BStarTree::save(const std::filesystem::path& path) const {
    std::vector<uint8_t> buf;
    buf.insert(buf.end(), kMagic, kMagic + 4);
    auto w32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) buf.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
    };
    w32(static_cast<uint32_t>(order_));
    w32(static_cast<uint32_t>(size_));
    if (root_) serialize_node(root_.get(), buf);
    std::ofstream out(path, std::ios::binary);
    if (!out) return StorageError{"cannot save bstar index"};
    out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    return std::monostate{};
}

StorageResult BStarTree::load(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return StorageError{"cannot load bstar index"};
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(in)), {});
    if (buf.size() < 12) return StorageError{"corrupt bstar index"};
    if (std::string(reinterpret_cast<char*>(buf.data()), 4) != std::string(kMagic, 4)) {
        return StorageError{"invalid bstar magic"};
    }
    const uint8_t* ptr = buf.data() + 4;
    auto r32 = [&]() -> uint32_t {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(*ptr++) << (8 * i);
        return v;
    };
    order_ = r32();
    max_keys_ = order_ - 1;
    min_keys_ = static_cast<std::size_t>(std::ceil(2.0 * static_cast<double>(max_keys_) / 3.0));
    size_ = r32();
    if (root_) destroy(root_.release());
    root_.reset(deserialize_node(ptr, buf.data() + buf.size()));
    if (!root_) root_ = std::make_unique<Node>();
    return std::monostate{};
}

}  // namespace sp::storage
