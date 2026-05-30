#include "storage/record_io.hpp"

#include <cstring>
#include <fstream>

namespace sp::storage {
namespace {

constexpr char kMagic[] = {'S', 'P', 'R', 'W'};

}  // namespace

RecordFile::RecordFile(TableSchema schema) : schema_(std::move(schema)) {}

std::size_t RecordFile::encoded_row_size() const {
    std::size_t sz = 1 + 4;  // deleted + row_id
    for (const auto& c : schema_.columns) {
        sz += 1;  // null flag
        if (c.type == ColumnType::Int) sz += 8;
        else sz += 4;  // str_ref
    }
    return sz;
}

StorageResult RecordFile::encode_row(uint64_t offset, uint32_t row_id, const std::vector<Value>& row,
                                     StringPool& pool) {
    const std::size_t need = encoded_row_size();
    if (offset + need > data_.size()) data_.resize(offset + need, 0);
    std::size_t p = static_cast<std::size_t>(offset);
    const uint8_t deleted = 0;
    data_[p++] = deleted;
    std::memcpy(data_.data() + p, &row_id, 4);
    p += 4;
    for (std::size_t i = 0; i < schema_.columns.size(); ++i) {
        const auto& col = schema_.columns[i];
        const Value& v = row[i];
        const uint8_t is_null = v.is_null() ? 1 : 0;
        data_[p++] = is_null;
        if (is_null) continue;
        if (col.type == ColumnType::Int) {
            const int64_t val = *v.i;
            std::memcpy(data_.data() + p, &val, 8);
            p += 8;
        } else {
            uint32_t ref = v.str_ref ? *v.str_ref : pool.intern("");
            std::memcpy(data_.data() + p, &ref, 4);
            p += 4;
        }
    }
    return std::monostate{};
}

StorageResult RecordFile::append(const std::vector<Value>& row, StringPool& pool, RowHandle& out) {
    if (data_.empty()) {
        data_.insert(data_.end(), kMagic, kMagic + 4);
        data_.resize(12, 0);
        next_row_id_ = 1;
    }
    out.row_id = next_row_id_++;
    out.offset = data_.size();
    data_.resize(data_.size() + encoded_row_size(), 0);

    const auto r = encode_row(out.offset, out.row_id, row, pool);
    if (!is_ok(r)) return r;
    if (out.offset + encoded_row_size() > data_.size()) {
        return StorageError{"record encode size mismatch"};
    }
    return std::monostate{};
}

StorageResult RecordFile::read_at(uint64_t offset, std::vector<Value>& out,
                                  const StringPool& pool) const {
    if (offset + encoded_row_size() > data_.size()) return StorageError{"row offset out of range"};
    std::size_t p = static_cast<std::size_t>(offset);
    const uint8_t deleted = data_[p++];
    if (deleted) return StorageError{"row deleted"};
    uint32_t row_id = 0;
    std::memcpy(&row_id, data_.data() + p, 4);
    (void)row_id;
    p += 4;
    out.resize(schema_.columns.size());
    for (std::size_t i = 0; i < schema_.columns.size(); ++i) {
        const uint8_t is_null = data_[p++];
        if (is_null) {
            out[i] = Value::make_null();
            continue;
        }
        if (schema_.columns[i].type == ColumnType::Int) {
            int64_t v = 0;
            std::memcpy(&v, data_.data() + p, 8);
            p += 8;
            out[i] = Value::make_int(v);
        } else {
            uint32_t ref = 0;
            std::memcpy(&ref, data_.data() + p, 4);
            p += 4;
            if (!pool.contains(ref)) return StorageError{"broken string ref on disk"};
            out[i] = Value::make_string_ref(ref);
        }
    }
    return std::monostate{};
}

StorageResult RecordFile::update_at(uint64_t offset, const std::vector<Value>& row, StringPool& pool) {
    return encode_row(offset, 0, row, pool);
}

StorageResult RecordFile::mark_deleted(uint64_t offset) {
    if (offset >= data_.size()) return StorageError{"invalid offset"};
    data_[static_cast<std::size_t>(offset)] = 1;
    return std::monostate{};
}

StorageResult RecordFile::scan_all(std::vector<std::pair<uint64_t, std::vector<Value>>>& rows,
                                     const StringPool& pool) const {
    if (data_.size() < 12) return std::monostate{};
    const std::size_t row_sz = encoded_row_size();
    for (std::size_t off = 12; off + row_sz <= data_.size(); off += row_sz) {
        if (data_[off] != 0) continue;
        std::vector<Value> vals;
        auto r = read_at(off, vals, pool);
        if (!is_ok(r)) continue;
        rows.emplace_back(off, std::move(vals));
    }
    return std::monostate{};
}

StorageResult RecordFile::save(const std::filesystem::path& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return StorageError{"cannot save rows"};
    if (data_.empty()) {
        data_.insert(data_.end(), kMagic, kMagic + 4);
        data_.resize(12, 0);
    }
    out.write(reinterpret_cast<const char*>(data_.data()), static_cast<std::streamsize>(data_.size()));
    return std::monostate{};
}

StorageResult RecordFile::load(const std::filesystem::path& path, StringPool& pool) {
    (void)pool;
    std::ifstream in(path, std::ios::binary);
    if (!in) return StorageError{"cannot load rows"};
    data_.assign(std::istreambuf_iterator<char>(in), {});
    if (data_.size() < 4) return StorageError{"empty rows file"};
    if (std::string(reinterpret_cast<char*>(data_.data()), 4) != std::string(kMagic, 4)) {
        return StorageError{"invalid rows magic"};
    }
    return std::monostate{};
}

}  // namespace sp::storage
