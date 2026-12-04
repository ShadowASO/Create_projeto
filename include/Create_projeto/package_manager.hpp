#pragma once

// Gerenciadores de dependências: nomes, validação de --dep, atalhos (Boost, POCO,
// Drogon) e arquivos próprios de cada gerenciador (conanfile.txt, vcpkg.json).
//
// Onde as dependências ficam em cada caso:
//   conan         conanfile.txt ([requires], [options])
//   vcpkg         vcpkg.json ("dependencies")
//   cpm           create_projeto.conf, seção [dependencias] (nome = origem [OPÇÃO=valor...])
//   fetchcontent  create_projeto.conf, seção [dependencias] (mesma sintaxe do cpm)
//   hunter        create_projeto.conf, seção [dependencias] (Pacote[:Comp1,Comp2])
// Em todos, find_package fica em [pacotes] e a linkagem em [link].

#include "Create_projeto/project.hpp"

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace Create_projeto {

inline constexpr const char* defaultBoostVersion = "1.91.0";
// Primeira versão com o pacote boost-X-cmake.tar.xz no padrão dos releases do GitHub,
// usada por cpm e fetchcontent quando --boost-version não é informado.
inline constexpr const char* defaultBoostSourceVersion = "1.92.0";
inline constexpr const char* defaultPocoVersion = "1.15.2";

std::string managerName(PackageManager manager); // "conan", "vcpkg", ... ou "nenhum"
bool parseManager(const std::string& text, PackageManager& manager);
std::string managerNames(); // para mensagens e ajuda

// Gerenciadores que baixam o código-fonte pelo próprio CMake (cpm e fetchcontent).
bool sourceManager(PackageManager manager);

// Valida uma especificação de --dep; lança std::runtime_error.
void validateDependency(PackageManager manager, const std::string& spec);

// Linha de [dependencias] (cpm/fetchcontent: "nome = origem [opções]"; hunter: a própria spec).
std::string dependencyLine(PackageManager manager, const std::string& spec);

// Atalhos: acrescentam dependências, find_package e linkagem adequados ao gerenciador.
// version vazia: versão padrão. Lançam std::runtime_error se não houver gerenciador.
void addBoost(Config& config, const std::string& version);
void addPoco(Config& config, const std::string& version);
void addDrogon(Config& config);

// Arquivos do gerenciador gravados na raiz do projeto (nome, conteúdo).
std::vector<std::pair<std::string, std::string>> managerFiles(const Config& config);

// Gerenciador de um projeto existente pelos arquivos da raiz (sem create_projeto.conf).
PackageManager detectManager(const std::filesystem::path& root);

} // namespace Create_projeto
