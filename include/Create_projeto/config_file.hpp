#pragma once

// create_projeto.conf: geração (projetos novos) e leitura das chaves usadas pela
// ferramenta em --build/--run/--install. As demais seções são lidas pelo CMake
// (cmake/create_projeto.cmake).

#include "Create_projeto/project.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Create_projeto {

// Arquivo de configuração na raiz dos projetos gerados.
inline constexpr const char* configFileName = "create_projeto.conf";
// Metadados das versões até 1.2 (padrão C++ e build type, um por linha).
inline constexpr const char* legacyMetadataName = ".create_projeto";

struct ProjectSettings {
    bool found{false}; // há [projeto] em create_projeto.conf ou .create_projeto
    Language language{Language::Cpp};
    int standard{0};
    std::string buildType;
    std::optional<PackageManager> manager; // chave "gerenciador", se presente
    std::vector<std::string> definitions;  // seção [cmake]: NOME[:TIPO]=valor
};

// Lê create_projeto.conf; na ausência, o arquivo antigo .create_projeto.
ProjectSettings readProjectSettings(const std::filesystem::path& root);

// Conteúdo de create_projeto.conf para um projeto novo.
std::string configFile(const Config& config);

// Valida uma variável de cache CMake (NOME[:TIPO] e valor) e devolve "NOME[:TIPO]=valor",
// com "~/" expandido para a pasta pessoal. "origem" identifica o erro nas mensagens.
std::string cacheDefinition(const std::string& name, const std::string& value, const std::string& origem);

} // namespace Create_projeto
