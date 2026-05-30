#include "storage/system_catalog.hpp"

namespace sp::storage {

SystemCatalog::SystemCatalog(std::filesystem::path root_dir) : root_(std::move(root_dir)) {
    std::error_code ec;
    std::filesystem::create_directories(root_, ec);
    scan_databases();
}

std::filesystem::path SystemCatalog::db_path(const std::string& name) const {
    return root_ / name;
}

StorageResult SystemCatalog::scan_databases() {
    databases_.clear();
    if (!std::filesystem::exists(root_)) return std::monostate{};
    for (const auto& entry : std::filesystem::directory_iterator(root_)) {
        if (!entry.is_directory()) continue;
        std::unique_ptr<Database> db;
        auto r = Database::open(entry.path(), db);
        if (!is_ok(r)) continue;
        databases_[entry.path().filename().string()] = std::move(db);
    }
    return std::monostate{};
}

StorageResult SystemCatalog::create_database(const std::string& name) {
    if (databases_.count(name)) return StorageError{"database already exists"};
    const auto path = db_path(name);
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    auto db = std::make_unique<Database>(path);
    auto r = db->persist();
    if (!is_ok(r)) return r;
    databases_[name] = std::move(db);
    return std::monostate{};
}

StorageResult SystemCatalog::drop_database(const std::string& name) {
    if (!databases_.count(name)) return StorageError{"database not found"};
    std::error_code ec;
    std::filesystem::remove_all(db_path(name), ec);
    databases_.erase(name);
    if (active_db_ == name) active_db_.clear();
    return std::monostate{};
}

StorageResult SystemCatalog::use_database(const std::string& name) {
    if (!databases_.count(name)) return StorageError{"database not found"};
    active_db_ = name;
    return std::monostate{};
}

Database* SystemCatalog::active_database() {
    if (active_db_.empty()) return nullptr;
    return get_database(active_db_);
}

const Database* SystemCatalog::active_database() const {
    if (active_db_.empty()) return nullptr;
    return get_database(active_db_);
}

Database* SystemCatalog::get_database(const std::string& name) {
    return const_cast<Database*>(static_cast<const SystemCatalog*>(this)->get_database(name));
}

const Database* SystemCatalog::get_database(const std::string& name) const {
    auto it = databases_.find(name);
    return it == databases_.end() ? nullptr : it->second.get();
}

std::vector<std::string> SystemCatalog::database_names() const {
    std::vector<std::string> out;
    out.reserve(databases_.size());
    for (const auto& [n, _] : databases_) out.push_back(n);
    return out;
}

StorageResult SystemCatalog::persist() {
    for (auto& [_, db] : databases_) {
        auto r = db->persist();
        if (!is_ok(r)) return r;
    }
    return std::monostate{};
}

}  // namespace sp::storage
