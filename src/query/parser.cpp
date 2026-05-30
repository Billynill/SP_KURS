#include "query/parser.hpp"

#include <algorithm>
#include <cctype>

namespace sp::query {
namespace {

std::string upper_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

CompareOp token_to_cmp(TokenKind k) {
    switch (k) {
        case TokenKind::Eq: return CompareOp::Eq;
        case TokenKind::Ne: return CompareOp::Ne;
        case TokenKind::Lt: return CompareOp::Lt;
        case TokenKind::Gt: return CompareOp::Gt;
        case TokenKind::Le: return CompareOp::Le;
        case TokenKind::Ge: return CompareOp::Ge;
        default: return CompareOp::Eq;
    }
}

}  // namespace

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

const Token& Parser::peek() const { return tokens_[pos_]; }
const Token& Parser::previous() const { return tokens_[pos_ - 1]; }
bool Parser::at_end() const { return peek().kind == TokenKind::End; }
bool Parser::check(TokenKind k) const { return !at_end() && peek().kind == k; }
bool Parser::match(TokenKind k) {
    if (check(k)) {
        advance();
        return true;
    }
    return false;
}
const Token& Parser::advance() {
    if (!at_end()) ++pos_;
    return previous();
}
bool Parser::expect(TokenKind k, const char* what, std::string& error) {
    if (match(k)) return true;
    error = std::string("expected ") + what + " at line " + std::to_string(peek().line);
    return false;
}

bool Parser::parse_identifier(std::string& out, std::string& error) {
    if (!check(TokenKind::Identifier)) {
        error = "expected identifier at line " + std::to_string(peek().line);
        return false;
    }
    out = advance().text;
    return true;
}

bool Parser::parse_literal(Literal& out, std::string& error) {
    if (match(TokenKind::KwNull)) {
        out = Literal{.is_null = true};
        return true;
    }
    if (check(TokenKind::IntLit)) {
        out = Literal{.is_int = true, .i = advance().int_value};
        return true;
    }
    if (check(TokenKind::StringLit)) {
        out = Literal{.is_int = false, .s = advance().text};
        return true;
    }
    if (check(TokenKind::Identifier)) {
        out = Literal{.is_int = false, .s = advance().text};
        return true;
    }
    error = "expected literal at line " + std::to_string(peek().line);
    return false;
}

bool Parser::parse_qualified_name(QualifiedName& out, std::string& error) {
    if (!parse_identifier(out.name, error)) return false;
    if (match(TokenKind::Dot)) {
        out.database = out.name;
        if (!parse_identifier(out.name, error)) return false;
    }
    return true;
}

bool Parser::parse_column_spec(ColumnSpec& out, std::string& error) {
    if (!parse_identifier(out.name, error)) return false;
    if (match(TokenKind::KwInt)) {
        out.type = sp::storage::ColumnType::Int;
    } else if (match(TokenKind::KwString)) {
        out.type = sp::storage::ColumnType::String;
    } else {
        error = "expected INT or STRING type at line " + std::to_string(peek().line);
        return false;
    }
    while (true) {
        if (match(TokenKind::KwNot)) {
            if (!expect(TokenKind::KwNull, "NULL", error)) return false;
            out.modifiers = out.modifiers | sp::storage::ColumnModifier::NotNull;
        } else if (match(TokenKind::KwIndexed)) {
            out.modifiers = out.modifiers | sp::storage::ColumnModifier::Indexed;
        } else if (match(TokenKind::KwDefault)) {
            Literal lit;
            if (!parse_literal(lit, error)) return false;
            out.modifiers = out.modifiers | sp::storage::ColumnModifier::HasDefault;
            out.default_value = lit;
        } else {
            break;
        }
    }
    return true;
}

bool Parser::parse_primary(std::unique_ptr<Expr>& out, std::string& error) {
    if (match(TokenKind::LParen)) {
        if (!parse_expr(out, error)) return false;
        return expect(TokenKind::RParen, ")", error);
    }
    if (check(TokenKind::Identifier)) {
        out = std::make_unique<Expr>(make_column(advance().text));
        return true;
    }
    Literal lit;
    if (!parse_literal(lit, error)) return false;
    out = std::make_unique<Expr>(make_literal(std::move(lit)));
    return true;
}

bool Parser::parse_cmp_expr(std::unique_ptr<Expr>& out, std::string& error) {
    if (!parse_primary(out, error)) return false;
    if (match(TokenKind::KwBetween)) {
        BinaryExpr b;
        b.op = BinaryExpr::Op::Between;
        b.left = std::move(out);
        b.right = std::make_unique<Expr>();
        if (!parse_primary(b.right, error)) return false;
        if (!expect(TokenKind::KwAnd, "AND", error)) return false;
        b.between_hi = std::make_unique<Expr>();
        if (!parse_primary(b.between_hi, error)) return false;
        out = std::make_unique<Expr>(make_binary(std::move(b)));
        return true;
    }
    if (match(TokenKind::KwLike)) {
        BinaryExpr b;
        b.op = BinaryExpr::Op::Like;
        b.left = std::move(out);
        b.right = std::make_unique<Expr>();
        if (!parse_primary(b.right, error)) return false;
        out = std::make_unique<Expr>(make_binary(std::move(b)));
        return true;
    }
    if (check(TokenKind::Eq) || check(TokenKind::Ne) || check(TokenKind::Lt) ||
        check(TokenKind::Gt) || check(TokenKind::Le) || check(TokenKind::Ge)) {
        BinaryExpr b;
        b.op = BinaryExpr::Op::Cmp;
        b.cmp = token_to_cmp(advance().kind);
        b.left = std::move(out);
        b.right = std::make_unique<Expr>();
        if (!parse_primary(b.right, error)) return false;
        out = std::make_unique<Expr>(make_binary(std::move(b)));
    }
    return true;
}

bool Parser::parse_and_expr(std::unique_ptr<Expr>& out, std::string& error) {
    if (!parse_cmp_expr(out, error)) return false;
    while (match(TokenKind::KwAnd)) {
        BinaryExpr b;
        b.op = BinaryExpr::Op::And;
        b.left = std::move(out);
        b.right = std::make_unique<Expr>();
        if (!parse_cmp_expr(b.right, error)) return false;
        out = std::make_unique<Expr>(make_binary(std::move(b)));
    }
    return true;
}

bool Parser::parse_or_expr(std::unique_ptr<Expr>& out, std::string& error) {
    if (!parse_and_expr(out, error)) return false;
    while (match(TokenKind::KwOr)) {
        BinaryExpr b;
        b.op = BinaryExpr::Op::Or;
        b.left = std::move(out);
        b.right = std::make_unique<Expr>();
        if (!parse_and_expr(b.right, error)) return false;
        out = std::make_unique<Expr>(make_binary(std::move(b)));
    }
    return true;
}

bool Parser::parse_expr(std::unique_ptr<Expr>& out, std::string& error) {
    return parse_or_expr(out, error);
}

bool Parser::parse_select_list(std::vector<SelectItem>& out, std::string& error) {
    if (match(TokenKind::Star)) {
        out.push_back(SelectItem{.kind = SelectItem::Kind::All});
        return true;
    }
    do {
        SelectItem item;
        if (match(TokenKind::KwSum)) {
            item.kind = SelectItem::Kind::Aggregate;
            item.agg = AggregateFn::Sum;
            if (!expect(TokenKind::LParen, "(", error)) return false;
            if (!parse_identifier(item.column, error)) return false;
            if (!expect(TokenKind::RParen, ")", error)) return false;
        } else if (match(TokenKind::KwCount)) {
            item.kind = SelectItem::Kind::Aggregate;
            item.agg = AggregateFn::Count;
            if (!expect(TokenKind::LParen, "(", error)) return false;
            if (!parse_identifier(item.column, error)) return false;
            if (!expect(TokenKind::RParen, ")", error)) return false;
        } else if (match(TokenKind::KwAvg)) {
            item.kind = SelectItem::Kind::Aggregate;
            item.agg = AggregateFn::Avg;
            if (!expect(TokenKind::LParen, "(", error)) return false;
            if (!parse_identifier(item.column, error)) return false;
            if (!expect(TokenKind::RParen, ")", error)) return false;
        } else {
            item.kind = SelectItem::Kind::Column;
            if (!parse_identifier(item.column, error)) return false;
        }
        if (match(TokenKind::KwAs)) {
            if (!parse_identifier(item.alias, error)) return false;
        }
        out.push_back(std::move(item));
    } while (match(TokenKind::Comma));
    return true;
}

bool Parser::parse_create_database(Statement& out, std::string& error) {
    out.kind = Statement::Kind::CreateDatabase;
    return parse_identifier(out.database_name, error);
}

bool Parser::parse_drop_database(Statement& out, std::string& error) {
    out.kind = Statement::Kind::DropDatabase;
    return parse_identifier(out.database_name, error);
}

bool Parser::parse_use(Statement& out, std::string& error) {
    out.kind = Statement::Kind::Use;
    return parse_identifier(out.database_name, error);
}

bool Parser::parse_create_table(Statement& out, std::string& error) {
    out.kind = Statement::Kind::CreateTable;
    if (!parse_identifier(out.table_name, error)) return false;
    if (!expect(TokenKind::LParen, "(", error)) return false;
    do {
        ColumnSpec col;
        if (!parse_column_spec(col, error)) return false;
        out.columns.push_back(std::move(col));
    } while (match(TokenKind::Comma));
    return expect(TokenKind::RParen, ")", error);
}

bool Parser::parse_drop_table(Statement& out, std::string& error) {
    out.kind = Statement::Kind::DropTable;
    if (!parse_qualified_name(out.qualified_table, error)) return false;
    out.table_name = out.qualified_table.name;
    return true;
}

bool Parser::parse_insert(Statement& out, std::string& error) {
    out.kind = Statement::Kind::Insert;
    if (!parse_qualified_name(out.qualified_table, error)) return false;
    out.table_name = out.qualified_table.name;
    if (!expect(TokenKind::LParen, "(", error)) return false;
    do {
        std::string col;
        if (!parse_identifier(col, error)) return false;
        out.insert_columns.push_back(std::move(col));
    } while (match(TokenKind::Comma));
    if (!expect(TokenKind::RParen, ")", error)) return false;
    do {
        if (!expect(TokenKind::KwValue, "VALUE", error)) return false;
        if (!expect(TokenKind::LParen, "(", error)) return false;
        std::vector<Literal> row;
        do {
            Literal lit;
            if (!parse_literal(lit, error)) return false;
            row.push_back(std::move(lit));
        } while (match(TokenKind::Comma));
        if (!expect(TokenKind::RParen, ")", error)) return false;
        out.insert_rows.push_back(std::move(row));
    } while (match(TokenKind::Comma));
    return true;
}

bool Parser::parse_update(Statement& out, std::string& error) {
    out.kind = Statement::Kind::Update;
    if (!parse_qualified_name(out.qualified_table, error)) return false;
    out.table_name = out.qualified_table.name;
    if (!expect(TokenKind::KwSet, "SET", error)) return false;
    do {
        std::string col;
        Literal lit;
        if (!parse_identifier(col, error)) return false;
        if (!expect(TokenKind::Eq, "==", error)) return false;
        if (!parse_literal(lit, error)) return false;
        out.assignments.emplace_back(std::move(col), std::move(lit));
    } while (match(TokenKind::Comma));
    if (match(TokenKind::KwWhere)) {
        if (!parse_expr(out.where, error)) return false;
    }
    return true;
}

bool Parser::parse_delete(Statement& out, std::string& error) {
    out.kind = Statement::Kind::Delete;
    if (!expect(TokenKind::KwFrom, "FROM", error)) return false;
    if (!parse_qualified_name(out.qualified_table, error)) return false;
    out.table_name = out.qualified_table.name;
    if (match(TokenKind::KwWhere)) {
        if (!parse_expr(out.where, error)) return false;
    }
    return true;
}

bool Parser::parse_select(Statement& out, std::string& error) {
    out.kind = Statement::Kind::Select;
    if (!parse_select_list(out.select_list, error)) return false;
    if (!expect(TokenKind::KwFrom, "FROM", error)) return false;
    if (!parse_qualified_name(out.qualified_table, error)) return false;
    if (match(TokenKind::KwWhere)) {
        if (!parse_expr(out.where, error)) return false;
    }
    return true;
}

bool Parser::parse_login(Statement& out, std::string& error) {
    out.kind = Statement::Kind::Login;
    if (!parse_identifier(out.username, error)) return false;
    if (!expect(TokenKind::KwPassword, "PASSWORD", error)) return false;
    Literal lit;
    if (!parse_literal(lit, error)) return false;
    if (!lit.is_int && !lit.is_null) out.password = lit.s;
    else {
        error = "password must be string";
        return false;
    }
    return true;
}

bool Parser::parse_auth(Statement& out, std::string& error) {
    out.kind = Statement::Kind::Auth;
    Literal lit;
    if (!parse_literal(lit, error)) return false;
    if (lit.is_null || lit.is_int) {
        error = "token must be string";
        return false;
    }
    out.jwt_token = lit.s;
    return true;
}

bool Parser::parse_create_user(Statement& out, std::string& error) {
    out.kind = Statement::Kind::CreateUser;
    if (!parse_identifier(out.username, error)) return false;
    if (!expect(TokenKind::KwPassword, "PASSWORD", error)) return false;
    Literal lit;
    if (!parse_literal(lit, error)) return false;
    out.password = lit.s;
    return true;
}

bool Parser::parse_create_group(Statement& out, std::string& error) {
    out.kind = Statement::Kind::CreateGroup;
    return parse_identifier(out.group_name, error);
}

bool Parser::parse_add_user_to_group(Statement& out, std::string& error) {
    out.kind = Statement::Kind::AddUserToGroup;
    if (!expect(TokenKind::KwUser, "USER", error)) return false;
    if (!parse_identifier(out.username, error)) return false;
    if (!expect(TokenKind::KwTo, "TO", error)) return false;
    if (!expect(TokenKind::KwGroup, "GROUP", error)) return false;
    return parse_identifier(out.group_name, error);
}

bool Parser::parse_permission(PermissionKind& out, std::string& error) {
    if (match(TokenKind::KwRead)) {
        out = PermissionKind::Read;
        return true;
    }
    if (match(TokenKind::KwWrite)) {
        out = PermissionKind::Write;
        return true;
    }
    if (match(TokenKind::KwDrop)) {
        if (match(TokenKind::KwTable)) {
            out = PermissionKind::DropTable;
            return true;
        }
        if (match(TokenKind::KwDatabase)) {
            out = PermissionKind::DropDatabase;
            return true;
        }
    }
    if (match(TokenKind::KwCreate)) {
        if (match(TokenKind::KwTable)) {
            out = PermissionKind::CreateTable;
            return true;
        }
    }
    if (peek().kind == TokenKind::Identifier) {
        const std::string id = upper_copy(peek().text);
        if (id == "CREATE_TABLE") {
            advance();
            out = PermissionKind::CreateTable;
            return true;
        }
        if (id == "DROP_TABLE") {
            advance();
            out = PermissionKind::DropTable;
            return true;
        }
        if (id == "DROP_DATABASE") {
            advance();
            out = PermissionKind::DropDatabase;
            return true;
        }
    }
    error = "unknown permission at line " + std::to_string(peek().line);
    return false;
}

bool Parser::parse_set_default(Statement& out, std::string& error) {
    out.kind = Statement::Kind::SetDefault;
    if (!parse_permission(out.permission, error)) return false;
    if (!expect(TokenKind::KwOn, "ON", error)) return false;
    QualifiedName qn;
    if (!parse_qualified_name(qn, error)) return false;
    if (qn.database) {
        out.database_name = *qn.database;
        out.grant_table = qn.name;
    } else {
        out.database_name = qn.name;
    }
    if (!expect(TokenKind::KwFor, "FOR", error)) return false;
    if (match(TokenKind::KwUser)) {
        out.grant_target.is_group = false;
    } else if (match(TokenKind::KwGroup)) {
        out.grant_target.is_group = true;
    } else {
        error = "expected USER or GROUP";
        return false;
    }
    return parse_identifier(out.grant_target.name, error);
}

bool Parser::parse_grant(Statement& out, bool revoke, std::string& error) {
    out.kind = revoke ? Statement::Kind::Revoke : Statement::Kind::Grant;
    if (!parse_permission(out.permission, error)) return false;
    if (!expect(TokenKind::KwOn, "ON", error)) return false;
    QualifiedName qn;
    if (!parse_qualified_name(qn, error)) return false;
    if (qn.database) {
        out.database_name = *qn.database;
        out.grant_table = qn.name;
    } else {
        out.database_name = qn.name;
    }
    if (!expect(TokenKind::KwTo, "TO", error)) return false;
    if (match(TokenKind::KwUser)) {
        out.grant_target.is_group = false;
    } else if (match(TokenKind::KwGroup)) {
        out.grant_target.is_group = true;
    } else {
        error = "expected USER or GROUP";
        return false;
    }
    return parse_identifier(out.grant_target.name, error);
}

bool Parser::parse_statement(Statement& out, std::string& error) {
    if (match(TokenKind::KwCreate)) {
        if (match(TokenKind::KwDatabase)) return parse_create_database(out, error);
        if (match(TokenKind::KwTable)) return parse_create_table(out, error);
        if (match(TokenKind::KwUser)) return parse_create_user(out, error);
        if (match(TokenKind::KwGroup)) return parse_create_group(out, error);
        error = "unknown CREATE statement";
        return false;
    }
    if (match(TokenKind::KwDrop)) {
        if (match(TokenKind::KwDatabase)) return parse_drop_database(out, error);
        if (match(TokenKind::KwTable)) return parse_drop_table(out, error);
        error = "unknown DROP statement";
        return false;
    }
    if (match(TokenKind::KwUse)) return parse_use(out, error);
    if (match(TokenKind::KwInsert)) {
        if (!expect(TokenKind::KwInto, "INTO", error)) return false;
        return parse_insert(out, error);
    }
    if (match(TokenKind::KwUpdate)) return parse_update(out, error);
    if (match(TokenKind::KwDelete)) return parse_delete(out, error);
    if (match(TokenKind::KwSelect)) return parse_select(out, error);
    if (match(TokenKind::KwLogin)) return parse_login(out, error);
    if (match(TokenKind::KwLogout)) {
        out.kind = Statement::Kind::Logout;
        return true;
    }
    if (match(TokenKind::KwAuth)) return parse_auth(out, error);
    if (match(TokenKind::KwGrant)) return parse_grant(out, false, error);
    if (match(TokenKind::KwRevoke)) return parse_grant(out, true, error);
    if (match(TokenKind::KwSet)) {
        if (match(TokenKind::KwDefault)) return parse_set_default(out, error);
        error = "unknown SET statement";
        return false;
    }
    if (match(TokenKind::KwAdd)) {
        return parse_add_user_to_group(out, error);
    }
    error = "unknown statement at line " + std::to_string(peek().line);
    return false;
}

bool Parser::parse_script(Script& out, std::string& error) {
    while (!at_end()) {
        Statement stmt;
        if (!parse_statement(stmt, error)) return false;
        out.statements.push_back(std::move(stmt));
        if (!expect(TokenKind::Semicolon, ";", error)) return false;
    }
    return true;
}

}  // namespace sp::query
