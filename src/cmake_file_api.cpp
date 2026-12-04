// Leitura da CMake File API (codemodel-v2) para localizar o executável a executar.

#include "Create_projeto/cmake_file_api.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace Create_projeto {
namespace fs = std::filesystem;
namespace {

std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("não foi possível ler " + path.string());
    return {std::istreambuf_iterator<char>(in), {}};
}

// Leitor JSON interno: apenas para respostas locais da CMake File API.
struct Json {
    std::string value;
    std::map<std::string, Json> object;
    std::vector<Json> array;
    const Json& at(const std::string& key) const {
        auto it = object.find(key);
        if (it == object.end()) throw std::runtime_error("resposta CMake sem campo " + key);
        return it->second;
    }
};
class Parser {
    std::string text;
    std::size_t pos{};
    char peek() { while (pos < text.size() && std::isspace(static_cast<unsigned char>(text[pos]))) ++pos; return pos < text.size() ? text[pos] : '\0'; }
    void expect(char ch) { if (peek() != ch) throw std::runtime_error("JSON inválido na resposta CMake"); ++pos; }
    std::string string() {
        expect('"');
        std::string out;
        while (pos < text.size()) {
            char c = text[pos++];
            if (c == '"') return out;
            if (c != '\\') { out += c; continue; }
            if (pos == text.size()) break;
            c = text[pos++];
            switch (c) {
                case '"': case '\\': case '/': out += c; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    if (pos + 4 > text.size()) throw std::runtime_error("escape JSON incompleto");
                    auto code = static_cast<unsigned>(std::stoul(text.substr(pos, 4), nullptr, 16)); pos += 4;
                    if (code < 128) out += static_cast<char>(code);
                    else if (code < 2048) { out += static_cast<char>(192 | (code >> 6)); out += static_cast<char>(128 | (code & 63)); }
                    else { out += static_cast<char>(224 | (code >> 12)); out += static_cast<char>(128 | ((code >> 6) & 63)); out += static_cast<char>(128 | (code & 63)); }
                    break;
                }
                default: throw std::runtime_error("escape JSON inválido");
            }
        }
        throw std::runtime_error("string JSON incompleta");
    }
    Json parse(unsigned depth) {
        if (depth > 100) throw std::runtime_error("JSON CMake muito profundo");
        Json out;
        char c = peek();
        if (c == '"') out.value = string();
        else if (c == '{') {
            ++pos;
            if (peek() != '}') do {
                auto key = string(); expect(':'); out.object.emplace(key, parse(depth + 1));
                if (peek() != ',') break;
                ++pos;
            } while (true);
            expect('}');
        } else if (c == '[') {
            ++pos;
            if (peek() != ']') do {
                out.array.push_back(parse(depth + 1));
                if (peek() != ',') break;
                ++pos;
            } while (true);
            expect(']');
        } else {
            auto start = pos;
            while (pos < text.size() && text[pos] != ',' && text[pos] != '}' && text[pos] != ']' && !std::isspace(static_cast<unsigned char>(text[pos]))) ++pos;
            if (start == pos) throw std::runtime_error("valor JSON inválido");
            out.value = text.substr(start, pos - start);
        }
        return out;
    }
public:
    explicit Parser(std::string input): text(std::move(input)) {}
    Json get() { auto out = parse(0); if (peek() != '\0') throw std::runtime_error("JSON CMake inválido"); return out; }
};
} // namespace

void requestCodeModel(const fs::path& binary) {
    const auto path = binary / ".cmake/api/v1/query";
    fs::create_directories(path);
    std::ofstream file(path / "codemodel-v2");
    if (!file) throw std::runtime_error("não foi possível consultar targets CMake");
}
fs::path findExecutable(const fs::path& binary, const std::string& buildType, const std::string& target) {
    auto reply = binary / ".cmake/api/v1/reply";
    std::vector<fs::path> indexes;
    for (const auto& entry : fs::directory_iterator(reply))
        if (entry.path().filename().string().starts_with("index-") && entry.path().extension() == ".json") indexes.push_back(entry.path());
    if (indexes.empty()) throw std::runtime_error("CMake não forneceu o índice de targets");
    std::sort(indexes.begin(), indexes.end());
    auto index = Parser(read(indexes.back())).get();
    auto model = Parser(read(reply / index.at("reply").at("codemodel-v2").at("jsonFile").value)).get();
    std::vector<std::pair<std::string, fs::path>> candidates;
    for (const auto& config : model.at("configurations").array) {
        if (!config.at("name").value.empty() && config.at("name").value != buildType) continue;
        const auto& directories = config.at("directories").array;
        for (const auto& entry : config.at("targets").array) {
            // Ignora executáveis de módulos (build/modulos/...) e de dependências baixadas
            // por cpm/fetchcontent (build/_deps/...).
            if (auto it = entry.object.find("directoryIndex"); it != entry.object.end()) {
                const auto dirIndex = std::stoul(it->second.value);
                if (dirIndex < directories.size()) {
                    const auto& dir = directories[dirIndex].object;
                    if (auto build = dir.find("build"); build != dir.end() && (build->second.value.starts_with("modulos/") || build->second.value.starts_with("_deps/")))
                        continue;
                }
            }
            auto data = Parser(read(reply / entry.at("jsonFile").value)).get();
            if (data.at("type").value != "EXECUTABLE") continue;
            auto name = data.at("name").value;
            if (!target.empty() && name != target) continue;
            const auto& artifacts = data.at("artifacts").array;
            if (artifacts.empty()) continue;
            fs::path path = artifacts.front().at("path").value;
            if (path.is_relative()) path = binary / path;
            candidates.emplace_back(name, path);
        }
    }
    if (candidates.size() == 1) return candidates.front().second;
    if (candidates.empty()) throw std::runtime_error("nenhum executável CMake encontrado" + (target.empty() ? std::string{} : " para --target " + target));
    std::string names;
    for (const auto& entry : candidates) names += " " + entry.first;
    throw std::runtime_error("há vários executáveis; use --target <nome>. Targets:" + names);
}

} // namespace Create_projeto
