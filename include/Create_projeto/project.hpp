#pragma once

// Modelo de um projeto: linguagem, padrão, gerenciador de dependências, opções de
// compilação e módulos. É preenchido pela linha de comando (cli.cpp) e consumido pela
// criação (project.cpp) e pelos geradores de arquivos (templates.cpp, package_manager.cpp).

#include <filesystem>
#include <string>
#include <vector>

namespace Create_projeto {

enum class Language { C, Cpp };

enum class PackageManager { None, Conan, Vcpkg, Cpm, Hunter, FetchContent };

// Conjunto de avisos gravado em [compilacao] na criação.
enum class Warnings { None, Basic, Strict };

// Módulo externo: pasta com CMakeLists.txt ou pasta simples de fontes/cabeçalhos.
struct Module {
    std::string name; // target CMake a linkar
    std::string path; // como será gravado em create_projeto.conf
};

struct Config {
    std::string name;
    std::string parentDirectory{"."};
    Language language{Language::Cpp};
    int standard{0}; // 0 = padrão da linguagem
    std::string buildType{"Release"};
    std::string buildDir; // vazio = build (usado para apontar o VS Code ao compile_commands.json)

    PackageManager manager{PackageManager::None};
    std::vector<std::string> dependencies; // sintaxe do gerenciador escolhido (--dep)
    std::vector<std::string> conanOptions; // [options] do conanfile.txt
    std::vector<std::string> cmakePackages; // find_package: Pacote[:Comp1,Comp2]
    std::vector<std::string> linkTargets;
    std::vector<std::string> prefixes; // CMAKE_PREFIX_PATH extras
    std::vector<Module> modules;
    bool useDrogon{false};

    Warnings warnings{Warnings::Basic};
    bool warningsAsErrors{false};
    std::vector<std::string> compileFlags; // linhas extras de [compilacao]
    std::vector<std::string> linkFlags;    // linhas extras de [ligacao]
};

// Linguagem e padrões
std::string languageName(Language language);  // "c" ou "cpp"
std::string languageLabel(Language language); // "C" ou "C++"
bool parseLanguage(const std::string& text, Language& language);
int defaultStandard(Language language);
bool validStandard(Language language, int standard);
std::string validStandards(Language language); // texto para mensagens
bool validBuildType(const std::string& buildType);
bool validModuleName(const std::string& name);

// Avisos de compilação
bool parseWarnings(const std::string& text, Warnings& warnings);
std::string warningsName(Warnings warnings);
// Opções do conjunto para a linguagem (vazio para Warnings::None).
std::string warningFlags(Warnings warnings, Language language);

// Valida e normaliza a configuração; lança std::runtime_error com a mensagem.
Config prepareConfig(Config config);

// Cria o projeto e devolve a pasta criada.
std::filesystem::path createProject(Config config);

} // namespace Create_projeto
