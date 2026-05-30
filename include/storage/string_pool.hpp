#pragma once

#include "storage/types.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace sp::storage {

// String interning: one canonical copy per unique string in RAM.
class StringPool {
public:
    uint32_t intern(const std::string& s);
    const std::string& resolve(uint32_t id) const;
    bool contains(uint32_t id) const;
    std::size_t size() const { return strings_.size(); }

    void clear();
    StorageResult save(const std::filesystem::path& path) const;
    StorageResult load(const std::filesystem::path& path);

private:
    std::vector<std::string> strings_;
    std::unordered_map<std::string, uint32_t> index_;
};

}  // namespace sp::storage
