#!/usr/bin/env python3
"""python3 tests/smoke.py /caminho/Create_projeto"""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

exe = str(Path(sys.argv[1]).resolve())
tool_root = Path(__file__).resolve().parent.parent
tool_vscode = tool_root / '.vscode'


def invoke(args, cwd, success=True, env=None):
    result = subprocess.run([exe, *args], cwd=cwd, env=env, text=True, capture_output=True)
    assert (result.returncode == 0) == success, result.stdout + result.stderr
    return result


def jsonc(path):
    """JSON com comentários // em linhas próprias (formato aceito pelo VS Code)."""
    lines = [l for l in path.read_text().splitlines() if not l.strip().startswith('//')]
    return json.loads('\n'.join(lines))


def normalize(text):
    """Remove os valores que o Create_projeto ajusta por projeto."""
    text = re.sub(r'("(?:C_Cpp\.default\.)?compileCommands"\s*:\s*)"[^"]*"', r'\1""', text)
    text = re.sub(r'"((?:C_Cpp\.default\.)?)c(?:pp)?Standard"(\s*:\s*)"[^"]*"', r'"\1STD"\2""', text)
    return re.sub(r'("compilerPath"\s*:\s*)"[^"]*"', r'\1""', text)


MODULAR_MAIN = r'''#include <iostream>
#include "soma/soma.hpp"
#include "hdr.hpp"
extern "C" int mult(int, int);
int main() { std::cout << "MODULOS " << soma::somar(2, 3) << mult(4, 5) << dobro(7) << '\n'; return 3; }
'''

CONAN_MOCK = '''#!/usr/bin/env python3
import json, pathlib, sys
args = sys.argv[1:]
with open(pathlib.Path(__file__).parent / 'conan.log', 'a') as log:
    log.write(' '.join(args) + '\\n')
kind = next(x.split('=',1)[1] for x in args if x.startswith('build_type='))
preset = 'conan-' + kind.lower()
pathlib.Path('CMakePresets.json').write_text(json.dumps({'version':3,'configurePresets':[{'name':preset,'generator':'Unix Makefiles','binaryDir':'${sourceDir}/build/build/' + kind,'cacheVariables':{'CMAKE_BUILD_TYPE':kind}}]}))
'''

with tempfile.TemporaryDirectory(prefix="Create projeto ' ") as tmp:
    root = Path(tmp)

    # Projetos C++.
    for standard in ('17', '20', '23'):
        name = 'cpp' + standard
        invoke(['--init', name, '--std', standard], root)
        project = root / name
        source = (project / 'src/main.cpp').read_bytes()
        result = invoke(['--run'], project)
        assert 'Projeto: ' + name in result.stdout
        assert (project / 'build/bin' / name).is_file()
        assert (project / 'src/main.cpp').read_bytes() == source
        result = invoke(['--run', str(project)], root)
        assert 'Projeto: ' + name in result.stdout
        invoke(['--build', '--path', str(project), '--build-type', 'Debug'], root)
        assert (project / 'build/compile_commands.json').is_file()
        settings = jsonc(project / '.vscode/settings.json')
        if 'C_Cpp.default.cppStandard' in settings:
            assert settings['C_Cpp.default.cppStandard'] == 'c++' + standard
        if 'C_Cpp.default.compileCommands' in settings:
            assert settings['C_Cpp.default.compileCommands'] == '${workspaceFolder}/build/compile_commands.json'
        # .clang-format idêntico ao da ferramenta.
        if (tool_root / '.clang-format').is_file():
            assert (project / '.clang-format').read_bytes() == (tool_root / '.clang-format').read_bytes()
        # .vscode igual à da ferramenta, exceto valores dependentes do projeto.
        if tool_vscode.is_dir():
            expected = sorted(f.name for f in tool_vscode.iterdir() if f.is_file())
            assert sorted(f.name for f in (project / '.vscode').iterdir()) == expected
            for file in expected:
                assert normalize((project / '.vscode' / file).read_text()) == \
                    normalize((tool_vscode / file).read_text()), file

    # Projetos C.
    for standard in ('99', '11', '17', '23'):
        name = 'c' + standard
        invoke(['--init', name, '--lang', 'c', '--std', standard], root)
        project = root / name
        assert (project / 'src/main.c').is_file() and not (project / 'src/main.cpp').exists()
        assert 'LANGUAGES C\n' in (project / 'CMakeLists.txt').read_text()
        result = invoke(['--run'], project)
        assert 'Projeto: ' + name in result.stdout and 'C standard:' in result.stdout
        props = jsonc(project / '.vscode/c_cpp_properties.json')['configurations'][0]
        assert props['cStandard'] == 'c' + standard and 'cppStandard' not in props
        assert not props['compilerPath'].endswith('++')
        assert (project / '.clang-format').is_file() == (tool_root / '.clang-format').is_file()

    invoke(['--init', 'combined', '--run'], root)
    invoke(['--init', 'cpp17'], root, False)
    invoke(['--run'], root, False)
    invoke(['--build', 'missing'], root, False)
    for args in (['legacy_name'], ['--init'], ['--init', '../escape'],
                 ['--std', '20', '--run'], ['--init', 'bad name'],
                 ['--init', 'invalid', '--std', '23abc'], ['--run=true'],
                 ['--init', 'invalid', '--boost'], ['--target', 'test', '--build'],
                 ['--run', '.', '--path', '.'], ['--init', 'x', 'unexpected'],
                 ['--init', 'x', '--lang', 'c', '--boost', '--conan'], ['--init', 'x', '--lang', 'c', '--drogon'],
                 ['--init', 'x', '--lang', 'c', '--std', '20'], ['--init', 'x', '--std', '11'],
                 ['--init', 'x', '--lang', 'java'], ['--init', 'x', '--module', 'semigual'],
                 ['--init', 'x', '--module', 'm=nao_existe'], ['--init', 'x', '--module', 'a b=.'],
                 ['--lang', 'c', '--build']):
        invoke(args, root, False)
    assert not (root / 'invalid').exists() and not (root / 'x').exists()

    # Nome com espaços nas pontas é normalizado e compilado no lugar certo.
    assert 'Projeto: aparado' in invoke(['--init', ' aparado ', '--run'], root).stdout

    # Módulos: pasta simples (src/ + include/, tests/ ignorado), pasta com CMakeLists
    # (C dentro de projeto C++, executável próprio ignorado por --run) e só cabeçalhos.
    libs = root / 'libs'
    (libs / 'soma/src').mkdir(parents=True)
    (libs / 'soma/include/soma').mkdir(parents=True)
    (libs / 'soma/tests').mkdir()
    (libs / 'soma/include/soma/soma.hpp').write_text('namespace soma { int somar(int a, int b); }\n')
    (libs / 'soma/src/soma.cpp').write_text('#include "soma/soma.hpp"\nint soma::somar(int a, int b) { return a + b; }\n')
    (libs / 'soma/tests/teste.cpp').write_text('int main() { return 1; }\n')
    (libs / 'com cmake').mkdir()
    (libs / 'com cmake/CMakeLists.txt').write_text(
        'add_library(mult STATIC mult.c)\ntarget_include_directories(mult PUBLIC .)\nadd_executable(teste_mult mult.c)\n')
    (libs / 'com cmake/mult.c').write_text('int mult(int a, int b) { return a * b; }\n')
    (libs / 'hdr').mkdir()
    (libs / 'hdr/hdr.hpp').write_text('inline int dobro(int x) { return 2 * x; }\n')
    invoke(['--init', 'modular', '--module', 'soma=libs/soma', '--module', 'mult=libs/com cmake',
            '--module', 'hdr=' + str(libs / 'hdr')], root)
    project = root / 'modular'
    conf = (project / 'create_projeto.conf').read_text()
    assert 'soma = ../libs/soma\n' in conf and 'mult = ../libs/com cmake\n' in conf
    assert 'hdr = ' + str(libs / 'hdr') + '\n' in conf
    (project / 'src/main.cpp').write_text(MODULAR_MAIN)
    (project / 'src/extra.cpp').write_text('void extra() {}\n')  # fonte novo, sem editar o CMake
    result = invoke(['--run'], project, False)
    assert result.returncode == 3 and 'MODULOS 52014' in result.stdout, result.stdout + result.stderr
    # Alterar create_projeto.conf reconfigura na próxima compilação.
    conf = conf.replace('padrao = 23', 'padrao = 17')
    (project / 'create_projeto.conf').write_text(conf + 'm\n')  # [link] é a última seção
    invoke(['--build'], project)
    assert '-std=c++17' in (project / 'build/compile_commands.json').read_text()
    (project / 'create_projeto.conf').write_text(conf.replace('[modulos]\n', '[modulos]\nfalta = ../nao_existe\n'))
    assert 'nao_existe' in invoke(['--build'], project, False).stderr

    # Projeto da versão 1.2 (sem create_projeto.conf, com .create_projeto).
    legacy = root / 'legacy'
    legacy.mkdir()
    (legacy / '.create_projeto').write_text('20\nDebug\n')
    (legacy / 'main.cpp').write_text('#include <iostream>\nint main(){std::cout << "LEGACY " << __cplusplus << "\\n";}\n')
    (legacy / 'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.24)\nproject(legacy CXX)\nset(CMAKE_CXX_STANDARD 20)\nadd_executable(legacy main.cpp)\n')
    assert 'LEGACY 2020' in invoke(['--run'], legacy).stdout
    assert 'CMAKE_BUILD_TYPE:STRING=Debug' in (legacy / 'build/CMakeCache.txt').read_text()

    invoke(['--init', 'all_deps', '--conan', '--boost', '--poco', '--drogon'], root)
    assert 'boost/' in (root / 'all_deps/conanfile.txt').read_text()

    # Projeto CMake genérico: nome diferente da pasta, saída personalizada, vários targets.
    generic = root / 'other_folder'
    generic.mkdir()
    (generic / 'main.cpp').write_text('#include <iostream>\nint main(){std::cout << "GENERIC-RUN\\n";}\n')
    (generic / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(Independent LANGUAGES CXX)
add_executable(first main.cpp)
add_executable(second main.cpp)
set_target_properties(first PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/custom")
''')
    invoke(['--run', '--path', str(generic)], root, False)
    assert 'GENERIC-RUN' in invoke(['--run', str(generic), '--target', 'first'], root).stdout

    # Variáveis CMake (-D e [cmake]), --build-dir e -j em projeto CMake existente.
    demo = root / 'demo cache'
    demo.mkdir()
    (demo / 'main.cpp').write_text(
        '#include <iostream>\n#include "valores.h"\nint main(){std::cout << "USE_X=" << USE_X << " VALOR=" << VALOR'
        ' << " PREFIXO=" << PREFIXO << "\\n";}\n')
    (demo / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(demo CXX)
option(DEMO_USE_X "usa X" OFF)
set(DEMO_VALOR "padrao" CACHE STRING "")
if(DEMO_USE_X)
    set(X 1)
else()
    set(X 0)
endif()
file(CONFIGURE OUTPUT valores.h CONTENT [[
#define USE_X @X@
#define VALOR "@DEMO_VALOR@"
#define PREFIXO "@CMAKE_PREFIX_PATH@"
]] @ONLY)
add_executable(demo main.cpp)
target_include_directories(demo PRIVATE ${CMAKE_BINARY_DIR})
''')
    assert 'USE_X=0 VALOR=padrao' in invoke(['--run'], demo).stdout
    out = invoke(['--run', '-DDEMO_USE_X=ON', '--build-dir', 'build-x', '-j', '2'], demo).stdout
    assert 'USE_X=1' in out, out
    assert 'DEMO_USE_X:BOOL=ON' in (demo / 'build-x/CMakeCache.txt').read_text()
    assert 'DEMO_USE_X:BOOL=OFF' in (demo / 'build/CMakeCache.txt').read_text()
    # Cache preservado: sem -D, a pasta build-x continua com ON.
    assert 'USE_X=1' in invoke(['--run', '--build-dir=build-x', '-j1'], demo).stdout
    assert 'USE_X=1' in invoke(['--run', str(demo), '-D', 'DEMO_USE_X:BOOL=ON', '--jobs', '3'], root).stdout
    # [cmake] em create_projeto.conf (só essa seção), com ~/ e aspas; -D prevalece sobre o arquivo.
    (demo / 'create_projeto.conf').write_text(
        '[cmake]\nDEMO_VALOR = "do conf"  # comentário\nCMAKE_PREFIX_PATH = ~/pref;/opt/x\n')
    out = invoke(['--run'], demo).stdout
    assert 'VALOR=do conf' in out and 'PREFIXO=' + os.environ['HOME'] + '/pref;/opt/x' in out, out
    assert 'VALOR=cli' in invoke(['--run', '-DDEMO_VALOR=cli'], demo).stdout
    assert 'CMAKE_BUILD_TYPE:STRING=Release' in (demo / 'build/CMakeCache.txt').read_text()
    (demo / 'create_projeto.conf').write_text('[cmake]\nsem igual\n')
    assert '[cmake]' in invoke(['--build'], demo, False).stderr
    (demo / 'create_projeto.conf').write_text('[cmake]\nCMAKE_BUILD_TYPE = Debug\n')
    assert '--build-type' in invoke(['--build'], demo, False).stderr
    (demo / 'create_projeto.conf').unlink()
    for args in (['-DX=1'], ['--init', 'x', '-DX=1'], ['--build', '-D', 'semigual'], ['--build', '-D=X'],
                 ['--build', '-DCMAKE_BUILD_TYPE=Debug'], ['--build', '-DX:FOO=1'], ['--build', '-D1X=2'],
                 ['--build', '-j', '0'], ['--build', '-jx'], ['--build', '--jobs'], ['--install', '-j', '2'],
                 ['--build-dir', 'b'], ['--build', '--build-dir', '.'], ['--build', '--build-dir', './'],
                 ['--build', '--build-dir', 'a', '--build-dir', 'b'],
                 ['--init', 'x', '--conan', '--build', '--build-dir', 'b']):
        invoke(args, demo, False)
    assert not (demo / 'x').exists() and not (demo / 'b').exists()

    # Projeto gerado: [cmake] no conf e executável em <pasta de build>/bin.
    invoke(['--init', 'pasta_build', '--run', '--build-dir', 'build-alt', '-j', '2'], root)
    assert (root / 'pasta_build/build-alt/bin/pasta_build').is_file()
    assert not (root / 'pasta_build/build').exists()
    assert '[cmake]\n' in (root / 'pasta_build/create_projeto.conf').read_text()
    assert 'Projeto: pasta_build' in invoke(['--run'], root / 'pasta_build').stdout
    assert (root / 'pasta_build/build/bin/pasta_build').is_file()

    # Conan simulado, CMake/compilação/execução reais.
    mock = root / 'mock'
    mock.mkdir()
    tool = mock / 'conan'
    tool.write_text(CONAN_MOCK)
    tool.chmod(0o755)
    env = dict(os.environ, PATH=str(mock) + os.pathsep + os.environ['PATH'])
    assert 'Projeto: conan_flow' in invoke(['--init', 'conan_flow', '--conan', '--std', '20', '--run'], root, env=env).stdout
    assert 'Projeto: conan_flow' in invoke(['--run', '--build-type', 'Debug'], root / 'conan_flow', env=env).stdout
    assert 'compiler.cppstd=20' in (mock / 'conan.log').read_text()
    (mock / 'conan.log').unlink()
    assert 'Projeto: conan_c' in invoke(['--init', 'conan_c', '--lang', 'c', '--conan', '--run'], root, env=env).stdout
    assert 'cppstd' not in (mock / 'conan.log').read_text()
    props = jsonc(root / 'conan_c/.vscode/c_cpp_properties.json')['configurations'][0]
    assert props['compileCommands'] == '${workspaceFolder}/build/build/Release/compile_commands.json'

    broken = root / 'broken'
    invoke(['--init', 'broken'], root)
    (broken / 'src/main.cpp').write_text('this is not valid C++;')
    result = invoke(['--run'], broken, False)
    assert 'Executando:' not in result.stdout
    assert (broken / 'src/main.cpp').is_file()

print('OK: init, build/run local e por caminho, C++17/20/23, C99/11/17/23, módulos, create_projeto.conf, '
      '.vscode, projetos 1.2, targets CMake, -D/[cmake], --build-dir, -j, Conan simulado e falhas.')
