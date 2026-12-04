#pragma once

// Conteúdo dos arquivos gerados em projetos novos.

#include "Create_projeto/project.hpp"

#include <string>
#include <utility>
#include <vector>

namespace Create_projeto {

std::string cmakeLists(const Config& config);
std::string cmakeSupport();                        // cmake/create_projeto.cmake
std::string gitignore(const Config& config);
std::string mainSourceName(const Config& config); // main.c ou main.cpp
std::string mainSource(const Config& config);

// "Pacote[:Comp1,Comp2][ MODULE]" (--find e [pacotes]) → nome e componentes.
// Lança std::runtime_error se inválida.
struct CMakePackage {
    std::string name;
    std::vector<std::string> components;
    bool moduleMode{false};
};
CMakePackage parseCMakePackage(const std::string& spec);

// Arquivos da pasta .vscode (nome, conteúdo) já ajustados ao projeto.
std::vector<std::pair<std::string, std::string>> vscodeFiles(const Config& config);

// Conteúdo do .clang-format (vazio se não houver modelo).
std::string clangFormatFile();

} // namespace Create_projeto
