#pragma once
// ============================================================================
// token.hpp - lexer for the SQL-like command language.
// ============================================================================

#include <string>
#include <vector>
#include <stdexcept>

struct Token {
    std::string text;
    bool quoted = false; // true if this token came from a quoted string literal
};

class ParseError : public std::runtime_error {
public:
    explicit ParseError(const std::string& msg) : std::runtime_error(msg) {}
};

// Splits a command line into tokens. Quoted strings (single or double
// quotes) are kept together as one token with quoted=true; doubled quotes
// inside a literal are unescaped (e.g. "he said ""hi""" -> he said "hi").
std::vector<Token> tokenize(const std::string& input);
