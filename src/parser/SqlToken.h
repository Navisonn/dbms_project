#pragma once

#include <string>

// Низкоуровневый токен SQL-запроса.
// Это не готовый парсер из библиотеки: токенизация написана вручную,
// чтобы на защите можно было показать, как запрос превращается в поток токенов.
enum class SqlTokenKind {
    End,
    Identifier,
    Number,
    StringLiteral,
    Keyword,
    Operator,
    Comma,
    Dot,
    Pipe,
    Star,
    LeftParen,
    RightParen,
    Semicolon,
    Unknown
};

struct SqlToken {
    SqlTokenKind kind = SqlTokenKind::Unknown;
    std::string text;
    std::size_t position = 0;
    int line = 1;
    int column = 1;

    SqlToken() = default;
    SqlToken(SqlTokenKind k, const std::string& t, std::size_t p, int l, int c)
        : kind(k), text(t), position(p), line(l), column(c) {}
};
