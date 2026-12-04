#include "Create_projeto/project.hpp"
#include "Create_projeto/config_file.hpp"
#include "Create_projeto/package_manager.hpp"
#include "Create_projeto/templates.hpp"
#include "Create_projeto/util.hpp"

#include <fstream>
#include <regex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace Create_projeto {
namespace fs = std::filesystem;
namespace {

constexpr auto defaultBuildType = "Release";

void validateConfig(const Config& config)
{
    if (config.name.empty()) throw std::runtime_error("o nome do projeto não pode ser vazio");
    if (!std::regex_match(config.name, std::regex("[A-Za-z_][A-Za-z0-9_-]*")))
        throw std::runtime_error("nome de projeto inválido \"" + config.name +
                                 "\": use letras ASCII, números, hífen ou sublinhado; inicie com letra ou sublinhado");
    if (!validStandard(config.language, config.standard))
        throw std::runtime_error("padrão " + languageLabel(config.language) + " inválido: " +
                                 std::to_string(config.standard) + "; utilize " + validStandards(config.language));
    if (!validBuildType(config.buildType))
        throw std::runtime_error("build type inválido \"" + config.buildType +
                                 "\"; utilize Release, Debug, RelWithDebInfo ou MinSizeRel");

    // Dependências: cada gerenciador tem sua sintaxe.
    if (!config.dependencies.empty() && config.manager == PackageManager::None)
        throw std::runtime_error("--dep/--requires exigem um gerenciador de dependências (--pm)");
    for (const auto& dependency : config.dependencies) validateDependency(config.manager, dependency);
    if (!config.conanOptions.empty() && config.manager != PackageManager::Conan)
        throw std::runtime_error("--option (opções Conan) exige --pm conan");
    if (config.language == Language::C && config.useDrogon)
        throw std::runtime_error("Drogon é uma biblioteca C++; não pode ser usado em projeto C");
    if (config.manager == PackageManager::Conan && !config.buildDir.empty())
        throw std::runtime_error("--build-dir não se aplica a projetos Conan (o build fica em build/build/<tipo>)");

    const std::regex cmakeToken("[A-Za-z0-9_+:.\\-]+");
    for (const auto& target : config.linkTargets)
        if (!std::regex_match(target, cmakeToken)) throw std::runtime_error("target CMake inválido: " + target);
    for (const auto* values : {&config.conanOptions, &config.prefixes, &config.compileFlags, &config.linkFlags})
        for (const auto& value : *values) {
            if (util::hasLineBreak(value)) throw std::runtime_error("valores não podem conter quebras de linha");
            // '#' precedido de espaço inicia comentário em create_projeto.conf.
            if (value.find(" #") != std::string::npos || value.find("\t#") != std::string::npos ||
                value.starts_with('#'))
                throw std::runtime_error("valor não pode conter ' #' (início de comentário): " + value);
        }
    for (const auto& spec : config.cmakePackages) (void)parseCMakePackage(spec);

    std::unordered_set<std::string> names;
    for (const auto& module : config.modules) {
        if (!validModuleName(module.name)) throw std::runtime_error("nome de módulo inválido \"" + module.name + "\"");
        if (module.name == config.name)
            throw std::runtime_error("o módulo \"" + module.name + "\" tem o mesmo nome do projeto");
        if (!names.insert(module.name).second)
            throw std::runtime_error("módulo informado mais de uma vez: " + module.name);
        if (module.path.empty() || module.path.find_first_of("#\r\n") != std::string::npos)
            throw std::runtime_error("caminho de módulo inválido para \"" + module.name +
                                     "\" (não pode ser vazio nem conter '#')");
    }
}

void writeFile(const fs::path& filename, const std::string& content)
{
    std::ofstream file(filename, std::ios::binary);
    if (!file) throw std::runtime_error("erro ao criar \"" + filename.string() + "\"");
    file << content;
    if (!file) throw std::runtime_error("erro ao gravar \"" + filename.string() + "\"");
}

} // namespace

std::string languageName(Language language) { return language == Language::C ? "c" : "cpp"; }
std::string languageLabel(Language language) { return language == Language::C ? "C" : "C++"; }

bool parseLanguage(const std::string& text, Language& language)
{
    const auto value = util::lower(text);
    if (value == "c") language = Language::C;
    else if (value == "cpp" || value == "c++" || value == "cxx") language = Language::Cpp;
    else return false;
    return true;
}

int defaultStandard(Language language) { return language == Language::C ? 17 : 23; }

bool validStandard(Language language, int standard)
{
    if (language == Language::C) return standard == 99 || standard == 11 || standard == 17 || standard == 23;
    return standard == 17 || standard == 20 || standard == 23;
}

std::string validStandards(Language language)
{
    return language == Language::C ? "99, 11, 17 ou 23" : "17, 20 ou 23";
}

bool validBuildType(const std::string& t)
{
    return t == "Release" || t == "Debug" || t == "RelWithDebInfo" || t == "MinSizeRel";
}

bool validModuleName(const std::string& name)
{
    return std::regex_match(name, std::regex("[A-Za-z_][A-Za-z0-9_.+-]*(::[A-Za-z0-9_.+-]+)*"));
}

bool parseWarnings(const std::string& text, Warnings& warnings)
{
    const auto value = util::lower(text);
    if (value == "nenhum" || value == "none" || value == "off") warnings = Warnings::None;
    else if (value == "basico" || value == "básico" || value == "basic") warnings = Warnings::Basic;
    else if (value == "estrito" || value == "strict") warnings = Warnings::Strict;
    else return false;
    return true;
}

std::string warningsName(Warnings warnings)
{
    switch (warnings) {
    case Warnings::None: return "nenhum";
    case Warnings::Basic: return "basico";
    case Warnings::Strict: return "estrito";
    }
    return "basico";
}

std::string warningFlags(Warnings warnings, Language language)
{
    switch (warnings) {
    case Warnings::None: return {};
    case Warnings::Basic: return "-Wall -Wextra";
    case Warnings::Strict:
        if (language == Language::C)
            return "-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wformat=2 "
                   "-Wnull-dereference -Wdouble-promotion -Wimplicit-fallthrough -Wstrict-prototypes "
                   "-Wmissing-prototypes";
        return "-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wformat=2 "
               "-Wnull-dereference -Wdouble-promotion -Wimplicit-fallthrough -Wnon-virtual-dtor "
               "-Wold-style-cast -Woverloaded-virtual";
    }
    return {};
}

Config prepareConfig(Config config)
{
    config.name = util::trim(config.name);
    config.buildType = util::trim(config.buildType);
    config.dependencies = util::normalizeList(config.dependencies);
    config.conanOptions = util::normalizeList(config.conanOptions);
    config.cmakePackages = util::normalizeList(config.cmakePackages);
    config.linkTargets = util::normalizeList(config.linkTargets);
    config.prefixes = util::normalizeList(config.prefixes);
    config.compileFlags = util::normalizeList(config.compileFlags);
    config.linkFlags = util::normalizeList(config.linkFlags);
    if (config.buildType.empty()) config.buildType = defaultBuildType;
    if (config.standard == 0) config.standard = defaultStandard(config.language);
    for (auto& module : config.modules) {
        module.name = util::trim(module.name);
        module.path = util::trim(module.path);
    }
    validateConfig(config);
    return config;
}

fs::path createProject(Config config)
{
    config = prepareConfig(std::move(config));

    const fs::path projectDir = fs::path(config.parentDirectory) / config.name;
    if (fs::exists(projectDir)) throw std::runtime_error("o diretório \"" + projectDir.string() + "\" já existe");

    try {
        fs::create_directories(projectDir / "src");
        fs::create_directories(projectDir / "include");
        fs::create_directories(projectDir / "cmake");
        fs::create_directories(projectDir / ".vscode");

        writeFile(projectDir / configFileName, configFile(config));
        writeFile(projectDir / "CMakeLists.txt", cmakeLists(config));
        writeFile(projectDir / "cmake/create_projeto.cmake", cmakeSupport());
        writeFile(projectDir / "src" / mainSourceName(config), mainSource(config));
        writeFile(projectDir / ".gitignore", gitignore(config));
        for (const auto& [name, content] : vscodeFiles(config)) writeFile(projectDir / ".vscode" / name, content);
        if (const auto style = clangFormatFile(); !style.empty()) writeFile(projectDir / ".clang-format", style);
        for (const auto& [name, content] : managerFiles(config)) writeFile(projectDir / name, content);
    }
    catch (...) {
        std::error_code ec;
        fs::remove_all(projectDir, ec);
        throw;
    }
    return projectDir;
}

} // namespace Create_projeto
