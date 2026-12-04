// Pasta .vscode e .clang-format dos projetos gerados: cópias dos arquivos da raiz do
// Create_projeto (embutidos na compilação) ou, se existirem, de ~/.config/Create_projeto/
// (vscode/ e .clang-format).
// Apenas os valores que dependem do projeto são ajustados: compileCommands (pasta de
// build do projeto), cppStandard/cStandard e, em projetos C, o compilerPath.

#include "Create_projeto/templates.hpp"
#include "Create_projeto/vscode_embedded.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <string>

namespace Create_projeto {
namespace {
namespace fs = std::filesystem;

using Files = std::vector<std::pair<std::string, std::string>>;

// ~/.config/Create_projeto (ou $XDG_CONFIG_HOME/Create_projeto).
fs::path userDirectory()
{
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return fs::path(xdg) / "Create_projeto";
    if (const char* home = std::getenv("HOME"); home && *home)
        return fs::path(home) / ".config/Create_projeto";
    return {};
}

fs::path overrideDirectory()
{
    const auto dir = userDirectory();
    return dir.empty() ? dir : dir / "vscode";
}

Files loadOverride()
{
    Files files;
    const auto dir = overrideDirectory();
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) return files;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        std::ifstream in(entry.path(), std::ios::binary);
        files.emplace_back(entry.path().filename().string(),
                           std::string(std::istreambuf_iterator<char>(in), {}));
    }
    std::sort(files.begin(), files.end());
    return files;
}

Files loadEmbedded()
{
    Files files;
    for (const auto& file : embedded::vscodeTemplates)
        files.emplace_back(std::string(file.name), std::string(file.content));
    return files;
}

// Usado apenas se a ferramenta foi compilada sem a pasta .vscode.
Files fallback()
{
    return {{"c_cpp_properties.json", R"({
    "configurations": [
        {
            "name": "Linux",
            "compilerPath": "/usr/bin/g++",
            "compileCommands": "",
            "intelliSenseMode": "linux-gcc-x64",
            "cppStandard": ""
        }
    ],
    "version": 4
}
)"},
            {"settings.json", R"({
    "C_Cpp.default.compileCommands": "",
    "C_Cpp.default.cppStandard": "",
    "cmake.configureOnOpen": false
}
)"}};
}

std::string formatValue(std::string value)
{
    std::string out;
    for (char c : value) out += c == '$' ? std::string("$$") : std::string(1, c);
    return out;
}

std::string cCompiler(std::string path)
{
    for (const auto& [from, to] : {std::pair<std::string, std::string>{"clang++", "clang"},
                                   {"g++", "gcc"}, {"c++", "cc"}})
        if (const auto pos = path.rfind(from); pos != std::string::npos) {
            path.replace(pos, from.size(), to);
            break;
        }
    return path;
}

std::string adapt(std::string text, const Config& config)
{
    std::string buildDir = "${workspaceFolder}/build";
    if (config.manager == PackageManager::Conan) buildDir += "/build/" + config.buildType;
    else if (!config.buildDir.empty()) {
        auto dir = fs::path(config.buildDir).lexically_normal().generic_string();
        while (dir.size() > 1 && dir.ends_with('/')) dir.pop_back();
        buildDir = fs::path(dir).is_absolute() ? dir : "${workspaceFolder}/" + dir;
    }
    const std::string compileCommands = buildDir + "/compile_commands.json";
    const auto standard = std::to_string(config.standard);

    text = std::regex_replace(text, std::regex(R"_(("(?:C_Cpp\.default\.)?compileCommands"\s*:\s*)"[^"]*")_"),
                              "$1\"" + formatValue(compileCommands) + "\"");

    if (config.language == Language::Cpp) {
        return std::regex_replace(text, std::regex(R"_(("(?:C_Cpp\.default\.)?cppStandard"\s*:\s*)"[^"]*")_"),
                                  "$1\"c++" + standard + "\"");
    }

    const bool hasC = std::regex_search(text, std::regex(R"_("(?:C_Cpp\.default\.)?cStandard")_"));
    text = std::regex_replace(text, std::regex(R"_(("(?:C_Cpp\.default\.)?cStandard"\s*:\s*)"[^"]*")_"),
                              "$1\"c" + standard + "\"");
    if (!hasC)
        text = std::regex_replace(text, std::regex(R"_("((?:C_Cpp\.default\.)?)cppStandard"(\s*:\s*)"[^"]*")_"),
                                  "\"$1cStandard\"$2\"c" + standard + "\"");

    // compilerPath: g++ → gcc, clang++ → clang.
    std::string result;
    const std::regex compiler(R"_(("compilerPath"\s*:\s*")([^"]*)")_");
    auto begin = std::sregex_iterator(text.begin(), text.end(), compiler);
    std::size_t last = 0;
    for (auto it = begin; it != std::sregex_iterator(); ++it) {
        const auto& m = *it;
        result += text.substr(last, static_cast<std::size_t>(m.position()) - last);
        result += m[1].str() + cCompiler(m[2].str()) + "\"";
        last = static_cast<std::size_t>(m.position() + m.length());
    }
    result += text.substr(last);
    return result;
}

} // namespace

std::string clangFormatFile()
{
    if (const auto dir = userDirectory(); !dir.empty()) {
        std::error_code ec;
        if (fs::is_regular_file(dir / ".clang-format", ec)) {
            std::ifstream in(dir / ".clang-format", std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in), {});
        }
    }
    return std::string(embedded::clangFormat);
}

std::vector<std::pair<std::string, std::string>> vscodeFiles(const Config& config)
{
    auto files = loadOverride();
    if (files.empty()) files = loadEmbedded();
    if (files.empty()) files = fallback();
    for (auto& [name, content] : files)
        if (name.ends_with(".json")) content = adapt(std::move(content), config);
    return files;
}

} // namespace Create_projeto
