#pragma once

// Linha de comando: interpreta e valida os argumentos, sem executar nada.

#include "Create_projeto/build.hpp"
#include "Create_projeto/project.hpp"

#include <ostream>
#include <stdexcept>
#include <string>

namespace Create_projeto {

// Erro de uso (argumento inválido): main imprime a mensagem e sai com falha.
struct UsageError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct CommandLine {
    enum class Action { Execute, Help, Version };
    Action action{Action::Execute};

    bool init{false};      // --init: cria o projeto antes das operações
    Config config;         // usado com --init
    std::string path{"."}; // raiz existente; com --init, pasta pai
    Operations operations;
    BuildOptions build;
    std::vector<std::string> warnings; // avisos para o usuário (não impedem a execução)
};

// Lança UsageError.
CommandLine parseCommandLine(int argc, char** argv);

void printUsage(std::ostream& out);
void printVersion(std::ostream& out);

} // namespace Create_projeto
