#pragma once

// Funções de texto compartilhadas pelos módulos do Create_projeto.

#include <string>
#include <string_view>
#include <vector>

namespace Create_projeto::util {

// Remove espaços, tabulações e quebras de linha das pontas.
std::string trim(std::string_view value);

// Divide em partes não vazias (já aparadas) pelo separador informado.
std::vector<std::string> split(std::string_view value, char separator);

// Divide por espaços e tabulações.
std::vector<std::string> words(std::string_view value);

// Minúsculas ASCII.
std::string lower(std::string_view value);

bool hasLineBreak(std::string_view value);

// Remove itens vazios (após trim) e repetidos, preservando a ordem.
std::vector<std::string> normalizeList(const std::vector<std::string>& values);

// "a, b ou c"
std::string joinAlternatives(const std::vector<std::string>& values);

} // namespace Create_projeto::util
