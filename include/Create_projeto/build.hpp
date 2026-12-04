#pragma once

// Operações em projetos existentes: instalar dependências, configurar, compilar e executar.

#include <filesystem>
#include <string>
#include <vector>

namespace Create_projeto {

struct Operations {
    bool install{false}; // instala dependências e configura, sem compilar
    bool build{false};
    bool run{false};
    bool any() const { return install || build || run; }
};

struct BuildOptions {
    std::string buildType;                // vazio: create_projeto.conf, cache ou Release
    std::string target;                   // target a compilar (e executar, com --run)
    std::string buildDir;                 // vazio: build (relativo à raiz do projeto)
    std::vector<std::string> definitions; // NOME[:TIPO]=valor, repassadas como -D ao CMake
    unsigned jobs{0};                     // 0: número de núcleos
};

// Executa as operações; devolve o código de saída (do programa, com --run).
int processProject(const std::filesystem::path& directory, const Operations& operations,
                   const BuildOptions& options = {});

std::string conanPresetName(const std::string& buildType);

} // namespace Create_projeto
