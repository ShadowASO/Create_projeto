#include "Create_projeto/templates.hpp"
#include "Create_projeto/util.hpp"

#include <regex>
#include <sstream>
#include <stdexcept>

namespace Create_projeto {
namespace {

std::string drogonMainCpp(const Config& config)
{
    std::ostringstream out;
    out << R"(#include <drogon/drogon.h>

#include <iostream>

int main()
{
    std::cout << "Projeto: )"
        << config.name << R"(\n";
    std::cout << "Servidor Drogon iniciado em http://localhost:8080\n";

    drogon::app().addListener("0.0.0.0", 8080).run();

    return 0;
}
)";
    return out.str();
}

std::string mainCpp(const Config& config)
{
    if (config.useDrogon) return drogonMainCpp(config);
    std::ostringstream out;
    out << R"(#include <iostream>

int main()
{
    std::cout << "Projeto: )"
        << config.name << R"(\n";
    std::cout << "C++ standard: " << __cplusplus << '\n';
    return 0;
}
)";
    return out.str();
}

std::string mainC(const Config& config)
{
    std::ostringstream out;
    out << R"(#include <stdio.h>

int main(void)
{
    printf("Projeto: %s\n", ")"
        << config.name << R"(");
    printf("C standard: %ld\n", (long)__STDC_VERSION__);
    return 0;
}
)";
    return out.str();
}

} // namespace

CMakePackage parseCMakePackage(const std::string& rawSpec)
{
    auto spec = util::trim(rawSpec);
    if (spec.empty()) throw std::runtime_error("especificação --find vazia");
    CMakePackage package;
    static const std::regex modulePattern(R"((.*\S)[ \t]+MODULE)");
    if (std::smatch match; std::regex_match(spec, match, modulePattern)) {
        package.moduleMode = true;
        spec = match[1].str();
    }
    if (!std::regex_match(spec, std::regex("[A-Za-z0-9_+.\\-]+(:[A-Za-z0-9_+.\\-]+(,[A-Za-z0-9_+.\\-]+)*)?")))
        throw std::runtime_error("especificação --find inválida: " + rawSpec +
                                 " (use Pacote, Pacote:Comp1,Comp2 ou \"Pacote MODULE\")");
    const auto colon = spec.find(':');
    package.name = spec.substr(0, colon);
    if (colon != std::string::npos) package.components = util::split(spec.substr(colon + 1), ',');
    return package;
}

std::string cmakeLists(const Config& config)
{
    const bool isC = config.language == Language::C;
    const std::string lang = isC ? "C" : "CXX";
    std::ostringstream out;
    out << "cmake_minimum_required(VERSION 3.24)\n\n"
        << "# Padrão da linguagem, gerenciador de dependências, pacotes, opções de compilação,\n"
        << "# módulos, includes e bibliotecas ficam em create_projeto.conf, lido por\n"
        << "# cmake/create_projeto.cmake.\n"
        << "include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/create_projeto.cmake)\n"
        << "create_projeto_ler_conf(${CMAKE_CURRENT_SOURCE_DIR}/create_projeto.conf " << config.standard << ")\n"
        << "# vcpkg (toolchain) e Hunter (HunterGate) precisam ser preparados antes de project().\n"
        << "create_projeto_preparar()\n\n"
        << "project(" << config.name << "\n"
        << "    VERSION 0.1.0\n"
        << "    LANGUAGES " << lang << "\n"
        << ")\n\n"
        << "set(CMAKE_" << lang << "_STANDARD ${CP_PADRAO})\n"
        << "set(CMAKE_" << lang << "_STANDARD_REQUIRED ON)\n"
        << "set(CMAKE_" << lang << "_EXTENSIONS OFF)\n\n"
        << "# Gera compile_commands.json para ferramentas como VS Code/clangd.\n"
        << "set(CMAKE_EXPORT_COMPILE_COMMANDS ON)\n\n"
        << "# Saída estável (<pasta de build>/bin), inclusive com geradores de múltiplas configurações.\n"
        << "set(CMAKE_RUNTIME_OUTPUT_DIRECTORY \"${CMAKE_BINARY_DIR}/bin\")\n"
        << "foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)\n"
        << "    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config} \"${CMAKE_BINARY_DIR}/bin\")\n"
        << "endforeach()\n\n"
        << "# Dependências ([dependencias]), prefixos ([prefixos]) e find_package ([pacotes]).\n"
        << "create_projeto_dependencias()\n\n"
        << "# Todos os fontes de src/ (arquivos novos são detectados ao compilar).\n"
        << "file(GLOB_RECURSE fontes CONFIGURE_DEPENDS " << (isC ? "src/*.c" : "src/*.cpp src/*.cc src/*.cxx")
        << ")\n\n"
        << "add_executable(" << config.name << " ${fontes})\n\n"
        << "target_include_directories(" << config.name << "\n"
        << "    PRIVATE\n"
        << "        ${CMAKE_CURRENT_SOURCE_DIR}/include\n"
        << ")\n\n"
        << "# Opções de compilação, módulos, includes e bibliotecas de create_projeto.conf.\n"
        << "create_projeto_aplicar(" << config.name << ")\n";
    return out.str();
}

std::string gitignore(const Config& config)
{
    // build*/ cobre a pasta padrão e as escolhidas com --build-dir (build-x, build-debug...).
    std::string result = "/build*/\n";
    if (config.manager == PackageManager::Conan) result += "CMakeUserPresets.json\n";
    if (config.manager == PackageManager::Vcpkg) result += "vcpkg_installed/\n";
    return result;
}

std::string mainSourceName(const Config& config)
{
    return config.language == Language::C ? "main.c" : "main.cpp";
}

std::string mainSource(const Config& config)
{
    return config.language == Language::C ? mainC(config) : mainCpp(config);
}

} // namespace Create_projeto
