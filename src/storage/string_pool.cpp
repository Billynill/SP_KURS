#include "storage/string_pool.hpp"

#include <fstream>

namespace sp::storage {

uint32_t StringPool::intern(const std::string& s) {
    auto it = index_.find(s);
    if (it != index_.end()) return it->second;
    const uint32_t id = static_cast<uint32_t>(strings_.size());
    strings_.push_back(s);
    index_[s] = id;
    return id;
}

const std::string& StringPool::resolve(uint32_t id) const {
    static const std::string kEmpty;
    if (id >= strings_.size()) return kEmpty;
    return strings_[id];
}

bool StringPool::contains(uint32_t id) const { return id < strings_.size(); }

void StringPool::clear() {
    strings_.clear();
    index_.clear();
}

StorageResult StringPool::save(const std::filesystem::path& path) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) return StorageError{"cannot open string pool for write: " + path.string()};
    const uint32_t count = static_cast<uint32_t>(strings_.size());
    out.write(reinterpret_cast<const char*>(&count), sizeof(count));
    for (const auto& s : strings_) {
        const uint32_t len = static_cast<uint32_t>(s.size());
        out.write(reinterpret_cast<const char*>(&len), sizeof(len));
        out.write(s.data(), static_cast<std::streamsize>(s.size()));
    }
    return std::monostate{};
}

StorageResult StringPool::load(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        clear();
        return std::monostate{};
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) return StorageError{"cannot open string pool for read: " + path.string()};
    clear();
    uint32_t count = 0;
    in.read(reinterpret_cast<char*>(&count), sizeof(count));
    strings_.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t len = 0;
        in.read(reinterpret_cast<char*>(&len), sizeof(len));
        std::string s(len, '\0');
        in.read(s.data(), static_cast<std::streamsize>(len));
        intern(s);
    }
    return std::monostate{};
}

}  // namespace sp::storage
