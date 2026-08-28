#include "token.hpp"
#include <cctype>

std::vector<Token> tokenize(const std::string& input) {
    std::vector<Token> tokens;
    size_t i = 0, n = input.size();

    auto isIdentChar = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '-';
    };

    while (i < n) {
        char c = input[i];
        if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }

        // Quoted string literal (single or double quotes)
        if (c == '\'' || c == '"') {
            char quote = c;
            std::string val;
            ++i;
            bool closed = false;
            while (i < n) {
                if (input[i] == quote) {
                    if (i + 1 < n && input[i + 1] == quote) {
                        val += quote;
                        i += 2;
                        continue;
                    }
                    ++i;
                    closed = true;
                    break;
                }
                val += input[i];
                ++i;
            }
            if (!closed) throw ParseError("Unterminated string literal");
            tokens.push_back({val, true});
            continue;
        }

        // Multi-char operators
        if (c == '!' && i + 1 < n && input[i + 1] == '=') { tokens.push_back({"!=", false}); i += 2; continue; }
        if (c == '<' && i + 1 < n && input[i + 1] == '=') { tokens.push_back({"<=", false}); i += 2; continue; }
        if (c == '>' && i + 1 < n && input[i + 1] == '=') { tokens.push_back({">=", false}); i += 2; continue; }

        // Single-char punctuation / operators
        if (c == '(' || c == ')' || c == ',' || c == '=' || c == '<' || c == '>' || c == '*' || c == ';') {
            tokens.push_back({std::string(1, c), false});
            ++i;
            continue;
        }

        // Identifier / keyword / number
        if (isIdentChar(c)) {
            std::string val;
            while (i < n && isIdentChar(input[i])) { val += input[i]; ++i; }
            tokens.push_back({val, false});
            continue;
        }

        throw ParseError(std::string("Unexpected character: '") + c + "'");
    }
    return tokens;
}
