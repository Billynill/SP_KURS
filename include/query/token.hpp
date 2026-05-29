#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace sp::query {

enum class TokenKind {
    End,
    Identifier,
    StringLit,
    IntLit,
    Star,
    Comma,
    Semicolon,
    Dot,
    LParen,
    RParen,
    Eq,
    Ne,
    Lt,
    Gt,
    Le,
    Ge,
    // keywords resolved at lex time
    KwCreate,
    KwDrop,
    KwUse,
    KwDatabase,
    KwTable,
    KwInsert,
    KwInto,
    KwValue,
    KwUpdate,
    KwSet,
    KwDelete,
    KwFrom,
    KwSelect,
    KwWhere,
    KwAs,
    KwNot,
    KwNull,
    KwIndexed,
    KwDefault,
    KwBetween,
    KwLike,
    KwAnd,
    KwOr,
    KwInt,
    KwString,
    KwSum,
    KwCount,
    KwAvg,
    // RBAC / session
    KwLogin,
    KwLogout,
    KwPassword,
    KwUser,
    KwGroup,
    KwGrant,
    KwRevoke,
    KwTo,
    KwOn,
    KwRead,
    KwWrite,
    KwAuth,
    KwAdd,
    KwFor,
};

struct Token {
    TokenKind kind = TokenKind::End;
    std::string text;
    int64_t int_value = 0;
    std::size_t line = 1;
    std::size_t column = 1;
};

}  // namespace sp::query
