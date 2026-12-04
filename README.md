# Create_projeto 2.0

O Create_projeto é um utilitário que foi desenvolvido com o propósito de criar rapidamente projetos de aplicações desenvolvidas em C ou C++. Ele deve funcionar com opções que permitam obter as funcionalidades de criação e configuração do projeto, como o cargo do rust e o go mod; Ele já vem com várias opções que configuram projetos para boost, poco, drogon. Permite configurar o projeto para usar o conan, o vcpkg, o CPM.cmake, o Hunter ou o FetchContent. É um aplicativo bem versátil e que acelera a criação e configuração de projetos.

Cria estruturas iniciais de projetos CMake em C++ ou C e configura, compila e executa projetos CMake existentes. Plataforma: Linux/POSIX. O gerador requer C++23; os projetos criados podem usar C++17, C++20 ou C++23, ou C99, C11, C17 ou C23.

## Novidades da 2.0

- **Gerenciadores de dependências**: `--pm conan | vcpkg | cpm | hunter | fetchcontent` e `--dep <especificação>` (repetível), com a sintaxe de cada gerenciador. `--conan` e `--requires` continuam funcionando.
- **Atalhos `--boost` e `--poco` em todos os gerenciadores**: cada um recebe o pacote, o `find_package` e a linkagem adequados.
- **Opções de compilação**: seções `[compilacao]` e `[ligacao]` em `create_projeto.conf`, preenchidas na criação por `--warnings nenhum|basico|estrito`, `--werror`, `--flags` e `--link-flags`. Projetos novos já vêm com `-Wall -Wextra`.
- **`find_package` e linkagem no `create_projeto.conf`** (`[pacotes]`, `[prefixos]`, `[link]`): adicionar uma biblioteca depois da criação é editar o arquivo e compilar.
- **`--install`** vale para qualquer gerenciador; **`--target`** também funciona com `--build`.
- Correções: a `.vscode` respeita `--build-dir`; `--run` ignora executáveis das dependências baixadas; o `.gitignore` cobre todas as pastas `build*`; opções de valor único repetidas e `--boost-version` sem `--boost` passaram a ser recusadas; a ajuda sai na saída padrão.
- Arquitetura: linha de comando com tabela única de opções (`cli.cpp`), gerenciadores isolados (`package_manager.cpp`), módulo CMake (`cmake_support.cpp`), compilação/execução (`build.cpp`) e CMake File API (`cmake_file_api.cpp`) em arquivos próprios.

## Compilar e instalar

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
./build/Create_projeto --help
sudo cmake --install build --prefix /usr/local
```

A ferramenta é compilada com `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` (opção `CREATE_PROJETO_WARNINGS`, ligada por padrão). Para tratar avisos como erros: `-DCREATE_PROJETO_WERROR=ON`.

## Criar um projeto novo

A criação exige explicitamente `--init <nome>`:

```bash
Create_projeto --init meu_app
Create_projeto --init meu_app --std 20
Create_projeto --init util_c --lang c
Create_projeto --init util_c --lang c --std 11 --run
Create_projeto --init meu_app --warnings estrito --werror --run
Create_projeto --init meu_app --module netcore=../netcore --run
Create_projeto --init meu_app --pm conan --boost --build
Create_projeto --init meu_app --pm vcpkg --dep fmt --find fmt --link fmt::fmt --run
Create_projeto --init meu_app --pm cpm --dep gh:fmtlib/fmt#11.2.0 --link fmt::fmt --run
Create_projeto --init meu_app --pm fetchcontent --poco --run
Create_projeto --init servidor --drogon
Create_projeto --init meu_app --path /caminho/pasta_pai --run
```

Com `--init`, `--build`, `--run` e `--install` atuam no projeto recém-criado. `--path` indica a pasta pai onde ele será criado. Diretórios existentes não são sobrescritos, e nenhum arquivo é criado se uma opção for inválida.

## Arquivo create_projeto.conf

Cada projeto novo recebe `create_projeto.conf` na raiz. Ele é lido pelo Create_projeto (`--build`/`--run`/`--install`) e pelo próprio CMakeLists.txt (via `cmake/create_projeto.cmake`), então basta editá-lo e compilar de novo; o CMake reconfigura sozinho.

```ini
[projeto]
linguagem = cpp       # definida na criação: c ou cpp
padrao = 23           # C++: 17, 20 ou 23 | C: 99, 11, 17 ou 23
build_type = Release  # padrão para --build/--run
gerenciador = cpm     # nenhum, conan, vcpkg, cpm, hunter ou fetchcontent

[cmake]
# NOME = valor  → repassado como -DNOME=valor ao configurar
CMAKE_PREFIX_PATH = ~/.local/netcore

[compilacao]
-Wall -Wextra
Debug: -fsanitize=address,undefined -fno-omit-frame-pointer

[ligacao]
Debug: -fsanitize=address,undefined

[dependencias]
fmt = gh:fmtlib/fmt#11.2.0

[pacotes]
Threads MODULE

[prefixos]
/opt/minhas_libs

[modulos]
netcore = ../netcore

[include]
/opt/algo/include

[link]
fmt::fmt
Threads::Threads
```

- Caminhos relativos partem da raiz do projeto; `~/` indica a pasta pessoal; comentários começam com `#` (no meio da linha, precedidos de espaço).
- **[projeto]**: `gerenciador` define como as dependências são obtidas (veja a seção seguinte).
- **[cmake]**: variáveis de cache do CMake, uma por linha (veja *Variáveis CMake*).
- **[compilacao]** e **[ligacao]**: veja *Opções de compilação*.
- **[dependencias]**: dependências de `cpm`, `fetchcontent` e `hunter` (com `conan` e `vcpkg` ficam em `conanfile.txt` e `vcpkg.json`).
- **[pacotes]**: um `find_package` por linha: `Pacote`, `Pacote:Comp1,Comp2` (modo CONFIG) ou `Pacote MODULE` (usa um `FindPacote.cmake`, como `Threads`).
- **[prefixos]**: pastas extras para o `find_package` (`CMAKE_PREFIX_PATH`).
- **[modulos]**: cada linha `nome = caminho` gera ou inclui o target `nome` e o liga ao executável.
  - Pasta **com** CMakeLists.txt: incluída com `add_subdirectory` (somente o que for usado é compilado). `nome` deve ser o target definido por ela, inclusive na forma `lib::lib`.
  - Pasta **sem** CMakeLists.txt: os fontes de `src/` (ou da própria pasta, ignorando `build*`, `tests`, `examples` e pastas ocultas) formam a biblioteca estática `nome`; `include/` (ou a própria pasta) é exportado como include. Sem fontes, vira biblioteca só de cabeçalhos.
  - Módulos C podem ser usados em projetos C++ e vice-versa.
- **[include]** e **[link]**: pastas de cabeçalhos e bibliotecas/targets ligados ao executável, um por linha.
- `--module nome=caminho` (repetível) preenche `[modulos]` na criação. Caminho relativo é resolvido a partir da pasta atual e gravado relativo à raiz do projeto; caminho absoluto é gravado como está. `--find`, `--prefix` e `--link` preenchem `[pacotes]`, `[prefixos]` e `[link]`.

Todos os fontes de `src/` entram no executável; arquivos novos são detectados na próxima compilação, sem editar o CMakeLists.txt.

## Gerenciadores de dependências

Escolha o gerenciador com `--pm` na criação (fica em `gerenciador`, em `[projeto]`) e informe as dependências com `--dep`, uma por opção. A sintaxe de `--dep` é a de cada gerenciador:

| Gerenciador | Onde ficam as dependências | `--dep` | Exemplo |
| --- | --- | --- | --- |
| `conan` | `conanfile.txt` | `pacote/versão` | `--dep fmt/11.2.0` |
| `vcpkg` | `vcpkg.json` | `porta` ou `porta[recurso1,recurso2]` | `--dep fmt --dep curl[ssl]` |
| `cpm` | `[dependencias]` | `[nome=]origem [OPÇÃO=valor ...]` | `--dep gh:fmtlib/fmt#11.2.0` |
| `fetchcontent` | `[dependencias]` | igual ao `cpm` | `--dep "json=gh:nlohmann/json#v3.12.0 JSON_BuildTests=OFF"` |
| `hunter` | `[dependencias]` | `Pacote[:Comp1,Comp2]` | `--dep fmt --dep Boost:system` |

Em todos os casos, o `find_package` fica em `[pacotes]` (`--find`) e a linkagem em `[link]` (`--link`). Com `cpm` e `fetchcontent` não há `find_package`: a dependência é compilada junto com o projeto e já fornece os targets.

```bash
Create_projeto --init exemplo --pm conan  --dep fmt/11.2.0 --find fmt --link fmt::fmt --run
Create_projeto --init exemplo --pm vcpkg  --dep fmt        --find fmt --link fmt::fmt --run
Create_projeto --init exemplo --pm hunter --dep fmt        --find fmt --link fmt::fmt --run
Create_projeto --init exemplo --pm cpm    --dep gh:fmtlib/fmt#11.2.0  --link fmt::fmt --run
Create_projeto --init exemplo --pm fetchcontent --dep gh:fmtlib/fmt#11.2.0 --link fmt::fmt --run
```

**Origens de `cpm` e `fetchcontent`:**

- `gh:dono/repo#tag` (GitHub; também `gl:` para GitLab e `bb:` para Bitbucket); `gh:dono/repo@1.2.3` usa a tag `v1.2.3`;
- URL ou caminho de repositório git com `#tag`, `#branch` ou `#commit` (`https://…/repo.git#v1.0`, `/caminho/repo#main`);
- URL ou caminho de arquivo `.tar.gz`, `.tar.xz`, `.zip` etc., com verificação opcional: `https://…/lib-1.0.tar.gz#SHA256=<hash>`.

Origem com espaços vai entre aspas. O nome é deduzido do repositório ou do arquivo (`gh:fmtlib/fmt` → `fmt`, `lib-1.0.tar.gz` → `lib`); quando não der, use `nome=origem`. Cada `OPÇÃO=valor` vira uma variável para o CMakeLists.txt da dependência (por exemplo `FMT_TEST=OFF`). As dependências são incluídas com `EXCLUDE_FROM_ALL` e `SYSTEM`: só o que o projeto usa é compilado, e os avisos dos cabeçalhos delas não se misturam aos do projeto.

**Requisitos de cada gerenciador:**

- **conan**: Conan 2 no PATH e um perfil válido (`conan profile detect`). O fluxo usa `--output-folder=build` e presets `conan-release`, `conan-debug`, `conan-relwithdebinfo` ou `conan-minsizerel`; projetos Conan externos devem seguir essa convenção. Em projetos C, `compiler.cppstd` não é enviado. `--option` acrescenta opções a `[options]`. `--build-dir` não se aplica (o build fica em `build/build/<tipo>`).
- **vcpkg**: variável de ambiente `VCPKG_ROOT` apontando para a pasta do vcpkg, ou `CMAKE_TOOLCHAIN_FILE` em `[cmake]`. O CMakeLists.txt gerado configura o toolchain sozinho, e o vcpkg instala as dependências ao configurar. Para fixar versões, acrescente um `builtin-baseline` ao `vcpkg.json` (`vcpkg x-update-baseline --add-initial-baseline`).
- **cpm**: baixa o CPM.cmake 0.40.2 (com verificação SHA-256) na primeira configuração. Para outra versão, use `CP_CPM_VERSION` e `CP_CPM_SHA256` em `[cmake]` (deixe o hash vazio para não verificar). Defina `CPM_SOURCE_CACHE` (por exemplo `~/.cache/CPM`) para reaproveitar downloads entre projetos.
- **hunter**: baixa o `HunterGate.cmake` e usa o Hunter v0.26.12 (SHA1 verificado). Para outra versão, use `CP_HUNTER_URL` e `CP_HUNTER_SHA1` em `[cmake]`. Os pacotes ficam em `~/.hunter`.
- **fetchcontent**: só o CMake, sem nada a instalar.

`--install` instala as dependências e configura o projeto, sem compilar, com qualquer gerenciador. Em projetos existentes sem `create_projeto.conf`, o gerenciador é detectado por `conanfile.txt`/`conanfile.py` (conan) ou `vcpkg.json` (vcpkg).

### Boost, POCO e Drogon

`--boost` e `--poco` funcionam com qualquer gerenciador (exigem `--pm` e um projeto C++):

| Gerenciador | `--boost` | `--poco` |
| --- | --- | --- |
| conan | `boost/<versão>` (default 1.91.0), `Boost::headers` | `poco/<versão>` (default 1.15.2), `Poco::Foundation`, `Poco::Net` |
| vcpkg | porta `boost-headers`, `Boost::headers` | porta `poco` |
| hunter | `Boost`, `Boost::boost` | `PocoCpp` |
| cpm / fetchcontent | arquivo `boost-<versão>-cmake.tar.xz` do GitHub (default 1.92.0), `Boost::headers` | `gh:pocoproject/poco#poco-<versão>-release` (só Foundation e Net) |

- `--boost-version` e `--poco-version` valem para conan, cpm e fetchcontent. Com vcpkg e hunter vale a versão do repositório de pacotes, e a ferramenta avisa que a opção foi ignorada.
- Com cpm e fetchcontent, o Boost padrão é o 1.92.0, porque o pacote `-cmake` do 1.91.0 foi publicado no GitHub sob uma tag fora do padrão (`boost-1.91.0-1`). A primeira configuração baixa um arquivo grande (dezenas de MB) e prepara todas as bibliotecas do Boost; só as usadas são compiladas. Defina `CPM_SOURCE_CACHE` (cpm) para não repetir o download em cada projeto.
- Para usar bibliotecas compiladas do Boost, troque ou acrescente os targets em `[link]` (por exemplo `Boost::filesystem`) e, com conan, vcpkg e hunter, os componentes em `[pacotes]` (`Boost:filesystem`).
- `--drogon` procura o Drogon instalado no sistema (ou no prefixo do gerenciador) com `find_package`, em qualquer modo. O `main.cpp` gerado inicia um servidor na porta 8080.

## Opções de compilação

As opções de compilação ficam em `[compilacao]` (compilador) e `[ligacao]` (linker) do `create_projeto.conf` e valem só para o código do projeto, não para módulos e dependências. Cada linha pode ter uma ou mais opções; o prefixo `Debug:`, `Release:`, `RelWithDebInfo:` ou `MinSizeRel:` restringe a linha a essa configuração:

```ini
[compilacao]
-Wall -Wextra -Wpedantic
-O2 -march=native
Debug: -fsanitize=address,undefined -fno-omit-frame-pointer
Release: -DNDEBUG

[ligacao]
Debug: -fsanitize=address,undefined
```

Na criação:

- `--warnings nenhum|basico|estrito` (ou `--avisos`): conjunto de avisos gravado em `[compilacao]`. Default `basico` (`-Wall -Wextra`). O `estrito` acrescenta `-Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wformat=2 -Wnull-dereference -Wdouble-promotion -Wimplicit-fallthrough` e, em C++, `-Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual`; em C, `-Wstrict-prototypes -Wmissing-prototypes`.
- `--werror`: acrescenta `-Werror`.
- `--flags "<opções>"` e `--link-flags "<opções>"` (repetíveis): linhas extras em `[compilacao]` e `[ligacao]`, por exemplo `--flags "-O2 -march=native"` ou `--flags "Debug: -fsanitize=address"`. Valores que começam com `-` são aceitos sem `=`.

O `main.cpp`/`main.c` gerado compila sem avisos mesmo com `--warnings estrito --werror`.

## Variáveis CMake, pasta de build e paralelismo

Equivalente a `cmake -S . -B build-installed -DCMAKE_BUILD_TYPE=Release -DDEMO_USE_INSTALLED_NETCORE=ON -DCMAKE_PREFIX_PATH="$HOME/.local/netcore"` seguido de `cmake --build build-installed -j2`:

```bash
Create_projeto --build -DDEMO_USE_INSTALLED_NETCORE=ON -DCMAKE_PREFIX_PATH="$HOME/.local/netcore" \
    --build-dir build-installed -j 2
```

- **`-D NOME=valor`** (ou `-DNOME=valor`, `-DNOME:TIPO=valor`; repetível): variável de cache repassada ao configurar. Tipos aceitos: BOOL, STRING, PATH, FILEPATH, INTERNAL. Para o build type use `--build-type`.
- **Seção `[cmake]`** do `create_projeto.conf`: as mesmas variáveis, gravadas no projeto (`NOME = valor`, aspas externas opcionais, `~/` expandido no início de cada item de uma lista `a;b`). Outros caminhos relativos são repassados como estão. Funciona também em projetos CMake que não foram criados pela ferramenta: basta um `create_projeto.conf` com apenas a seção `[cmake]`. Um `-D` na linha de comando prevalece sobre o arquivo.
- As variáveis são aplicadas pelo Create_projeto (`--build`, `--run`, `--install`); um `cmake` executado à mão não lê `[cmake]` (as demais seções, sim). Como ficam no cache, continuam valendo nas compilações seguintes da mesma pasta de build. Apagar uma linha não a remove do cache: apague a pasta de build ou use `cmake -U NOME`.
- **`--build-dir <pasta>`**: pasta de build relativa à raiz do projeto (ou absoluta); default `build`. Permite manter configurações lado a lado, como `build` e `build-installed`. Com `--init`, a `.vscode` passa a apontar para essa pasta. Não se aplica a projetos Conan.
- **`-j N`** (ou `-jN`, `--jobs N`): compilações paralelas; o default é o número de núcleos da máquina.

## Pasta .vscode

A pasta `.vscode` dos projetos criados é uma cópia da `.vscode` da raiz desta ferramenta, embutida no executável durante a compilação (alterou um arquivo, recompile a ferramenta). Só os valores que dependem do projeto são ajustados: `compileCommands` (aponta para a pasta de build do projeto, inclusive a escolhida com `--build-dir`), `cppStandard` (em projetos C vira `cStandard`) e, em projetos C, `compilerPath` (`g++` → `gcc`).

Para trocar o modelo sem recompilar, coloque os arquivos em `~/.config/Create_projeto/vscode/` (ou `$XDG_CONFIG_HOME/Create_projeto/vscode/`); se essa pasta existir, ela tem prioridade.

## Formatação (.clang-format)

O `.clang-format` da raiz desta ferramenta é copiado sem alterações para cada projeto criado (C e C++). Ele segue a régua de 100 colunas da `.vscode`: indentação de 4 espaços, chaves de funções na linha seguinte, de `if`/`for`/`while` na mesma linha, `else` e `catch` após o `}`, e `&`/`*` junto ao tipo. Com a `.vscode` padrão, o VS Code formata ao salvar; na linha de comando, use `clang-format -i src/*.cpp`. Requer clang-format 14 ou superior.

Assim como a `.vscode`, ele é embutido ao compilar a ferramenta; um `~/.config/Create_projeto/.clang-format` tem prioridade sobre o embutido.

## Compilar e executar projetos existentes

Dentro da raiz que contém CMakeLists.txt:

```bash
Create_projeto --build
Create_projeto --run
Create_projeto --build --build-type Debug
Create_projeto --install
```

De outra pasta, informe o caminho de uma das formas:

```bash
Create_projeto --build /caminho/meu_app
Create_projeto --run ../meu_app
Create_projeto --run --path "/caminho com espaços/meu_app"
```

`--run` configura e compila antes de executar. A execução ocorre em primeiro plano e com a raiz do projeto como diretório de trabalho. Servidores permanecem ativos até serem interrompidos, por exemplo com Ctrl+C.

O executável é identificado pela CMake File API, inclusive quando o nome difere do nome da pasta ou a saída é personalizada; executáveis de módulos e de dependências baixadas por cpm/fetchcontent são ignorados. Se houver vários executáveis:

```bash
Create_projeto --run --target meu_servidor
```

`--target` compila apenas esse target (com `--build` ou `--run`) e, com `--run`, o executa. Sem essa opção, `--build` compila o conjunto padrão do CMake. A aplicação também pode compilar seu próprio projeto com `--build` na raiz do gerador.

## Variações e opções

| Opção | Função |
| --- | --- |
| `--init <nome>` | Cria projeto novo |
| `--path <caminho>` | Raiz existente; com --init, pasta pai |
| `--lang c\|cpp` | Linguagem do projeto novo; default cpp |
| `--std <padrão>` | C++: 17, 20, 23 (default 23); C: 99, 11, 17, 23 (default 17) |
| `--module <nome=caminho>` | Módulo em create_projeto.conf; repetível |
| `--build-type <tipo>` | Release, Debug, RelWithDebInfo ou MinSizeRel |
| `--pm <gerenciador>` | nenhum, conan, vcpkg, cpm, hunter ou fetchcontent (alias: --gerenciador) |
| `--conan` | O mesmo que --pm conan |
| `--dep <especificação>` | Dependência na sintaxe do gerenciador (alias: --requires); repetível |
| `--option <opção>` | Opção Conan; repetível |
| `--boost`, `--poco` | Atalhos para qualquer gerenciador |
| `--boost-version <versão>` | Default 1.91.0 (conan) ou 1.92.0 (cpm/fetchcontent) |
| `--poco-version <versão>` | Default 1.15.2 |
| `--drogon` | Drogon instalado no sistema (somente C++) |
| `--find <Pacote[:Comp1,Comp2]>` | find_package em [pacotes]; repetível |
| `--link <target>` | Linkagem em [link]; repetível |
| `--prefix <caminho>` | Prefixo de busca em [prefixos]; repetível |
| `--warnings <conjunto>` | nenhum, basico (default) ou estrito (alias: --avisos) |
| `--werror` | Avisos como erros |
| `--flags "<opções>"` | Opções de compilação em [compilacao]; repetível |
| `--link-flags "<opções>"` | Opções do linker em [ligacao]; repetível |
| `--install` | Instala dependências e configura, sem compilar |
| `--build`, `-build` | Configura e compila |
| `--run`, `-run` | Configura, compila e executa |
| `--target <nome>` | Target a compilar; com --run, executável a executar |
| `-D <NOME[:TIPO]=valor>` | Variável de cache CMake; repetível |
| `--build-dir <pasta>` | Pasta de build; default build |
| `-j`, `--jobs <N>` | Compilações paralelas; default: núcleos |
| `-h`, `--help` | Ajuda |
| `-v`, `--version` | Versão |

As opções de criação exigem `--init` e não alteram projetos existentes; nesses, edite o `create_projeto.conf`. Opções de valor único (como `--lang`, `--pm` e `--build-dir`) não podem ser repetidas. Linguagem, padrão, build type e gerenciador ficam em `create_projeto.conf`; projetos criados pela versão 1.2 (arquivo `.create_projeto`) e pelas versões 1.3 a 1.5 continuam funcionando. Em projetos sem esses metadados, o padrão de build é Release. O valor do cache CMake prevalece sobre o do arquivo e `--build-type` tem prioridade sobre ambos.

Com `--run`, o código de saída do programa é devolvido pelo Create_projeto; interrupção com Ctrl+C devolve 130.

## Arquivos gerados e tratamento de erros

São criados CMakeLists.txt, cmake/create_projeto.cmake, create_projeto.conf, src/main.cpp (ou src/main.c), include/, .gitignore, .vscode/, .clang-format e, conforme o gerenciador, conanfile.txt ou vcpkg.json. O executável dos projetos gerados fica em `<pasta de build>/bin/<nome>` (por padrão `build/bin/<nome>`). Não é necessário conhecer esse caminho para usar `--run`.

Nomes novos devem começar com letra ASCII ou sublinhado e conter letras ASCII, números, hífen e sublinhado. Caminhos existentes podem conter espaços. Argumentos inválidos são recusados antes de criar qualquer arquivo; falhas de instalação, configuração, compilação ou execução interrompem o fluxo com retorno diferente de zero. Um projeto criado é preservado se uma etapa posterior falhar.

## Estrutura do código

| Arquivo | Responsabilidade |
| --- | --- |
| `src/main.cpp` | Ponto de entrada: interpreta, cria e executa as operações |
| `src/cli.cpp` | Linha de comando: tabela de opções, validação cruzada e ajuda |
| `src/project.cpp` | Modelo (linguagem, padrões, avisos), validação e criação do projeto |
| `src/package_manager.cpp` | Gerenciadores: nomes, sintaxe de `--dep`, atalhos Boost/POCO/Drogon, conanfile.txt e vcpkg.json |
| `src/config_file.cpp` | Geração e leitura do create_projeto.conf |
| `src/templates.cpp` | CMakeLists.txt, main, .gitignore |
| `src/cmake_support.cpp` | cmake/create_projeto.cmake dos projetos gerados |
| `src/vscode.cpp` | .vscode e .clang-format embutidos ou do usuário |
| `src/build.cpp` | --install, --build e --run |
| `src/cmake_file_api.cpp` | Localização do executável pela CMake File API |
| `src/util.cpp` | Funções de texto compartilhadas |

## Testes

```bash
python3 tests/smoke.py ./build/Create_projeto
python3 tests/managers.py ./build/Create_projeto
```

`smoke.py` verifica criação explícita, operações na raiz atual e por caminho, projetos C++17/20/23 e C99/11/17/23, módulos dos três tipos, edição de create_projeto.conf, cópia da .vscode, compatibilidade com projetos 1.2, diretórios com espaços/apóstrofos, projetos CMake genéricos, seleção de targets, variáveis `-D`/`[cmake]`, `--build-dir`, `-j`, Conan simulado e falhas.

`managers.py` verifica `--warnings`/`--werror`/`--flags`/`--link-flags` (C e C++ estritos com `-Werror`), edição de `[compilacao]`, `--build-dir` na `.vscode`, `--target` com `--build`, vcpkg, CPM e Hunter simulados, FetchContent real com arquivo `.tar.gz` e repositório git locais (incluindo opções `OPÇÃO=valor` e executáveis de dependências ignorados pelo `--run`), atalhos Boost/POCO para cada gerenciador e mensagens de erro.

Nos dois, CMake, compilação e execução são reais; nada é baixado da internet.
