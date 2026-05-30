#pragma once

#include "storage/schema.hpp"
#include "storage/string_pool.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace sp::storage {

struct RowHandle {
    uint64_t offset = 0;
    uint32_t row_id = 0;
};

class RecordFile {
public:
    explicit RecordFile(TableSchema schema);

    StorageResult append(const std::vector<Value>& row, StringPool& pool, RowHandle& out);
    StorageResult read_at(uint64_t offset, std::vector<Value>& out, const StringPool& pool) const;
    StorageResult update_at(uint64_t offset, const std::vector<Value>& row, StringPool& pool);
    StorageResult mark_deleted(uint64_t offset);
    StorageResult scan_all(std::vector<std::pair<uint64_t, std::vector<Value>>>& rows,
                           const StringPool& pool) const;

    StorageResult save(const std::filesystem::path& path);
    StorageResult load(const std::filesystem::path& path, StringPool& pool);

    uint32_t next_row_id() const { return next_row_id_; }

private:
    TableSchema schema_;
    std::vector<uint8_t> data_;
    uint32_t next_row_id_ = 1;

    std::size_t encoded_row_size() const;
    StorageResult encode_row(uint64_t offset, uint32_t row_id, const std::vector<Value>& row,
                             StringPool& pool);
};

}  // namespace sp::storage
