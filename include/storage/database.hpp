#pragma once

#include "storage/table.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

namespace sp::storage {

class Database {
public:
    explicit Database(std::filesystem::path db_dir);

    const std::filesystem::path& path() const { return dir_; }
    StringPool& string_pool() { return pool_; }
    const StringPool& string_pool() const { return pool_; }

    StorageResult persist();
    static StorageResult open(const std::filesystem::path& db_dir, std::unique_ptr<Database>& out);

    StorageResult create_table(TableSchema schema);
    StorageResult drop_table(const std::string& name);
    bool has_table(const std::string& name) const;
    Table* get_table(const std::string& name);
    const Table* get_table(const std::string& name) const;
    std::vector<std::string> table_names() const;

private:
    std::filesystem::path dir_;
    StringPool pool_;  // shared intern pool for all tables in DB
    std::unordered_map<std::string, std::unique_ptr<Table>> tables_;

    StorageResult load_tables();
};

}  // namespace sp::storage
