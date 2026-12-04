#include "Create_projeto/util.hpp"

#include <cctype>
#include <unordered_set>

namespace Create_projeto::util {

std::string trim(std::string_view value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return std::string(value.substr(first, last - first + 1));
}

std::vector<std::string> split(std::string_view value, char separator)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= value.size()) {
        const auto end = value.find(separator, start);
        auto part = trim(value.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
        if (!part.empty()) parts.push_back(std::move(part));
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return parts;
}

std::vector<std::string> words(std::string_view value)
{
    std::vector<std::string> result;
    std::string current;
    for (char c : value) {
        if (c == ' ' || c == '\t') {
            if (!current.empty()) result.push_back(std::move(current));
            current.clear();
        }
        else {
            current += c;
        }
    }
    if (!current.empty()) result.push_back(std::move(current));
    return result;
}

std::string lower(std::string_view value)
{
    std::string result(value);
    for (auto& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

bool hasLineBreak(std::string_view value) { return value.find_first_of("\r\n") != std::string_view::npos; }

std::vector<std::string> normalizeList(const std::vector<std::string>& values)
{
    std::vector<std::string> result;
    std::unordered_set<std::string> seen;
    for (const auto& raw : values) {
        auto value = trim(raw);
        if (value.empty() || !seen.insert(value).second) continue;
        result.push_back(std::move(value));
    }
    return result;
}

std::string joinAlternatives(const std::vector<std::string>& values)
{
    std::string result;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) result += i + 1 == values.size() ? " ou " : ", ";
        result += values[i];
    }
    return result;
}

} // namespace Create_projeto::util
