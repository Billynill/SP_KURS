#include "query/engine.hpp"

#include "query/eval.hpp"
#include "query/json.hpp"
#include "query/lexer.hpp"
#include "query/parser.hpp"
#include "query/semantic.hpp"

#include <sstream>

namespace sp::query {
namespace {

std::string perm_to_string(PermissionKind k) {
    switch (k) {
        case PermissionKind::Read: return "READ";
        case PermissionKind::Write: return "WRITE";
        case PermissionKind::CreateTable: return "CREATE_TABLE";
        case PermissionKind::DropTable: return "DROP_TABLE";
        case PermissionKind::DropDatabase: return "DROP_DATABASE";
    }
    return "UNKNOWN";
}

}  // namespace

QueryEngine::QueryEngine(std::filesystem::path data_root, std::string jwt_secret)
    : catalog_(data_root / "databases"),
      auth_(data_root / "auth" / "accounts.db"),
      jwt_(std::move(jwt_secret)) {}

ExecutionResult QueryEngine::execute_line(const std::string& line) {
    if (line.find_first_not_of(" \t\r\n") == std::string::npos) {
        return {true, "", ""};
    }
    std::string src = line;
    if (src.find(';') == std::string::npos) src.push_back(';');
    return execute_script(src);
}

ExecutionResult QueryEngine::execute_script(const std::string& source) {
    ExecutionResult result;
    std::string lex_err;
    Lexer lexer(source);
    auto tokens = lexer.tokenize(lex_err);
    if (!lex_err.empty()) {
        result.error = lex_err;
        return result;
    }
    Parser parser(std::move(tokens));
    Script script;
    std::string parse_err;
    if (!parser.parse_script(script, parse_err)) {
        result.error = parse_err;
        return result;
    }
    SemanticValidator semantic(catalog_);
    for (const auto& stmt : script.statements) {
        std::string sem_err;
        if (!semantic.validate(stmt, sem_err)) {
            result.error = sem_err;
            return result;
        }
        result = execute_statement(stmt);
        if (!result.ok) return result;
    }
    return result;
}

rbac::PermissionContext QueryEngine::perm_ctx(const Statement& stmt) const {
    rbac::PermissionContext ctx;
    switch (stmt.kind) {
        case Statement::Kind::Select:
            ctx.kind = PermissionKind::Read;
            if (stmt.qualified_table.database) ctx.database = *stmt.qualified_table.database;
            ctx.table = stmt.qualified_table.name;
            break;
        case Statement::Kind::Insert:
        case Statement::Kind::Update:
        case Statement::Kind::Delete:
            ctx.kind = PermissionKind::Write;
            if (stmt.qualified_table.database) ctx.database = *stmt.qualified_table.database;
            ctx.table = stmt.qualified_table.name;
            break;
        case Statement::Kind::CreateTable:
            ctx.kind = PermissionKind::CreateTable;
            ctx.table = stmt.table_name;
            break;
        case Statement::Kind::DropTable:
            ctx.kind = PermissionKind::DropTable;
            if (stmt.qualified_table.database) ctx.database = *stmt.qualified_table.database;
            ctx.table = stmt.qualified_table.name;
            break;
        case Statement::Kind::CreateDatabase:
        case Statement::Kind::DropDatabase:
            ctx.kind = PermissionKind::DropDatabase;
            ctx.database = stmt.database_name;
            break;
        default: break;
    }
    return ctx;
}

bool QueryEngine::authorize(const Statement& stmt, std::string& error) const {
    switch (stmt.kind) {
        case Statement::Kind::Login:
        case Statement::Kind::Logout:
        case Statement::Kind::Auth:
            return true;
        case Statement::Kind::CreateUser:
            if (auth_.empty()) return true;
            if (session_user_) return true;
            error = "authentication required";
            return false;
        default: break;
    }
    if (session_user_ && !jwt_token_.empty()) {
        std::string jwt_err;
        const auto claims = jwt_.verify(jwt_token_, jwt_err);
        if (!claims || claims->subject != *session_user_) {
            error = jwt_err.empty() ? "invalid or expired JWT" : jwt_err;
            return false;
        }
    }
    if (!session_user_) {
        if (auth_.empty()) return true;
        error = "not authenticated: use LOGIN or AUTH";
        return false;
    }
    const auto ctx = perm_ctx(stmt);
    if (stmt.kind == Statement::Kind::Use || stmt.kind == Statement::Kind::CreateGroup ||
        stmt.kind == Statement::Kind::AddUserToGroup || stmt.kind == Statement::Kind::Grant ||
        stmt.kind == Statement::Kind::Revoke || stmt.kind == Statement::Kind::SetDefault) {
        return true;
    }
    // CREATE DATABASE: право DROP_DATABASE выдаётся на имя ещё не существующей БД — после LOGIN
    // достаточно аутентификации; DROP DATABASE по-прежнему требует grant.
    if (stmt.kind == Statement::Kind::CreateDatabase) {
        return static_cast<bool>(session_user_);
    }
    std::string db_name = ctx.database;
    if (db_name.empty() && catalog_.active_database())
        db_name = catalog_.active_database()->path().filename().string();
    if (db_name.empty() && stmt.kind != Statement::Kind::CreateDatabase) {
        error = "no database context";
        return false;
    }
    rbac::PermissionContext check_ctx = ctx;
    check_ctx.database = db_name;
    if (!auth_.check(*session_user_, check_ctx)) {
        error = "permission denied: requires " + perm_to_string(ctx.kind);
        return false;
    }
    return true;
}

sp::storage::Database* QueryEngine::resolve_db(const Statement& stmt, std::string& error) {
    (void)stmt;
    auto* db = catalog_.active_database();
    if (!db) error = "no database selected: USE database";
    return db;
}

bool QueryEngine::ensure_database(const std::optional<std::string>& db_name, std::string& error) {
    if (db_name) {
        const auto r = catalog_.use_database(*db_name);
        if (!sp::storage::is_ok(r)) {
            error = sp::storage::error_message(r);
            return false;
        }
    } else if (!catalog_.active_database()) {
        error = "no database selected: USE database";
        return false;
    }
    return true;
}

sp::storage::Table* QueryEngine::resolve_table(const QualifiedName& qn, std::string& error) {
    if (!ensure_database(qn.database, error)) return nullptr;
    auto* db = catalog_.active_database();
    auto* t = db->get_table(qn.name);
    if (!t) error = "table not found: " + qn.name;
    return t;
}

sp::storage::ColumnModifier QueryEngine::parse_modifiers(const ColumnSpec& col) {
    sp::storage::ColumnModifier m = col.modifiers;
    if (sp::storage::has_modifier(m, sp::storage::ColumnModifier::Indexed))
        m = m | sp::storage::ColumnModifier::NotNull;
    return m;
}

sp::storage::Value QueryEngine::literal_to_value(const Literal& lit, sp::storage::ColumnType type,
                                                 sp::storage::StringPool& pool,
                                                 std::string& error) {
    if (lit.is_null) return sp::storage::Value::make_null();
    if (type == sp::storage::ColumnType::Int) {
        if (!lit.is_int) {
            error = "expected integer value";
            return sp::storage::Value::make_null();
        }
        return sp::storage::Value::make_int(lit.i);
    }
    if (lit.is_int) {
        error = "expected string value";
        return sp::storage::Value::make_null();
    }
    return sp::storage::Value::make_string_ref(pool.intern(lit.s));
}

ExecutionResult QueryEngine::execute_statement(const Statement& stmt) {
    ExecutionResult res;
    std::string err;
    if (!authorize(stmt, err)) {
        res.error = err;
        return res;
    }

    switch (stmt.kind) {
        case Statement::Kind::Login: {
            if (!auth_.authenticate(stmt.username, stmt.password, err)) {
                res.error = err;
                return res;
            }
            session_user_ = stmt.username;
            jwt_token_ = jwt_.issue(stmt.username);
            res.ok = true;
            res.output = "{\"token\":\"" + json_escape(jwt_token_) + "\"}";
            return res;
        }
        case Statement::Kind::Logout:
            session_user_.reset();
            jwt_token_.clear();
            res.ok = true;
            res.output = "OK";
            return res;
        case Statement::Kind::Auth: {
            auto verified = jwt_.verify(stmt.jwt_token, err);
            if (!verified) {
                res.error = err;
                return res;
            }
            session_user_ = verified->subject;
            jwt_token_ = stmt.jwt_token;
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::CreateUser:
            if (!auth_.create_user(stmt.username, stmt.password, err)) {
                res.error = err;
                return res;
            }
            auth_.persist(err);
            res.ok = true;
            res.output = "OK";
            return res;
        case Statement::Kind::CreateGroup:
            if (!auth_.create_group(stmt.group_name, err)) {
                res.error = err;
                return res;
            }
            auth_.persist(err);
            res.ok = true;
            res.output = "OK";
            return res;
        case Statement::Kind::AddUserToGroup:
            if (!auth_.add_user_to_group(stmt.username, stmt.group_name, err)) {
                res.error = err;
                return res;
            }
            auth_.persist(err);
            res.ok = true;
            res.output = "OK";
            return res;
        case Statement::Kind::Grant:
        case Statement::Kind::Revoke: {
            const bool grant = stmt.kind == Statement::Kind::Grant;
            const bool ok =
                grant ? auth_.grant(stmt.permission, stmt.database_name, stmt.grant_table,
                                    stmt.grant_target, err)
                      : auth_.revoke(stmt.permission, stmt.database_name, stmt.grant_table,
                                     stmt.grant_target, err);
            if (!ok) {
                res.error = err;
                return res;
            }
            auth_.persist(err);
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::SetDefault:
            if (!auth_.set_default(stmt.permission, stmt.database_name, stmt.grant_table,
                                   stmt.grant_target, err)) {
                res.error = err;
                return res;
            }
            auth_.persist(err);
            res.ok = true;
            res.output = "OK";
            return res;
        case Statement::Kind::CreateDatabase: {
            auto r = catalog_.create_database(stmt.database_name);
            if (!sp::storage::is_ok(r)) {
                res.error = sp::storage::error_message(r);
                return res;
            }
            catalog_.persist();
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::DropDatabase: {
            auto r = catalog_.drop_database(stmt.database_name);
            if (!sp::storage::is_ok(r)) {
                res.error = sp::storage::error_message(r);
                return res;
            }
            catalog_.persist();
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::Use: {
            auto r = catalog_.use_database(stmt.database_name);
            if (!sp::storage::is_ok(r)) {
                res.error = sp::storage::error_message(r);
                return res;
            }
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::CreateTable: {
            auto* db = resolve_db(stmt, err);
            if (!db) {
                res.error = err;
                return res;
            }
            sp::storage::TableSchema schema;
            schema.table_name = stmt.table_name;
            for (const auto& c : stmt.columns) {
                sp::storage::ColumnDef def;
                def.name = c.name;
                def.type = c.type;
                def.modifiers = parse_modifiers(c);
                if (c.default_value) {
                    def.modifiers = def.modifiers | sp::storage::ColumnModifier::HasDefault;
                    def.default_value =
                        literal_to_value(*c.default_value, c.type, db->string_pool(), err);
                    if (!err.empty()) {
                        res.error = err;
                        return res;
                    }
                }
                schema.columns.push_back(std::move(def));
            }
            if (auto r = schema.intern_string_defaults(db->string_pool()); !sp::storage::is_ok(r)) {
                res.error = sp::storage::error_message(r);
                return res;
            }
            auto r = db->create_table(schema);
            if (!sp::storage::is_ok(r)) {
                res.error = sp::storage::error_message(r);
                return res;
            }
            catalog_.persist();
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::DropTable: {
            if (!ensure_database(stmt.qualified_table.database, err)) {
                res.error = err;
                return res;
            }
            auto* db = catalog_.active_database();
            auto r = db->drop_table(stmt.qualified_table.name);
            if (!sp::storage::is_ok(r)) {
                res.error = sp::storage::error_message(r);
                return res;
            }
            catalog_.persist();
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::Insert: {
            auto* table = resolve_table(stmt.qualified_table, err);
            if (!table) {
                res.error = err;
                return res;
            }
            const auto& schema = table->schema();
            for (const auto& row_lit : stmt.insert_rows) {
                std::vector<sp::storage::Value> row(schema.columns.size(),
                                                    sp::storage::Value::make_null());
                for (std::size_t i = 0; i < stmt.insert_columns.size(); ++i) {
                    const auto& col_name = stmt.insert_columns[i];
                    const int idx = schema.column_index(col_name);
                    if (idx < 0) {
                        res.error = "unknown column: " + col_name;
                        return res;
                    }
                    const auto& col = schema.columns[static_cast<std::size_t>(idx)];
                    row[static_cast<std::size_t>(idx)] =
                        literal_to_value(row_lit[i], col.type, table->string_pool(), err);
                    if (!err.empty()) {
                        res.error = err;
                        return res;
                    }
                }
                sp::storage::RowHandle h;
                auto r = table->insert_row(row, h);
                if (!sp::storage::is_ok(r)) {
                    res.error = sp::storage::error_message(r);
                    return res;
                }
            }
            catalog_.persist();
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::Update: {
            auto* table = resolve_table(stmt.qualified_table, err);
            if (!table) {
                res.error = err;
                return res;
            }
            std::vector<std::pair<uint64_t, std::vector<sp::storage::Value>>> rows;
            if (auto r = table->scan_rows(rows); !sp::storage::is_ok(r)) {
                res.error = sp::storage::error_message(r);
                return res;
            }
            for (const auto& [off, row] : rows) {
                if (stmt.where) {
                    bool pass = false;
                    if (!eval_predicate(*stmt.where, row, table->schema(), table->string_pool(),
                                        pass, err)) {
                        res.error = err;
                        return res;
                    }
                    if (!pass) continue;
                }
                std::vector<sp::storage::Value> updated = row;
                for (const auto& [col, lit] : stmt.assignments) {
                    const int idx = table->schema().column_index(col);
                    if (idx < 0) {
                        res.error = "unknown column: " + col;
                        return res;
                    }
                    updated[static_cast<std::size_t>(idx)] = literal_to_value(
                        lit, table->schema().columns[static_cast<std::size_t>(idx)].type,
                        table->string_pool(), err);
                    if (!err.empty()) {
                        res.error = err;
                        return res;
                    }
                }
                auto r = table->update_row(off, updated);
                if (!sp::storage::is_ok(r)) {
                    res.error = sp::storage::error_message(r);
                    return res;
                }
            }
            catalog_.persist();
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::Delete: {
            auto* table = resolve_table(stmt.qualified_table, err);
            if (!table) {
                res.error = err;
                return res;
            }
            std::vector<std::pair<uint64_t, std::vector<sp::storage::Value>>> rows;
            if (auto r = table->scan_rows(rows); !sp::storage::is_ok(r)) {
                res.error = sp::storage::error_message(r);
                return res;
            }
            for (const auto& [off, row] : rows) {
                if (stmt.where) {
                    bool pass = false;
                    if (!eval_predicate(*stmt.where, row, table->schema(), table->string_pool(),
                                        pass, err)) {
                        res.error = err;
                        return res;
                    }
                    if (!pass) continue;
                }
                auto r = table->delete_row(off, row);
                if (!sp::storage::is_ok(r)) {
                    res.error = sp::storage::error_message(r);
                    return res;
                }
            }
            catalog_.persist();
            res.ok = true;
            res.output = "OK";
            return res;
        }
        case Statement::Kind::Select: {
            auto* table = resolve_table(stmt.qualified_table, err);
            if (!table) {
                res.error = err;
                return res;
            }
            const auto& schema = table->schema();
            std::vector<std::pair<uint64_t, std::vector<sp::storage::Value>>> rows;
            IndexHint hint;
            extract_index_hint(stmt.where.get(), schema, table->string_pool(), hint, err);
            if (!err.empty()) {
                res.error = err;
                return res;
            }
            if (hint.usable && hint.mode == IndexHint::Mode::Eq) {
                auto offs = table->lookup_by_index(hint.column, hint.lo);
                for (uint64_t off : offs) {
                    std::vector<sp::storage::Value> row;
                    if (!sp::storage::is_ok(table->get_row(off, row))) continue;
                    rows.emplace_back(off, std::move(row));
                }
            } else if (hint.usable && hint.mode == IndexHint::Mode::Range) {
                auto offs = table->lookup_range(hint.column, hint.lo, hint.hi);
                for (uint64_t off : offs) {
                    std::vector<sp::storage::Value> row;
                    if (!sp::storage::is_ok(table->get_row(off, row))) continue;
                    rows.emplace_back(off, std::move(row));
                }
            } else {
                if (auto r = table->scan_rows(rows); !sp::storage::is_ok(r)) {
                    res.error = sp::storage::error_message(r);
                    return res;
                }
            }

            bool has_agg = false;
            for (const auto& item : stmt.select_list) {
                if (item.kind == SelectItem::Kind::Aggregate) has_agg = true;
            }

            if (has_agg) {
                std::map<std::string, std::string> agg_row;
                for (const auto& item : stmt.select_list) {
                    if (item.kind == SelectItem::Kind::All) continue;
                    const std::string out_name =
                        item.alias.empty() ? item.column : item.alias;
                    const int idx = schema.column_index(item.column);
                    if (idx < 0) {
                        res.error = "unknown column: " + item.column;
                        return res;
                    }
                    int64_t count = 0, sum = 0;
                    double sum_d = 0;
                    for (const auto& [_, row] : rows) {
                        if (stmt.where) {
                            bool pass = false;
                            if (!eval_predicate(*stmt.where, row, schema, table->string_pool(),
                                                pass, err)) {
                                res.error = err;
                                return res;
                            }
                            if (!pass) continue;
                        }
                        const auto& v = row[static_cast<std::size_t>(idx)];
                        if (v.is_null()) continue;
                        ++count;
                        if (v.i) {
                            sum += *v.i;
                            sum_d += static_cast<double>(*v.i);
                        }
                    }
                    std::string val;
                    if (item.agg == AggregateFn::Count) val = std::to_string(count);
                    else if (item.agg == AggregateFn::Sum) val = std::to_string(sum);
                    else if (item.agg == AggregateFn::Avg)
                        val = count ? std::to_string(sum_d / count) : "0";
                    agg_row[out_name] = val;
                }
                res.ok = true;
                res.output = json_array({json_row(agg_row)});
                return res;
            }

            std::vector<std::string> json_rows;
            for (const auto& [_, row] : rows) {
                if (stmt.where) {
                    bool pass = false;
                    if (!eval_predicate(*stmt.where, row, schema, table->string_pool(), pass,
                                        err)) {
                        res.error = err;
                        return res;
                    }
                    if (!pass) continue;
                }
                std::map<std::string, std::string> obj;
                for (const auto& item : stmt.select_list) {
                    if (item.kind == SelectItem::Kind::All) {
                        for (std::size_t ci = 0; ci < schema.columns.size(); ++ci) {
                            obj[schema.columns[ci].name] =
                                value_to_json(row[ci], table->string_pool());
                        }
                    } else if (item.kind == SelectItem::Kind::Column) {
                        const int idx = schema.column_index(item.column);
                        if (idx < 0) {
                            res.error = "unknown column: " + item.column;
                            return res;
                        }
                        const std::string key = item.alias.empty() ? item.column : item.alias;
                        obj[key] = value_to_json(row[static_cast<std::size_t>(idx)],
                                                 table->string_pool());
                    }
                }
                json_rows.push_back(json_row(obj));
            }
            res.ok = true;
            res.output = json_array(json_rows);
            return res;
        }
    }
    res.error = "unhandled statement";
    return res;
}

}  // namespace sp::query
