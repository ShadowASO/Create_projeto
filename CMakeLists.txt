cmake_minimum_required(VERSION 3.24)

project(Create_projeto
    VERSION 2.0.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/include/Create_projeto/version.hpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/Create_projeto/version.hpp
    @ONLY
)

# Embute os modelos copiados para cada projeto criado: os arquivos de .vscode/ e o
# .clang-format da raiz desta ferramenta. Alterar um deles e recompilar atualiza o modelo.
set(modelo_dados "")
set(modelo_indice 0)
function(embutir_arquivo arquivo saida)
    file(READ "${arquivo}" hex HEX)
    string(LENGTH "${hex}" tamanho)
    math(EXPR tamanho "${tamanho} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "'\\\\x\\1'," bytes "${hex}")
    set(id "modelo_${modelo_indice}")
    string(APPEND modelo_dados "inline constexpr char ${id}[] = {${bytes}'\\0'};\n")
    math(EXPR proximo "${modelo_indice} + 1")
    set(modelo_dados "${modelo_dados}" PARENT_SCOPE)
    set(modelo_indice "${proximo}" PARENT_SCOPE)
    set(${saida} "std::string_view(${id}, ${tamanho})" PARENT_SCOPE)
endfunction()

file(GLOB vscode_modelos CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/.vscode/*")
list(SORT vscode_modelos)
set(vscode_lista "")
set(vscode_total 0)
foreach(arquivo IN LISTS vscode_modelos)
    if(IS_DIRECTORY "${arquivo}")
        continue()
    endif()
    get_filename_component(nome "${arquivo}" NAME)
    embutir_arquivo("${arquivo}" conteudo)
    string(APPEND vscode_lista "    File{\"${nome}\", ${conteudo}},\n")
    math(EXPR vscode_total "${vscode_total} + 1")
endforeach()

set(clang_format "${CMAKE_CURRENT_SOURCE_DIR}/.clang-format")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${clang_format}")
if(EXISTS "${clang_format}")
    embutir_arquivo("${clang_format}" clang_format_conteudo)
else()
    set(clang_format_conteudo "std::string_view{}")
endif()

set(modelos_conteudo "// Gerado pelo CMake a partir de .vscode/ e .clang-format. Não editar.
#pragma once

#include <array>
#include <string_view>

namespace Create_projeto::embedded {

struct File {
    std::string_view name;
    std::string_view content;
};

${modelo_dados}
inline constexpr std::array<File, ${vscode_total}> vscodeTemplates{{
${vscode_lista}}};

// Vazio se a ferramenta foi compilada sem .clang-format na raiz.
inline constexpr std::string_view clangFormat = ${clang_format_conteudo};

} // namespace Create_projeto::embedded
")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/modelos_embutidos.tmp "${modelos_conteudo}")
configure_file(${CMAKE_CURRENT_BINARY_DIR}/modelos_embutidos.tmp
               ${CMAKE_CURRENT_BINARY_DIR}/generated/Create_projeto/vscode_embedded.hpp COPYONLY)

add_executable(Create_projeto
    src/main.cpp
    src/cli.cpp
    src/project.cpp
    src/config_file.cpp
    src/package_manager.cpp
    src/templates.cpp
    src/cmake_support.cpp
    src/vscode.cpp
    src/build.cpp
    src/cmake_file_api.cpp
    src/util.cpp
)

target_include_directories(Create_projeto
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_compile_features(Create_projeto PRIVATE cxx_std_23)

# Avisos ao compilar a própria ferramenta (GCC/Clang).
option(CREATE_PROJETO_WARNINGS "Compila o Create_projeto com -Wall -Wextra e avisos extras" ON)
option(CREATE_PROJETO_WERROR "Trata avisos como erros ao compilar o Create_projeto" OFF)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    if(CREATE_PROJETO_WARNINGS)
        target_compile_options(Create_projeto PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    endif()
    if(CREATE_PROJETO_WERROR)
        target_compile_options(Create_projeto PRIVATE -Werror)
    endif()
endif()

install(TARGETS Create_projeto RUNTIME DESTINATION bin)
