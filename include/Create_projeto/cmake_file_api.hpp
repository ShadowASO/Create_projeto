#pragma once

// CMake File API: localiza o executável de um projeto configurado.

#include <filesystem>
#include <string>

namespace Create_projeto {

// Pede ao CMake o codemodel-v2 na próxima configuração da pasta de build.
void requestCodeModel(const std::filesystem::path& binary);

// Executável do projeto (ignora módulos e dependências baixadas); com target vazio, exige
// que haja um único executável.
std::filesystem::path findExecutable(const std::filesystem::path& binary, const std::string& buildType,
                                     const std::string& target);

} // namespace Create_projeto
