#pragma once

#include "storage/bstar_tree.hpp"
#include "storage/record_io.hpp"
#include "storage/schema.hpp"
#include "storage/string_pool.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

namespace sp::storage {

class Table {
public:
    Table(std::filesystem::path table_dir, TableSchema schema, StringPool& pool);

    const TableSchema& schema() const { return schema_; }
    StringPool& string_pool() { return pool_; }
    const StringPool& string_pool() const { return pool_; }

    StorageResult persist();
    static StorageResult open(const std::filesystem::path& table_dir, StringPool& pool,
                              std::unique_ptr<Table>& out);

    StorageResult insert_row(const std::vector<Value>& values, RowHandle& handle);
    StorageResult update_row(uint64_t offset, const std::vector<Value>& values);
    StorageResult delete_row(uint64_t offset, const std::vector<Value>& key_values);
    StorageResult get_row(uint64_t offset, std::vector<Value>& out) const;

    std::vector<uint64_t> lookup_by_index(const std::string& column, const IndexKey& key) const;
    std::vector<uint64_t> lookup_range(const std::string& column, const IndexKey& lo,
                                       const IndexKey& hi) const;

    StorageResult scan_rows(std::vector<std::pair<uint64_t, std::vector<Value>>>& rows) const;

private:
    std::filesystem::path dir_;
    TableSchema schema_;
    StringPool& pool_;
    RecordFile records_;
    std::unordered_map<std::string, std::unique_ptr<BStarTree>> indexes_;

    StorageResult rebuild_indexes();
    StorageResult validate_unique_indexes(const std::vector<Value>& row,
                                         std::optional<uint64_t> skip_offset) const;
    StorageResult index_insert(const std::vector<Value>& row, uint64_t offset);
    StorageResult index_remove(const std::vector<Value>& row, uint64_t offset);
};

}  // namespace sp::storage
