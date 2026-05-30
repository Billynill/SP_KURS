#pragma once

#include "storage/database.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

namespace sp::storage {

// System level: collection of databases on disk.
class SystemCatalog {
public:
    explicit SystemCatalog(std::filesystem::path root_dir);

    const std::filesystem::path& root() const { return root_; }

    StorageResult create_database(const std::string& name);
    StorageResult drop_database(const std::string& name);
    StorageResult use_database(const std::string& name);
    Database* active_database();
    const Database* active_database() const;
    Database* get_database(const std::string& name);
    const Database* get_database(const std::string& name) const;
    std::vector<std::string> database_names() const;

    StorageResult persist();

private:
    std::filesystem::path root_;
    std::string active_db_;
    std::unordered_map<std::string, std::unique_ptr<Database>> databases_;

    StorageResult scan_databases();
    std::filesystem::path db_path(const std::string& name) const;
};

}  // namespace sp::storage
