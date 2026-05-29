#pragma once

#include "query/ast.hpp"
#include "query/token.hpp"

#include <string>
#include <vector>

namespace sp::query {

class Parser {
public:
    explicit Parser(std::vector<Token> tokens);

    bool parse_script(Script& out, std::string& error);

private:
    std::vector<Token> tokens_;
    std::size_t pos_ = 0;

    const Token& peek() const;
    const Token& previous() const;
    bool at_end() const;
    bool check(TokenKind k) const;
    bool match(TokenKind k);
    const Token& advance();
    bool expect(TokenKind k, const char* what, std::string& error);

    bool parse_statement(Statement& out, std::string& error);
    bool parse_create_database(Statement& out, std::string& error);
    bool parse_drop_database(Statement& out, std::string& error);
    bool parse_use(Statement& out, std::string& error);
    bool parse_create_table(Statement& out, std::string& error);
    bool parse_drop_table(Statement& out, std::string& error);
    bool parse_insert(Statement& out, std::string& error);
    bool parse_update(Statement& out, std::string& error);
    bool parse_delete(Statement& out, std::string& error);
    bool parse_select(Statement& out, std::string& error);
    bool parse_login(Statement& out, std::string& error);
    bool parse_auth(Statement& out, std::string& error);
    bool parse_create_user(Statement& out, std::string& error);
    bool parse_create_group(Statement& out, std::string& error);
    bool parse_add_user_to_group(Statement& out, std::string& error);
    bool parse_grant(Statement& out, bool revoke, std::string& error);
    bool parse_set_default(Statement& out, std::string& error);

    bool parse_qualified_name(QualifiedName& out, std::string& error);
    bool parse_identifier(std::string& out, std::string& error);
    bool parse_literal(Literal& out, std::string& error);
    bool parse_column_spec(ColumnSpec& out, std::string& error);
    bool parse_select_list(std::vector<SelectItem>& out, std::string& error);
    bool parse_expr(std::unique_ptr<Expr>& out, std::string& error);
    bool parse_or_expr(std::unique_ptr<Expr>& out, std::string& error);
    bool parse_and_expr(std::unique_ptr<Expr>& out, std::string& error);
    bool parse_cmp_expr(std::unique_ptr<Expr>& out, std::string& error);
    bool parse_primary(std::unique_ptr<Expr>& out, std::string& error);
    bool parse_permission(PermissionKind& out, std::string& error);
};

}  // namespace sp::query
