#include "Create_projeto/config_file.hpp"
#include "Create_projeto/package_manager.hpp"
#include "Create_projeto/util.hpp"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace Create_projeto {
namespace {
namespace fs = std::filesystem;
using util::trim;

// Remove comentário: linha iniciada por '#' ou ' #...' no fim (mesma regra do CMake).
std::string stripComment(const std::string& line)
{
    const auto text = trim(line);
    if (text.starts_with('#')) return {};
    for (std::size_t i = 1; i < text.size(); ++i)
        if (text[i] == '#' && (text[i - 1] == ' ' || text[i - 1] == '\t')) return trim(text.substr(0, i));
    return text;
}

int parseStandard(const std::string& value)
{
    if (value.empty() || value.size() > 3) return 0;
    for (char c : value)
        if (!std::isdigit(static_cast<unsigned char>(c))) return 0;
    return std::stoi(value);
}

// "~" ou "~/..." no início de cada item de uma lista CMake (separada por ';').
std::string expandHome(const std::string& value)
{
    const char* home = std::getenv("HOME");
    if (!home || value.find('~') == std::string::npos) return value;
    std::string result;
    std::size_t start = 0;
    while (true) {
        const auto end = value.find(';', start);
        auto item = value.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (item == "~" || item.starts_with("~/")) item = home + item.substr(1);
        result += item;
        if (end == std::string::npos) break;
        result += ';';
        start = end + 1;
    }
    return result;
}

ProjectSettings readConfig(const fs::path& file)
{
    std::ifstream in(file);
    if (!in) throw std::runtime_error("não foi possível ler " + file.string());
    ProjectSettings settings;
    std::string line;
    std::string section;
    int number = 0;
    std::string standardText;
    const auto name = file.filename().string();
    while (std::getline(in, line)) {
        ++number;
        const auto text = stripComment(line);
        if (text.empty()) continue;
        if (text.front() == '[' && text.back() == ']') {
            section = trim(text.substr(1, text.size() - 2));
            if (section == "projeto") settings.found = true;
            continue;
        }
        const auto where = name + ":" + std::to_string(number);
        if (section == "cmake") {
            const auto eq = text.find('=');
            if (eq == std::string::npos) throw std::runtime_error(where + ": esperado NOME = valor em [cmake]");
            auto value = trim(text.substr(eq + 1));
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
            settings.definitions.push_back(cacheDefinition(trim(text.substr(0, eq)), value, where));
            continue;
        }
        if (section != "projeto") continue;
        const auto eq = text.find('=');
        if (eq == std::string::npos) throw std::runtime_error(where + ": esperado chave = valor em [projeto]");
        const auto key = trim(text.substr(0, eq));
        const auto value = trim(text.substr(eq + 1));
        if (key == "linguagem") {
            if (!parseLanguage(value, settings.language))
                throw std::runtime_error(where + ": linguagem inválida \"" + value + "\"; use c ou cpp");
        }
        else if (key == "padrao") standardText = value;
        else if (key == "build_type") settings.buildType = value;
        else if (key == "gerenciador") {
            PackageManager manager{};
            if (!parseManager(value, manager))
                throw std::runtime_error(where + ": gerenciador inválido \"" + value + "\"; use " + managerNames());
            settings.manager = manager;
        }
    }
    if (!standardText.empty()) {
        settings.standard = parseStandard(standardText);
        if (!validStandard(settings.language, settings.standard))
            throw std::runtime_error(name + ": padrão " + languageLabel(settings.language) + " inválido \"" +
                                     standardText + "\"; use " + validStandards(settings.language));
    }
    return settings;
}

void writeDependencies(std::ostringstream& out, const Config& config)
{
    out << "[dependencias]\n";
    switch (config.manager) {
    case PackageManager::None:
        out << "# Sem gerenciador de dependências. Para usar um, ajuste \"gerenciador\" em [projeto]\n"
            << "# (cpm, fetchcontent ou hunter usam esta seção; conan e vcpkg, os próprios arquivos).\n";
        break;
    case PackageManager::Conan:
        out << "# Conan: as dependências ficam em conanfile.txt ([requires] e [options]).\n";
        break;
    case PackageManager::Vcpkg:
        out << "# vcpkg: as dependências ficam em vcpkg.json (\"dependencies\"). Requer a variável\n"
            << "# de ambiente VCPKG_ROOT ou CMAKE_TOOLCHAIN_FILE em [cmake].\n";
        break;
    case PackageManager::Cpm:
    case PackageManager::FetchContent:
        out << "# nome = origem [OPÇÃO=valor ...]   (uma por linha; baixadas ao configurar)\n"
            << "# origem: gh:dono/repo#tag, gh:dono/repo@versão (tag v<versão>), URL git\n"
            << "# (…/repo.git#tag), URL ou caminho de arquivo (.tar.gz, .tar.xz, .zip; opcional\n"
            << "# #SHA256=hash); com espaços, entre aspas. OPÇÃO=valor vira variável para o\n"
            << "# CMake da dependência.\n"
            << "# Linke os targets criados em [link]. Exemplo:\n"
            << "# fmt = gh:fmtlib/fmt#11.2.0   (e em [link]: fmt::fmt)\n";
        break;
    case PackageManager::Hunter:
        out << "# Pacote[:Comp1,Comp2]   (uma por linha; hunter_add_package)\n"
            << "# Acrescente o find_package em [pacotes] e o target em [link]. Exemplo:\n"
            << "# fmt   (em [pacotes]: fmt; em [link]: fmt::fmt)\n";
        break;
    }
    if (config.manager != PackageManager::Conan && config.manager != PackageManager::Vcpkg)
        for (const auto& dependency : config.dependencies)
            out << dependencyLine(config.manager, dependency) << '\n';
    out << '\n';
}

} // namespace

std::string cacheDefinition(const std::string& name, const std::string& value, const std::string& origem)
{
    const auto colon = name.find(':');
    const auto variable = name.substr(0, colon);
    bool valid = !variable.empty() && !std::isdigit(static_cast<unsigned char>(variable.front()));
    for (char c : variable)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '.' && c != '-') valid = false;
    if (!valid) throw std::runtime_error(origem + ": nome de variável CMake inválido \"" + name + "\"");
    if (colon != std::string::npos) {
        const auto type = name.substr(colon + 1);
        if (type != "BOOL" && type != "STRING" && type != "PATH" && type != "FILEPATH" && type != "INTERNAL")
            throw std::runtime_error(origem + ": tipo CMake inválido \"" + type +
                                     "\"; use BOOL, STRING, PATH, FILEPATH ou INTERNAL");
    }
    if (variable == "CMAKE_BUILD_TYPE")
        throw std::runtime_error(origem + ": use --build-type ou build_type em [projeto] para CMAKE_BUILD_TYPE");
    if (util::hasLineBreak(value))
        throw std::runtime_error(origem + ": o valor de " + variable + " não pode conter quebras de linha");
    return name + "=" + expandHome(value);
}

ProjectSettings readProjectSettings(const fs::path& root)
{
    if (fs::is_regular_file(root / configFileName)) return readConfig(root / configFileName);

    ProjectSettings settings;
    std::ifstream legacy(root / legacyMetadataName);
    if (!legacy) return settings;
    std::string standard;
    std::getline(legacy, standard);
    std::getline(legacy, settings.buildType);
    settings.found = true;
    settings.standard = parseStandard(trim(standard));
    if (!validStandard(Language::Cpp, settings.standard)) settings.standard = 0;
    settings.buildType = trim(settings.buildType);
    return settings;
}

std::string configFile(const Config& config)
{
    std::ostringstream out;
    out << "# Configuração do projeto " << config.name << " (gerada pelo Create_projeto).\n"
        << "# É lida pelo Create_projeto (--build/--run/--install) e pelo CMakeLists.txt; após\n"
        << "# editar, basta compilar de novo. Comentários começam com '#' (no meio da linha,\n"
        << "# precedidos de espaço). Caminhos relativos partem da raiz do projeto; '~/' indica a\n"
        << "# pasta pessoal.\n\n"
        << "[projeto]\n"
        << "linguagem = " << languageName(config.language) << "    # definida na criação: c ou cpp\n"
        << "padrao = " << config.standard << "         # " << languageLabel(config.language) << ": "
        << validStandards(config.language) << "\n"
        << "build_type = " << config.buildType << "  # Release, Debug, RelWithDebInfo ou MinSizeRel\n"
        << "gerenciador = " << managerName(config.manager) << "  # " << managerNames() << "\n\n"

        << "[cmake]\n"
        << "# Variáveis de cache repassadas como -D ao configurar (--build/--run/--install),\n"
        << "# uma por linha: NOME = valor (ou NOME:TIPO = valor). Exemplos:\n"
        << "# CMAKE_PREFIX_PATH = ~/.local/netcore\n"
        << "# MEU_PROJETO_USAR_X = ON\n\n"

        << "[compilacao]\n"
        << "# Opções de compilação do código do projeto (não valem para módulos e dependências).\n"
        << "# Uma ou mais por linha. Prefixe com Debug:, Release:, RelWithDebInfo: ou MinSizeRel:\n"
        << "# para valer só nessa configuração. Exemplos:\n"
        << "# -Wall -Wextra -Wpedantic\n"
        << "# Debug: -fsanitize=address,undefined -fno-omit-frame-pointer\n";
    if (const auto flags = warningFlags(config.warnings, config.language); !flags.empty())
        out << flags << "   # avisos: " << warningsName(config.warnings) << '\n';
    if (config.warningsAsErrors) out << "-Werror\n";
    for (const auto& flag : config.compileFlags) out << flag << '\n';
    out << '\n'

        << "[ligacao]\n"
        << "# Opções do linker (mesma sintaxe de [compilacao]). Exemplo:\n"
        << "# Debug: -fsanitize=address,undefined\n";
    for (const auto& flag : config.linkFlags) out << flag << '\n';
    out << '\n';

    writeDependencies(out, config);

    out << "[pacotes]\n"
        << "# find_package, um por linha: Pacote[:Comp1,Comp2] (modo CONFIG; acrescente\n"
        << "# MODULE ao fim para usar um FindPacote.cmake). Exemplo: Threads MODULE\n";
    for (const auto& package : config.cmakePackages) out << package << '\n';
    out << "\n[prefixos]\n"
        << "# Pastas extras para o find_package (CMAKE_PREFIX_PATH), uma por linha.\n";
    for (const auto& prefix : config.prefixes) out << prefix << '\n';

    out << "\n[modulos]\n"
        << "# nome = caminho   (um por linha; o target \"nome\" é linkado ao executável)\n"
        << "#  - pasta com CMakeLists.txt: incluída com add_subdirectory; \"nome\" é o target\n"
        << "#    que ela define (pode ser algo como lib::lib);\n"
        << "#  - pasta sem CMakeLists.txt: os fontes de src/ (ou da própria pasta) formam a\n"
        << "#    biblioteca estática \"nome\"; include/ (ou a própria pasta) entra nos includes.\n"
        << "#    Sem fontes, vira uma biblioteca só de cabeçalhos.\n"
        << "# Exemplo: netcore = ../netcore\n";
    for (const auto& module : config.modules) out << module.name << " = " << module.path << '\n';
    out << "\n[include]\n"
        << "# Pastas extras de cabeçalhos, uma por linha.\n\n"
        << "[link]\n"
        << "# Bibliotecas e targets ligados ao executável, um por linha (ex.: pthread, m, fmt::fmt).\n";
    for (const auto& target : config.linkTargets) out << target << '\n';
    return out.str();
}

} // namespace Create_projeto
