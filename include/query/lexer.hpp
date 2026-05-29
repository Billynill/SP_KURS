#pragma once

#include "query/token.hpp"

#include <string>
#include <vector>

namespace sp::query {

class Lexer {
public:
    explicit Lexer(std::string source);

    std::vector<Token> tokenize(std::string& error);

private:
    std::string src_;
    std::size_t pos_ = 0;
    std::size_t line_ = 1;
    std::size_t col_ = 1;

    bool at_end() const;
    char peek() const;
    char advance();
    void skip_ws_and_comments();
    Token make_token(TokenKind kind, std::string text = {});
};

}  // namespace sp::query
