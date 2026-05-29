#include "storage/table.hpp"

#include <fstream>

namespace sp::storage {
namespace {

std::filesystem::path schema_path(const std::filesystem::path& dir) { return dir / "schema.bin"; }
std::filesystem::path rows_path(const std::filesystem::path& dir) { return dir / "rows.bin"; }
std::filesystem::path index_path(const std::filesystem::path& dir, const std::string& col) {
    return dir / ("index_" + col + ".bstar");
}

}  // namespace

Table::Table(std::filesystem::path table_dir, TableSchema schema, StringPool& pool)
    : dir_(std::move(table_dir)), schema_(std::move(schema)), pool_(pool), records_(schema_) {
    for (int idx : schema_.indexed_columns()) {
        indexes_.emplace(schema_.columns[static_cast<std::size_t>(idx)].name,
                         std::make_unique<BStarTree>());
    }
}

StorageResult Table::persist() {
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
    auto r = schema_.save(schema_path(dir_));
    if (!is_ok(r)) return r;
    r = records_.save(rows_path(dir_));
    if (!is_ok(r)) return r;
    for (const auto& [name, tree] : indexes_) {
        r = tree->save(index_path(dir_, name));
        if (!is_ok(r)) return r;
    }
    return std::monostate{};
}

StorageResult Table::open(const std::filesystem::path& table_dir, StringPool& pool,
                          std::unique_ptr<Table>& out) {
    TableSchema schema;
    auto r = TableSchema::load(schema_path(table_dir), schema);
    if (!is_ok(r)) return r;
    out = std::make_unique<Table>(table_dir, schema, pool);
    r = out->records_.load(rows_path(table_dir), pool);
    if (!is_ok(r)) return r;
    for (int idx : schema.indexed_columns()) {
        const auto& col = schema.columns[static_cast<std::size_t>(idx)];
        auto tree = std::make_unique<BStarTree>();
        r = tree->load(index_path(table_dir, col.name));
        if (!is_ok(r)) return r;
        out->indexes_[col.name] = std::move(tree);
    }
    return std::monostate{};
}

StorageResult Table::validate_unique_indexes(const std::vector<Value>& row,
                                             std::optional<uint64_t> skip_offset) const {
    for (const auto& [col_name, tree] : indexes_) {
        const auto* col = schema_.find_column(col_name);
        if (!col) continue;
        const int ci = schema_.column_index(col_name);
        if (ci < 0 || row[static_cast<std::size_t>(ci)].is_null()) {
            return StorageError{"INDEXED column cannot be NULL: " + col_name};
        }
        const IndexKey key = IndexKey::from_value(row[static_cast<std::size_t>(ci)], col->type);
        auto found = tree->search_eq(key, pool_);
        if (!found.empty()) {
            if (!skip_offset || found.size() > 1 ||
                (found.size() == 1 && found[0] != *skip_offset)) {
                return StorageError{"unique constraint violation on " + col_name};
            }
        }
    }
    return std::monostate{};
}

StorageResult Table::index_insert(const std::vector<Value>& row, uint64_t offset) {
    for (const auto& [col_name, tree] : indexes_) {
        const auto* col = schema_.find_column(col_name);
        if (!col) continue;
        const int ci = schema_.column_index(col_name);
        const IndexKey key = IndexKey::from_value(row[static_cast<std::size_t>(ci)], col->type);
        auto r = tree->insert(key, offset, pool_);
        if (!is_ok(r)) return r;
    }
    return std::monostate{};
}

StorageResult Table::index_remove(const std::vector<Value>& row, uint64_t offset) {
    for (const auto& [col_name, tree] : indexes_) {
        const auto* col = schema_.find_column(col_name);
        if (!col) continue;
        const int ci = schema_.column_index(col_name);
        const IndexKey key = IndexKey::from_value(row[static_cast<std::size_t>(ci)], col->type);
        auto r = tree->remove(key, offset, pool_);
        if (!is_ok(r)) return r;
    }
    return std::monostate{};
}

StorageResult Table::insert_row(const std::vector<Value>& values, RowHandle& handle) {
    std::vector<Value> row = values;
    if (row.size() < schema_.columns.size()) row.resize(schema_.columns.size(), Value::make_null());
    auto r = schema_.apply_defaults(row, pool_);
    if (!is_ok(r)) return r;
    r = validate_unique_indexes(row, std::nullopt);
    if (!is_ok(r)) return r;
    r = records_.append(row, pool_, handle);
    if (!is_ok(r)) return r;
    return index_insert(row, handle.offset);
}

StorageResult Table::update_row(uint64_t offset, const std::vector<Value>& values) {
    std::vector<Value> old;
    auto r = records_.read_at(offset, old, pool_);
    if (!is_ok(r)) return r;
    std::vector<Value> row = values.size() == schema_.columns.size() ? values : old;
    if (values.size() == schema_.columns.size()) row = values;
    r = schema_.validate_row(row, pool_, false);
    if (!is_ok(r)) return r;
    r = index_remove(old, offset);
    if (!is_ok(r)) return r;
    r = validate_unique_indexes(row, offset);
    if (!is_ok(r)) return r;
    r = records_.update_at(offset, row, pool_);
    if (!is_ok(r)) return r;
    return index_insert(row, offset);
}

StorageResult Table::delete_row(uint64_t offset, const std::vector<Value>& key_values) {
    (void)key_values;
    std::vector<Value> row;
    auto r = records_.read_at(offset, row, pool_);
    if (!is_ok(r)) return r;
    r = index_remove(row, offset);
    if (!is_ok(r)) return r;
    return records_.mark_deleted(offset);
}

StorageResult Table::get_row(uint64_t offset, std::vector<Value>& out) const {
    return records_.read_at(offset, out, pool_);
}

std::vector<uint64_t> Table::lookup_by_index(const std::string& column, const IndexKey& key) const {
    const auto it = indexes_.find(column);
    if (it == indexes_.end()) return {};
    return it->second->search_eq(key, pool_);
}

std::vector<uint64_t> Table::lookup_range(const std::string& column, const IndexKey& lo,
                                          const IndexKey& hi) const {
    const auto it = indexes_.find(column);
    if (it == indexes_.end()) return {};
    return it->second->search_range(lo, hi, pool_);
}

StorageResult Table::scan_rows(std::vector<std::pair<uint64_t, std::vector<Value>>>& rows) const {
    return records_.scan_all(rows, pool_);
}

StorageResult Table::rebuild_indexes() {
    for (auto& [_, tree] : indexes_) tree = std::make_unique<BStarTree>();
    std::vector<std::pair<uint64_t, std::vector<Value>>> rows;
    auto r = records_.scan_all(rows, pool_);
    if (!is_ok(r)) return r;
    for (const auto& [off, row] : rows) {
        r = index_insert(row, off);
        if (!is_ok(r)) return r;
    }
    return std::monostate{};
}

}  // namespace sp::storage
