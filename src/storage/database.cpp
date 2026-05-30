#include "storage/database.hpp"

#include <fstream>

namespace sp::storage {
namespace {

std::filesystem::path pool_path(const std::filesystem::path& dir) { return dir / "strings.pool"; }
std::filesystem::path tables_dir(const std::filesystem::path& dir) { return dir / "tables"; }

}  // namespace

Database::Database(std::filesystem::path db_dir) : dir_(std::move(db_dir)) {}

StorageResult Database::persist() {
    std::error_code ec;
    std::filesystem::create_directories(tables_dir(dir_), ec);
    auto r = pool_.save(pool_path(dir_));
    if (!is_ok(r)) return r;
    for (auto& [_, table] : tables_) {
        r = table->persist();
        if (!is_ok(r)) return r;
    }
    return std::monostate{};
}

StorageResult Database::open(const std::filesystem::path& db_dir, std::unique_ptr<Database>& out) {
    out = std::make_unique<Database>(db_dir);
    auto r = out->pool_.load(pool_path(db_dir));
    if (!is_ok(r)) return r;
    return out->load_tables();
}

StorageResult Database::load_tables() {
    tables_.clear();
    const auto tdir = tables_dir(dir_);
    if (!std::filesystem::exists(tdir)) return std::monostate{};
    for (const auto& entry : std::filesystem::directory_iterator(tdir)) {
        if (!entry.is_directory()) continue;
        std::unique_ptr<Table> table;
        auto r = Table::open(entry.path(), pool_, table);
        if (!is_ok(r)) return r;
        tables_[table->schema().table_name] = std::move(table);
    }
    return std::monostate{};
}

StorageResult Database::create_table(TableSchema schema) {
    if (tables_.count(schema.table_name)) {
        return StorageError{"table already exists: " + schema.table_name};
    }
    for (const auto& c : schema.columns) {
        if (has_modifier(c.modifiers, ColumnModifier::Indexed)) {
            if (c.type == ColumnType::String && c.default_value && c.default_value->str_ref) {
                // defaults for indexed string must be interned on insert path
            }
        }
    }
    const auto path = tables_dir(dir_) / schema.table_name;
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    auto r_intern = schema.intern_string_defaults(pool_);
    if (!is_ok(r_intern)) return r_intern;
    auto table = std::make_unique<Table>(path, schema, pool_);
    auto r = table->persist();
    if (!is_ok(r)) return r;
    tables_[schema.table_name] = std::move(table);
    return persist();
}

StorageResult Database::drop_table(const std::string& name) {
    const auto it = tables_.find(name);
    if (it == tables_.end()) return StorageError{"table not found"};
    const auto path = tables_dir(dir_) / name;
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
    tables_.erase(it);
    return persist();
}

bool Database::has_table(const std::string& name) const { return tables_.count(name) > 0; }

Table* Database::get_table(const std::string& name) {
    auto it = tables_.find(name);
    return it == tables_.end() ? nullptr : it->second.get();
}

const Table* Database::get_table(const std::string& name) const {
    auto it = tables_.find(name);
    return it == tables_.end() ? nullptr : it->second.get();
}

std::vector<std::string> Database::table_names() const {
    std::vector<std::string> names;
    names.reserve(tables_.size());
    for (const auto& [n, _] : tables_) names.push_back(n);
    return names;
}

}  // namespace sp::storage
