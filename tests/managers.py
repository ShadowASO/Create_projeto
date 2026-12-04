#!/usr/bin/env python3
"""python3 tests/managers.py /caminho/Create_projeto

Gerenciadores de dependências e opções de compilação. vcpkg, CPM e Hunter são
simulados (toolchain/arquivos falsos); FetchContent é real, com um arquivo .tar.gz e
um repositório git locais. CMake, compilação e execução são reais; nada é baixado.
"""
import json
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile

exe = str(Path(sys.argv[1]).resolve())


def invoke(args, cwd, success=True, env=None):
    result = subprocess.run([exe, *args], cwd=cwd, env=env, text=True, capture_output=True)
    assert (result.returncode == 0) == success, ' '.join(args) + '\n' + result.stdout + result.stderr
    return result


def compile_flags(project, build='build'):
    return ' '.join(entry['command'] for entry in json.loads((project / build / 'compile_commands.json').read_text()))


def section(conf, name):
    """Linhas não comentadas de uma seção de create_projeto.conf."""
    lines, current = [], None
    for raw in conf.splitlines():
        line = raw.split(' #')[0].strip()
        if line.startswith('[') and line.endswith(']'):
            current = line[1:-1]
        elif current == name and line and not line.startswith('#'):
            lines.append(line)
    return lines


# Pacote CMake falso (fakepkg::fakepkg) achado por find_package via CMAKE_PREFIX_PATH.
FAKE_CONFIG = '''add_library(fakepkg::fakepkg INTERFACE IMPORTED)
set_target_properties(fakepkg::fakepkg PROPERTIES INTERFACE_COMPILE_DEFINITIONS "FAKEPKG=${FAKEPKG_ORIGEM}")
'''

FAKE_MAIN = '''#include <iostream>
int main() { std::cout << "FAKEPKG=" << FAKEPKG << '\\n'; }
'''

# Toolchain vcpkg falso: torna o prefixo com fakepkg visível.
VCPKG_TOOLCHAIN = '''set(FAKEPKG_ORIGEM 1)
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_LIST_DIR}/../../../prefix")
'''

# CPM.cmake falso: implementa CPMAddPackage com FetchContent (mesmos argumentos).
CPM_MOCK = '''include(FetchContent)
set(CPM_MOCK_USADO ON)
function(CPMAddPackage)
    cmake_parse_arguments(A "" "NAME;URL;URL_HASH;GIT_REPOSITORY;GIT_TAG;EXCLUDE_FROM_ALL;SYSTEM" "OPTIONS" ${ARGN})
    foreach(opcao IN LISTS A_OPTIONS)
        string(REGEX MATCH "^([^ ]+) (.*)$" _ "${opcao}")
        set(${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
    endforeach()
    set(extra "")
    if(A_EXCLUDE_FROM_ALL)
        set(extra EXCLUDE_FROM_ALL)
    endif()
    if(A_URL)
        FetchContent_Declare(${A_NAME} URL "${A_URL}" DOWNLOAD_EXTRACT_TIMESTAMP TRUE ${extra})
    else()
        FetchContent_Declare(${A_NAME} GIT_REPOSITORY "${A_GIT_REPOSITORY}" GIT_TAG "${A_GIT_TAG}" ${extra})
    endif()
    FetchContent_MakeAvailable(${A_NAME})
    file(APPEND "${CMAKE_BINARY_DIR}/cpm.log" "${A_NAME} ${A_URL}${A_GIT_REPOSITORY} ${A_GIT_TAG} ${A_EXCLUDE_FROM_ALL} ${A_SYSTEM}\\n")
endfunction()
'''

# HunterGate falso: registra URL/SHA1 e hunter_add_package torna fakepkg visível.
HUNTER_GATE = '''macro(HunterGate)
    cmake_parse_arguments(HG "" "URL;SHA1" "" ${ARGN})
    file(WRITE "${CMAKE_BINARY_DIR}/hunter.log" "${HG_URL} ${HG_SHA1}\\n")
endmacro()
macro(hunter_add_package nome)
    file(APPEND "${CMAKE_BINARY_DIR}/hunter.log" "add ${nome} ${ARGN}\\n")
    set(FAKEPKG_ORIGEM 3)
    list(APPEND CMAKE_PREFIX_PATH "''' + '@PREFIX@' + '''")
endmacro()
'''

with tempfile.TemporaryDirectory(prefix="Create projeto pm ") as tmp:
    root = Path(tmp)
    prefix = root / 'prefix'
    (prefix / 'lib/cmake/fakepkg').mkdir(parents=True)
    (prefix / 'lib/cmake/fakepkg/fakepkgConfig.cmake').write_text(FAKE_CONFIG)

    # ------------------------------------------------------------------ ajuda
    out = invoke(['--help'], root).stdout
    assert '--pm' in out and '--warnings' in out and 'fetchcontent' in out
    assert '2.' in invoke(['--version'], root).stdout

    # ------------------------------------------------------- opções de compilação
    invoke(['--init', 'avisos_padrao', '--run'], root)
    flags = compile_flags(root / 'avisos_padrao')
    assert '-Wall' in flags and '-Wextra' in flags, flags
    assert '-Wall -Wextra' in section((root / 'avisos_padrao/create_projeto.conf').read_text(), 'compilacao')[0]

    for lang, std in (('cpp', '23'), ('cpp', '17'), ('c', '11'), ('c', '23')):
        name = f'estrito_{lang}{std}'
        invoke(['--init', name, '--lang', lang, '--std', std, '--warnings', 'estrito', '--werror', '--run'], root)
        flags = compile_flags(root / name)
        assert '-Wconversion' in flags and '-Werror' in flags and '-Wshadow' in flags, flags
        assert ('-Wold-style-cast' in flags) == (lang == 'cpp'), flags
        assert ('-Wstrict-prototypes' in flags) == (lang == 'c'), flags

    invoke(['--init', 'sem_avisos', '--avisos', 'nenhum', '--flags', '-O1', '--flags=-DEXTRA=7',
            '--flags', 'Debug: -DSO_DEBUG=1', '--link-flags', '-Wl,--as-needed', '--build'], root)
    project = root / 'sem_avisos'
    flags = compile_flags(project)
    assert '-Wall' not in flags and '-O1' in flags and '-DEXTRA=7' in flags and 'SO_DEBUG' not in flags, flags
    invoke(['--build', '--build-type', 'Debug'], project)
    assert '-DSO_DEBUG=1' in compile_flags(project)
    assert '--as-needed' in (project / 'build/build.ninja').read_text() if (project / 'build/build.ninja').exists() \
        else '--as-needed' in ''.join(p.read_text() for p in (project / 'build').rglob('link.txt'))
    # Editar [compilacao] reconfigura na compilação seguinte.
    conf = project / 'create_projeto.conf'
    conf.write_text(conf.read_text().replace('[compilacao]\n', '[compilacao]\n-DDO_CONF=1\n'))
    invoke(['--build'], project)
    assert '-DDO_CONF=1' in compile_flags(project)
    # Flags inválidas para o compilador falham na compilação, não na criação.
    invoke(['--init', 'flag_ruim', '--flags', '-opcao-inexistente-xyz', '--build'], root, False)
    assert (root / 'flag_ruim/create_projeto.conf').is_file()

    # Pasta de build personalizada: VS Code aponta para ela.
    invoke(['--init', 'vscode_dir', '--build-dir', 'build-alt'], root)
    settings = (root / 'vscode_dir/.vscode/c_cpp_properties.json').read_text()
    assert '${workspaceFolder}/build-alt/compile_commands.json' in settings, settings
    assert (root / 'vscode_dir/.gitignore').read_text().startswith('/build*/')

    # --target com --build compila só o target pedido.
    invoke(['--build', '--target', 'vscode_dir'], root / 'vscode_dir')
    assert (root / 'vscode_dir/build/bin/vscode_dir').is_file()

    # ---------------------------------------------------------------------- vcpkg
    vcpkg = root / 'vcpkg_root'
    (vcpkg / 'scripts/buildsystems').mkdir(parents=True)
    (vcpkg / 'scripts/buildsystems/vcpkg.cmake').write_text(VCPKG_TOOLCHAIN)
    env = dict(os.environ, VCPKG_ROOT=str(vcpkg))
    no_vcpkg = {k: v for k, v in os.environ.items() if k != 'VCPKG_ROOT'}
    invoke(['--init', 'com_vcpkg', '--pm', 'vcpkg', '--dep', 'fakepkg', '--dep', 'curl[ssl,http2]',
            '--find', 'fakepkg', '--link', 'fakepkg::fakepkg'], root, env=env)
    project = root / 'com_vcpkg'
    manifest = json.loads((project / 'vcpkg.json').read_text())
    assert manifest['dependencies'] == ['fakepkg', {'name': 'curl', 'features': ['ssl', 'http2']}], manifest
    conf = (project / 'create_projeto.conf').read_text()
    assert section(conf, 'pacotes') == ['fakepkg'] and section(conf, 'link') == ['fakepkg::fakepkg']
    assert 'gerenciador = vcpkg' in conf
    (project / 'src/main.cpp').write_text(FAKE_MAIN)
    assert 'FAKEPKG=1' in invoke(['--run'], project, env=env).stdout
    assert str(vcpkg) in (project / 'build/CMakeCache.txt').read_text()
    # Sem VCPKG_ROOT nem toolchain: erro claro antes do CMake (em pasta de build nova).
    result = invoke(['--build', '--build-dir', 'build-sem'], project, False, env=no_vcpkg)
    assert 'VCPKG_ROOT' in result.stderr, result.stderr
    # --install: configura sem compilar.
    invoke(['--install', '--build-dir', 'build-inst'], project, env=env)
    assert (project / 'build-inst/CMakeCache.txt').is_file() and not (project / 'build-inst/bin/com_vcpkg').exists()
    # Atalhos com vcpkg: versão ignorada com aviso.
    result = invoke(['--init', 'vcpkg_libs', '--pm', 'vcpkg', '--boost', '--boost-version', '1.80.0', '--poco'], root)
    assert 'ignorado' in result.stderr
    manifest = json.loads((root / 'vcpkg_libs/vcpkg.json').read_text())
    assert manifest['dependencies'] == ['boost-headers', 'poco'], manifest
    conf = (root / 'vcpkg_libs/create_projeto.conf').read_text()
    assert section(conf, 'pacotes') == ['Boost', 'Poco:Foundation,Net']
    assert section(conf, 'link') == ['Boost::headers', 'Poco::Foundation', 'Poco::Net']

    # ---------------------------------------------------- FetchContent (real, local)
    lib = root / 'src_libs/minhalib-1.2.0'
    lib.mkdir(parents=True)
    (lib / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(minhalib CXX)
set(MINHALIB_VALOR 0 CACHE STRING "")
add_library(minhalib STATIC minhalib.cpp)
add_library(minhalib::minhalib ALIAS minhalib)
target_include_directories(minhalib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(minhalib PUBLIC MINHALIB_VALOR=${MINHALIB_VALOR})
add_executable(ferramenta_da_lib main_lib.cpp)
target_link_libraries(ferramenta_da_lib PRIVATE minhalib)
''')
    (lib / 'minhalib.hpp').write_text('int minhalib();\n')
    (lib / 'minhalib.cpp').write_text('#include "minhalib.hpp"\nint minhalib() { return MINHALIB_VALOR; }\n')
    (lib / 'main_lib.cpp').write_text('int main() { return 0; }\n')
    archive = root / 'src_libs/minhalib-1.2.0.tar.gz'
    with tarfile.open(archive, 'w:gz') as tar:
        tar.add(lib, arcname='minhalib-1.2.0')

    git_lib = root / 'src_libs/gitlib'
    git_lib.mkdir()
    (git_lib / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(gitlib CXX)
add_library(gitlib INTERFACE)
target_include_directories(gitlib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
''')
    (git_lib / 'gitlib.hpp').write_text('inline int gitlib() { return 2; }\n')
    git = ['git', '-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'init.defaultBranch=main']
    subprocess.run([*git, 'init', '-q'], cwd=git_lib, check=True)
    subprocess.run([*git, 'add', '.'], cwd=git_lib, check=True)
    subprocess.run([*git, 'commit', '-qm', 'v1'], cwd=git_lib, check=True)
    subprocess.run([*git, 'tag', 'v1.0'], cwd=git_lib, check=True)
    (git_lib / 'gitlib.hpp').write_text('inline int gitlib() { return 99; }\n')  # pós-tag
    subprocess.run([*git, 'commit', '-qam', 'depois'], cwd=git_lib, check=True)

    DEPS_MAIN = '''#include <iostream>
#include "minhalib.hpp"
#include "gitlib.hpp"
int main() { std::cout << "DEPS " << minhalib() << gitlib() << '\\n'; }
'''
    invoke(['--init', 'com_fetch', '--pm', 'fetchcontent', '--dep', f'"{archive}" MINHALIB_VALOR=4',
            '--dep', f'gitlib="{git_lib}#v1.0"', '--link', 'minhalib::minhalib', '--link', 'gitlib'], root)
    project = root / 'com_fetch'
    conf = (project / 'create_projeto.conf').read_text()
    assert section(conf, 'dependencias') == [f'minhalib = "{archive}" MINHALIB_VALOR=4', f'gitlib = "{git_lib}#v1.0"'], \
        section(conf, 'dependencias')
    (project / 'src/main.cpp').write_text(DEPS_MAIN)
    # A dependência tem um executável próprio: --run deve ignorá-lo (build/_deps).
    assert 'DEPS 42' in invoke(['--run'], project).stdout
    assert not (project / 'build/bin/ferramenta_da_lib').exists()  # EXCLUDE_FROM_ALL
    # Avisos do projeto não valem para a dependência.
    deps_cmds = [e['command'] for e in json.loads((project / 'build/compile_commands.json').read_text())
                 if 'minhalib.cpp' in e['file']]
    assert deps_cmds and all('-Wextra' not in c for c in deps_cmds)

    # [dependencias] editado à mão também é aplicado.
    invoke(['--init', 'fetch_conf', '--pm', 'fetch'], root)
    project = root / 'fetch_conf'
    conf = (project / 'create_projeto.conf').read_text()
    conf = conf.replace('[dependencias]\n', f'[dependencias]\nminhalib = "{archive}" MINHALIB_VALOR=5   # comentário\n')
    (project / 'create_projeto.conf').write_text(conf.replace('[link]\n', '[link]\nminhalib::minhalib\n'))
    (project / 'src/main.cpp').write_text('#include <iostream>\n#include "minhalib.hpp"\n'
                                          'int main(){std::cout << "CONF " << minhalib() << "\\n";}\n')
    assert 'CONF 5' in invoke(['--run'], project).stdout

    # --------------------------------------------------------------- CPM (simulado)
    cache = root / 'cpm_cache'
    (cache / 'cpm').mkdir(parents=True)
    (cache / 'cpm/CPM_0.40.2.cmake').write_text(CPM_MOCK)
    env = dict(os.environ, CPM_SOURCE_CACHE=str(cache))
    invoke(['--init', 'com_cpm', '--pm', 'cpm', '--dep', f'minhalib="{archive}" MINHALIB_VALOR=6',
            '--link', 'minhalib::minhalib'], root, env=env)
    project = root / 'com_cpm'
    (project / 'src/main.cpp').write_text('#include <iostream>\n#include "minhalib.hpp"\n'
                                          'int main(){std::cout << "CPM " << minhalib() << "\\n";}\n')
    assert 'CPM 6' in invoke(['--run'], project, env=env).stdout
    log = (project / 'build/cpm.log').read_text()
    assert 'minhalib' in log and 'YES YES' in log, log  # EXCLUDE_FROM_ALL e SYSTEM

    # ------------------------------------------------------------ Hunter (simulado)
    invoke(['--init', 'com_hunter', '--pm', 'hunter', '--dep', 'fakepkg', '--dep', 'Boost:system,filesystem',
            '--find', 'fakepkg', '--link', 'fakepkg::fakepkg'], root)
    project = root / 'com_hunter'
    conf = (project / 'create_projeto.conf').read_text()
    assert section(conf, 'dependencias') == ['fakepkg', 'Boost:system,filesystem']
    (project / 'build/_create_projeto').mkdir(parents=True)
    (project / 'build/_create_projeto/HunterGate.cmake').write_text(
        HUNTER_GATE.replace('@PREFIX@', str(prefix)))
    (project / 'src/main.cpp').write_text(FAKE_MAIN)
    assert 'FAKEPKG=3' in invoke(['--run'], project).stdout
    log = (project / 'build/hunter.log').read_text()
    assert 'v0.26.12.tar.gz 6498c5d0dec25d7fffb2b0574ebaf265179b894d' in log, log
    assert 'add Boost COMPONENTS;system;filesystem' in log, log

    # ----------------------------------------------- atalhos Boost/POCO por gerenciador
    invoke(['--init', 'conan_libs', '--conan', '--boost', '--poco', '--poco-version', '1.15.4'], root)
    text = (root / 'conan_libs/conanfile.txt').read_text()
    assert 'boost/1.91.0' in text and 'poco/1.15.4' in text and 'without_cobalt' in text
    invoke(['--init', 'hunter_libs', '--pm', 'hunter', '--boost', '--poco'], root)
    conf = (root / 'hunter_libs/create_projeto.conf').read_text()
    assert section(conf, 'dependencias') == ['Boost', 'PocoCpp']
    assert section(conf, 'link') == ['Boost::boost', 'Poco::Foundation', 'Poco::Net']
    invoke(['--init', 'cpm_libs', '--pm', 'cpm', '--boost', '--poco'], root)
    conf = (root / 'cpm_libs/create_projeto.conf').read_text()
    deps = section(conf, 'dependencias')
    assert deps[0].startswith('Boost = https://github.com/boostorg/boost/releases/download/boost-1.92.0/'
                              'boost-1.92.0-cmake.tar.xz'), deps
    assert deps[1].startswith('Poco = gh:pocoproject/poco#poco-1.15.2-release ENABLE_TESTS=OFF'), deps
    assert section(conf, 'pacotes') == [] and section(conf, 'link') == ['Boost::headers', 'Poco::Foundation', 'Poco::Net']
    invoke(['--init', 'fetch_libs', '--pm', 'fetchcontent', '--boost', '--boost-version', '1.90.0'], root)
    assert 'boost-1.90.0/boost-1.90.0-cmake.tar.xz' in (root / 'fetch_libs/create_projeto.conf').read_text()
    invoke(['--init', 'drogon_vcpkg', '--pm', 'vcpkg', '--drogon'], root)
    assert 'drogon::app()' in (root / 'drogon_vcpkg/src/main.cpp').read_text()

    # ---------------------------------------------------------------------- erros
    for args in (['--init', 'x', '--dep', 'fmt/1.0'],                         # sem gerenciador
                 ['--init', 'x', '--pm', 'xyz'],
                 ['--init', 'x', '--pm', 'vcpkg', '--option', 'a:b=c'],        # --option só Conan
                 ['--init', 'x', '--pm', 'vcpkg', '--dep', 'Fmt'],             # porta inválida
                 ['--init', 'x', '--pm', 'conan', '--dep', 'fmt'],             # falta /versão
                 ['--init', 'x', '--pm', 'cpm', '--dep', 'qualquer'],          # origem desconhecida
                 ['--init', 'x', '--pm', 'cpm', '--dep', 'gh:a/b#1 SEMIGUAL'],
                 ['--init', 'x', '--pm', 'hunter', '--dep', 'a b'],
                 ['--init', 'x', '--conan', '--pm', 'vcpkg'],
                 ['--init', 'x', '--boost'],                                    # sem gerenciador
                 ['--init', 'x', '--pm', 'cpm', '--boost-version', '1.0'],      # sem --boost
                 ['--init', 'x', '--warnings', 'muitos'],
                 ['--init', 'x', '--pm', 'hunter', '--lang', 'c', '--poco'],
                 ['--init', 'x', '--install'],                                  # nada a instalar
                 ['--init', 'x', '--pm', 'cpm', '--pm', 'vcpkg'],
                 ['--init', 'x', '--flags', 'a #b'],
                 ['--pm', 'cpm', '--build'],                                    # criação sem --init
                 ['--werror', '--build'],
                 ['--install', str(root / 'avisos_padrao')]):                   # projeto sem gerenciador
        invoke(args, root, False)
    assert not (root / 'x').exists()

    # [dependencias] com conan é recusado pelo CMake com mensagem clara.
    project = root / 'avisos_padrao'
    conf = (project / 'create_projeto.conf').read_text()
    (project / 'create_projeto.conf').write_text(conf.replace('[dependencias]\n', '[dependencias]\nfmt\n'))
    result = invoke(['--build'], project, False)
    assert 'gerenciador = cpm' in result.stdout + result.stderr, result.stdout + result.stderr

print('OK: --warnings/--werror/--flags/--link-flags, [compilacao], --build-dir no VS Code, --target com --build, '
      'vcpkg/CPM/Hunter simulados, FetchContent real (arquivo e git locais), atalhos Boost/POCO e erros.')
