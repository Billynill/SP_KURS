#include "storage/system_catalog.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>

using namespace sp::storage;

static void check(const StorageResult& r, const char* ctx) {
    if (!is_ok(r)) {
        std::cerr << "FAIL [" << ctx << "]: " << error_message(r) << '\n';
        std::exit(1);
    }
}

int main() {
    const auto tmp = std::filesystem::temp_directory_path() / "sp_storage_demo";
    std::filesystem::remove_all(tmp);

    SystemCatalog catalog(tmp);
    check(catalog.create_database("school"), "create db");
    check(catalog.use_database("school"), "use db");

    Database* db = catalog.active_database();
    assert(db);

    TableSchema schema;
    schema.table_name = "students";
    schema.columns = {
        {"id", ColumnType::Int, ColumnModifier::Indexed, std::nullopt},
        {"name", ColumnType::String, ColumnModifier::NotNull, std::nullopt},
        {"group", ColumnType::String, ColumnModifier::HasDefault, std::nullopt},
    };

    check(db->create_table(schema), "create table");
    // set DEFAULT after pool exists (intern done in create_table for new tables)

    Table* table = db->get_table("students");
    assert(table);

    const uint32_t name_ref = table->string_pool().intern("Alice");
    const uint32_t group_ref = table->string_pool().intern("A-1");

    RowHandle h1{};
    check(table->insert_row({Value::make_int(1), Value::make_string_ref(name_ref), Value::make_null()},
                            h1),
          "insert 1");

    RowHandle h2{};
    const auto dup = table->insert_row(
        {Value::make_int(1), Value::make_string_ref(name_ref), Value::make_string_ref(group_ref)}, h2);
    if (is_ok(dup)) {
        std::cerr << "FAIL: duplicate indexed id accepted\n";
        return 1;
    }

    RowHandle h3{};
    const uint32_t bob = table->string_pool().intern("Bob");
    check(table->insert_row({Value::make_int(3), Value::make_string_ref(bob), Value::make_null()}, h3),
          "insert 3");

    auto hits = table->lookup_by_index("id", IndexKey::from_value(Value::make_int(1), ColumnType::Int));
    assert(hits.size() == 1);
    assert(hits[0] == h1.offset);

    std::vector<Value> row;
    check(table->get_row(h1.offset, row), "get row");
    assert(row[0].i && *row[0].i == 1);

    check(catalog.persist(), "persist");

    SystemCatalog catalog2(tmp);
    check(catalog2.use_database("school"), "reload use");
    Table* t2 = catalog2.active_database()->get_table("students");
    hits = t2->lookup_by_index("id", IndexKey::from_value(Value::make_int(3), ColumnType::Int));
    assert(hits.size() == 1);

    std::cout << "storage_demo OK\n";
    return 0;
}
