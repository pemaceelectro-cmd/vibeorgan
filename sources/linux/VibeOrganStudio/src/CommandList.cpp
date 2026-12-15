#include "CommandList.h"

#include <cstring>
#include <stdexcept>

namespace studio {
namespace {
bool space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

bool special(char c) {
    return space(c) || std::strchr("{}[]$;\"\\", c) != nullptr;
}

// Braces keep an element as is when its own braces balance and it has no backslash.
bool braceable(const std::string& item) {
    int depth = 0;
    for (char c : item) {
        if (c == '\\')
            return false;
        if (c == '{')
            ++depth;
        else if (c == '}' && --depth < 0)
            return false;
    }
    return depth == 0;
}

char unescape(char c) {
    switch (c) {
    case 'n':
        return '\n';
    case 't':
        return '\t';
    case 'r':
        return '\r';
    case 'v':
        return '\v';
    case 'f':
        return '\f';
    default:
        return c;
    }
}
}

std::string joinList(const std::vector<std::string>& items) {
    std::string out;
    for (const auto& item : items) {
        if (!out.empty())
            out += ' ';
        bool plain = !item.empty() && item[0] != '#';
        for (char c : item)
            plain = plain && !special(c);
        if (plain) {
            out += item;
        } else if (braceable(item)) {
            out += '{' + item + '}';
        } else {
            for (char c : item) {
                if (c == '\n')
                    out += "\\n";
                else if (c == '\t')
                    out += "\\t";
                else if (c == '\r')
                    out += "\\r";
                else {
                    if (special(c) || c == '#')
                        out += '\\';
                    out += c;
                }
            }
        }
    }
    return out;
}

std::vector<std::string> splitList(const std::string& text) {
    std::vector<std::string> items;
    std::size_t i = 0;
    const std::size_t n = text.size();
    while (true) {
        while (i < n && space(text[i]))
            ++i;
        if (i >= n)
            break;
        std::string item;
        if (text[i] == '{') {
            int depth = 1;
            ++i;
            while (i < n) {
                const char c = text[i];
                if (c == '\\' && i + 1 < n) {
                    item += c;
                    item += text[i + 1];
                    i += 2;
                    continue;
                }
                if (c == '{')
                    ++depth;
                else if (c == '}' && --depth == 0)
                    break;
                item += c;
                ++i;
            }
            if (i >= n)
                throw std::runtime_error("Unmatched open brace in list");
            ++i;
            if (i < n && !space(text[i]))
                throw std::runtime_error("List element in braces followed by extra characters");
        } else if (text[i] == '"') {
            ++i;
            while (i < n && text[i] != '"') {
                if (text[i] == '\\' && i + 1 < n) {
                    item += unescape(text[i + 1]);
                    i += 2;
                } else {
                    item += text[i++];
                }
            }
            if (i >= n)
                throw std::runtime_error("Unmatched open quote in list");
            ++i;
        } else {
            while (i < n && !space(text[i])) {
                if (text[i] == '\\' && i + 1 < n) {
                    item += unescape(text[i + 1]);
                    i += 2;
                } else {
                    item += text[i++];
                }
            }
        }
        items.push_back(std::move(item));
    }
    return items;
}
}
