#include "Create_projeto/cli.hpp"
#include "Create_projeto/config_file.hpp"
#include "Create_projeto/package_manager.hpp"
#include "Create_projeto/version.hpp"

#include <array>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <set>
#include <string_view>

namespace Create_projeto {
namespace {
namespace fs = std::filesystem;

enum class Opt {
    Init, Path, Lang, Std, BuildType, Module, Pm, Conan, Dep, Option, Find, Link, Prefix,
    Boost, Poco, Drogon, BoostVersion, PocoVersion, Warnings, Werror, Flags, LinkFlags,
    Build, Run, Install, Target, Jobs, BuildDir, Help, Version,
};

struct Spec {
    std::string_view name;
    Opt id;
    bool value;      // exige valor (--opção valor ou --opção=valor)
    bool creation;   // só vale com --init
    bool repeatable; // pode aparecer mais de uma vez
    bool dashValue;  // o valor pode começar com '-' (opções de compilador)
};

// Tabela única de opções: nomes, aliases e características.
constexpr std::array specs{
    Spec{"--init", Opt::Init, true, false, false, false},
    Spec{"--path", Opt::Path, true, false, false, false},
    Spec{"--lang", Opt::Lang, true, true, false, false},
    Spec{"--std", Opt::Std, true, true, false, false},
    Spec{"--build-type", Opt::BuildType, true, false, false, false},
    Spec{"--module", Opt::Module, true, true, true, false},
    Spec{"--pm", Opt::Pm, true, true, false, false},
    Spec{"--gerenciador", Opt::Pm, true, true, false, false},
    Spec{"--conan", Opt::Conan, false, true, true, false},
    Spec{"--dep", Opt::Dep, true, true, true, false},
    Spec{"--requires", Opt::Dep, true, true, true, false},
    Spec{"--option", Opt::Option, true, true, true, false},
    Spec{"--find", Opt::Find, true, true, true, false},
    Spec{"--link", Opt::Link, true, true, true, false},
    Spec{"--prefix", Opt::Prefix, true, true, true, false},
    Spec{"--boost", Opt::Boost, false, true, true, false},
    Spec{"--poco", Opt::Poco, false, true, true, false},
    Spec{"--drogon", Opt::Drogon, false, true, true, false},
    Spec{"--boost-version", Opt::BoostVersion, true, true, false, false},
    Spec{"--poco-version", Opt::PocoVersion, true, true, false, false},
    Spec{"--warnings", Opt::Warnings, true, true, false, false},
    Spec{"--avisos", Opt::Warnings, true, true, false, false},
    Spec{"--werror", Opt::Werror, false, true, true, false},
    Spec{"--flags", Opt::Flags, true, true, true, true},
    Spec{"--link-flags", Opt::LinkFlags, true, true, true, true},
    Spec{"--build", Opt::Build, false, false, true, false},
    Spec{"-build", Opt::Build, false, false, true, false},
    Spec{"--run", Opt::Run, false, false, true, false},
    Spec{"-run", Opt::Run, false, false, true, false},
    Spec{"--install", Opt::Install, false, false, true, false},
    Spec{"--target", Opt::Target, true, false, false, false},
    Spec{"--jobs", Opt::Jobs, true, false, false, false},
    Spec{"--build-dir", Opt::BuildDir, true, false, false, false},
    Spec{"--help", Opt::Help, false, false, true, false},
    Spec{"-h", Opt::Help, false, false, true, false},
    Spec{"--version", Opt::Version, false, false, true, false},
    Spec{"-v", Opt::Version, false, false, true, false},
};

const Spec* findSpec(std::string_view name)
{
    for (const auto& spec : specs)
        if (spec.name == name) return &spec;
    return nullptr;
}

std::string trimmed(const std::string& value)
{
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string::npos) return {};
    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

// Opções lidas, antes da validação cruzada.
struct Raw {
    std::optional<std::string> init;
    std::optional<std::string> path;
    std::optional<std::string> lang;
    std::optional<std::string> standard;
    std::optional<std::string> buildType;
    std::optional<std::string> manager;
    bool conan{false};
    std::optional<std::string> boostVersion;
    std::optional<std::string> pocoVersion;
    std::optional<std::string> warnings;
    std::optional<std::string> jobs;
    std::optional<std::string> buildDir;
    std::optional<std::string> target;
    bool boost{false}, poco{false}, drogon{false}, werror{false};
    bool build{false}, run{false}, install{false};
    bool creationOptions{false};
    std::vector<std::string> modules, deps, conanOptions, finds, links, prefixes, flags, linkFlags;
    std::vector<std::string> definitions;
    std::vector<std::string> positional;
};

Raw readArguments(int argc, char** argv, CommandLine::Action& action)
{
    Raw raw;
    std::set<Opt> seen;
    auto takeValue = [&](int& i, const std::string& option, const std::string& inlineValue, bool dashValue) {
        if (!inlineValue.empty()) return inlineValue;
        if (i + 1 >= argc) throw UsageError("a opção " + option + " exige um valor");
        std::string value = argv[++i];
        if (value.empty() || (value.starts_with("-") && !dashValue))
            throw UsageError("a opção " + option + " exige um valor");
        return value;
    };
    auto once = [](std::optional<std::string>& slot, const std::string& option, std::string value) {
        if (slot) throw UsageError(option + " informado mais de uma vez");
        slot = std::move(value);
    };

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (!arg.starts_with("-") || arg == "-") {
            raw.positional.push_back(arg);
            continue;
        }
        // -D NOME=valor / -DNOME=valor (como no cmake).
        if (arg.starts_with("-D")) {
            raw.definitions.push_back(arg == "-D" ? takeValue(i, "-D", "", false) : arg.substr(2));
            continue;
        }
        // -j N / -jN / -j=N
        if (arg.starts_with("-j")) {
            auto value = arg == "-j" ? takeValue(i, "-j", "", false) : arg.substr(arg.starts_with("-j=") ? 3 : 2);
            once(raw.jobs, "-j/--jobs", value);
            continue;
        }

        std::string name = arg;
        std::string inlineValue;
        if (const auto eq = arg.find('='); eq != std::string::npos) {
            name = arg.substr(0, eq);
            inlineValue = arg.substr(eq + 1);
        }
        const auto* spec = findSpec(name);
        if (!spec) throw UsageError("opção desconhecida: " + name);
        if (!spec->value && arg.find('=') != std::string::npos)
            throw UsageError("a opção " + name + " não recebe valor");
        if (spec->value && arg.find('=') != std::string::npos && inlineValue.empty())
            throw UsageError("valor vazio para " + name);
        if (!spec->repeatable && spec->value && !seen.insert(spec->id).second)
            throw UsageError(name + " informado mais de uma vez");
        if (spec->creation) raw.creationOptions = true;
        const std::string value = spec->value ? takeValue(i, name, inlineValue, spec->dashValue) : std::string{};

        switch (spec->id) {
        case Opt::Help: action = CommandLine::Action::Help; return raw;
        case Opt::Version: action = CommandLine::Action::Version; return raw;
        case Opt::Init: raw.init = trimmed(value); break;
        case Opt::Path: raw.path = value; break;
        case Opt::Lang: raw.lang = value; break;
        case Opt::Std: raw.standard = value; break;
        case Opt::BuildType: raw.buildType = value; break;
        case Opt::Module: raw.modules.push_back(value); break;
        case Opt::Pm: raw.manager = value; break;
        case Opt::Conan: raw.conan = true; break;
        case Opt::Dep: raw.deps.push_back(value); break;
        case Opt::Option: raw.conanOptions.push_back(value); break;
        case Opt::Find: raw.finds.push_back(value); break;
        case Opt::Link: raw.links.push_back(value); break;
        case Opt::Prefix: raw.prefixes.push_back(value); break;
        case Opt::Boost: raw.boost = true; break;
        case Opt::Poco: raw.poco = true; break;
        case Opt::Drogon: raw.drogon = true; break;
        case Opt::BoostVersion: raw.boostVersion = value; break;
        case Opt::PocoVersion: raw.pocoVersion = value; break;
        case Opt::Warnings: raw.warnings = value; break;
        case Opt::Werror: raw.werror = true; break;
        case Opt::Flags: raw.flags.push_back(value); break;
        case Opt::LinkFlags: raw.linkFlags.push_back(value); break;
        case Opt::Build: raw.build = true; break;
        case Opt::Run: raw.run = true; break;
        case Opt::Install: raw.install = true; break;
        case Opt::Target: raw.target = value; break;
        case Opt::Jobs: once(raw.jobs, "-j/--jobs", value); break;
        case Opt::BuildDir: raw.buildDir = value; break;
        }
    }
    return raw;
}

unsigned parseJobs(const std::string& text)
{
    if (text.empty() || text.size() > 4 || text.find_first_not_of("0123456789") != std::string::npos ||
        std::stoi(text) < 1)
        throw UsageError("-j/--jobs espera um número inteiro positivo");
    return static_cast<unsigned>(std::stoul(text));
}

// Caminho de módulo relativo à pasta atual → relativo à raiz do projeto novo.
void resolveModules(Config& config, const fs::path& projectDir)
{
    for (auto& module : config.modules) {
        if (!validModuleName(module.name)) throw UsageError("nome de módulo inválido: " + module.name);
        fs::path path = module.path;
        const bool home = module.path.starts_with("~/");
        if (home)
            if (const char* dir = std::getenv("HOME")) path = fs::path(dir) / module.path.substr(2);
        const auto absolute = fs::absolute(path).lexically_normal();
        if (!fs::is_directory(absolute))
            throw UsageError("pasta do módulo " + module.name + " não encontrada: " + absolute.string());
        if (!path.is_absolute() && !home)
            module.path = absolute.lexically_relative(projectDir.lexically_normal()).generic_string();
    }
}

void buildConfig(const Raw& raw, CommandLine& cl)
{
    auto& config = cl.config;
    config.name = *raw.init;
    config.parentDirectory = cl.path;

    if (raw.lang && !parseLanguage(*raw.lang, config.language)) throw UsageError("--lang aceita c ou cpp");
    const auto label = languageLabel(config.language);
    if (raw.standard) {
        const auto& text = *raw.standard;
        const bool digits = !text.empty() && text.size() <= 3 && text.find_first_not_of("0123456789") == std::string::npos;
        if (!digits || !validStandard(config.language, std::stoi(text)))
            throw UsageError("--std para " + label + " aceita somente " + validStandards(config.language));
        config.standard = std::stoi(text);
    }
    if (raw.buildType) config.buildType = *raw.buildType;
    if (raw.buildDir) config.buildDir = *raw.buildDir;

    // Gerenciador: --pm <nome>; --conan equivale a --pm conan.
    if (raw.manager && !parseManager(*raw.manager, config.manager))
        throw UsageError("--pm aceita " + managerNames());
    if (raw.conan) {
        if (raw.manager && config.manager != PackageManager::Conan)
            throw UsageError("--conan conflita com --pm " + *raw.manager);
        config.manager = PackageManager::Conan;
    }
    const auto manager = config.manager;
    const auto managerLabel = managerName(manager);

    if (config.language == Language::C && (raw.boost || raw.poco || raw.drogon))
        throw UsageError("--boost, --poco e --drogon são bibliotecas C++; não se aplicam a projetos C");
    if (!raw.deps.empty() && manager == PackageManager::None)
        throw UsageError("--dep/--requires exigem um gerenciador: --pm conan, vcpkg, cpm, hunter ou fetchcontent");
    if (!raw.conanOptions.empty() && manager != PackageManager::Conan) throw UsageError("--option exige --pm conan");
    if (raw.install && manager == PackageManager::None)
        throw UsageError("--install exige um gerenciador de dependências (--pm)");
    if (manager == PackageManager::Conan && raw.buildDir)
        throw UsageError("--build-dir não se aplica a projetos Conan (o build fica em build/build/<tipo>)");
    if (raw.boostVersion && !raw.boost) throw UsageError("--boost-version exige --boost");
    if (raw.pocoVersion && !raw.poco) throw UsageError("--poco-version exige --poco");
    if (raw.boostVersion && (manager == PackageManager::Vcpkg || manager == PackageManager::Hunter))
        cl.warnings.push_back("--boost-version é ignorado com " + managerLabel +
                              ": vale a versão do repositório de pacotes do " + managerLabel);
    if (raw.pocoVersion && (manager == PackageManager::Vcpkg || manager == PackageManager::Hunter))
        cl.warnings.push_back("--poco-version é ignorado com " + managerLabel +
                              ": vale a versão do repositório de pacotes do " + managerLabel);

    if (raw.warnings && !parseWarnings(*raw.warnings, config.warnings))
        throw UsageError("--warnings aceita nenhum, basico ou estrito");
    config.warningsAsErrors = raw.werror;
    config.compileFlags = raw.flags;
    config.linkFlags = raw.linkFlags;

    for (const auto& value : raw.modules) {
        const auto eq = value.find('=');
        if (eq == std::string::npos || eq == 0 || eq + 1 == value.size())
            throw UsageError("--module espera nome=caminho, por exemplo netcore=../netcore");
        config.modules.push_back({value.substr(0, eq), value.substr(eq + 1)});
    }
    resolveModules(config, fs::absolute(fs::path(cl.path) / config.name));

    config.dependencies = raw.deps;
    config.conanOptions = raw.conanOptions;
    config.cmakePackages = raw.finds;
    config.linkTargets = raw.links;
    config.prefixes = raw.prefixes;
    try {
        if (raw.boost) addBoost(config, raw.boostVersion.value_or(""));
        if (raw.poco) addPoco(config, raw.pocoVersion.value_or(""));
        if (raw.drogon) addDrogon(config);
        // Valida tudo agora: um erro não deve deixar um projeto criado pela metade.
        config = prepareConfig(std::move(config));
    }
    catch (const UsageError&) {
        throw;
    }
    catch (const std::exception& e) {
        throw UsageError(e.what());
    }
}

} // namespace

CommandLine parseCommandLine(int argc, char** argv)
{
    CommandLine cl;
    const auto raw = readArguments(argc, argv, cl.action);
    if (cl.action != CommandLine::Action::Execute) return cl;

    cl.init = raw.init.has_value();
    if (cl.init && !raw.positional.empty()) throw UsageError("com --init, informe a pasta pai usando --path");
    if (raw.positional.size() > 1 || (!raw.positional.empty() && raw.path)) throw UsageError("informe apenas um caminho");
    if (raw.path) cl.path = *raw.path;
    if (!raw.positional.empty()) cl.path = raw.positional.front();
    if (!cl.init && raw.creationOptions) throw UsageError("opções de criação exigem --init <nome>");

    cl.operations = {raw.install, raw.build || raw.run, raw.run};
    if (!cl.init && !cl.operations.any()) throw UsageError("utilize --init <nome>, --build, --run ou --install; consulte --help");
    if (raw.target && !cl.operations.build) throw UsageError("--target exige --build ou --run");
    if (!raw.definitions.empty() && !cl.operations.any()) throw UsageError("-D exige --build, --run ou --install");
    if (raw.buildDir && !cl.operations.any() && !cl.init)
        throw UsageError("--build-dir exige --build, --run ou --install");
    if (raw.jobs && !cl.operations.build) throw UsageError("-j/--jobs exige --build ou --run");

    auto& build = cl.build;
    if (raw.jobs) build.jobs = parseJobs(*raw.jobs);
    build.target = raw.target.value_or("");
    build.buildDir = raw.buildDir.value_or("");
    build.buildType = raw.buildType.value_or("");
    if (!build.buildType.empty() && !validBuildType(build.buildType))
        throw UsageError("build type inválido \"" + build.buildType + "\"; utilize Release, Debug, RelWithDebInfo ou MinSizeRel");
    for (const auto& definition : raw.definitions) {
        const auto eq = definition.find('=');
        if (eq == std::string::npos || eq == 0) throw UsageError("-D espera NOME=valor, por exemplo -DUSAR_X=ON");
        try {
            build.definitions.push_back(cacheDefinition(definition.substr(0, eq), definition.substr(eq + 1), "-D"));
        }
        catch (const std::exception& e) {
            throw UsageError(e.what());
        }
    }

    if (cl.init) buildConfig(raw, cl);
    return cl;
}

void printVersion(std::ostream& out)
{
    out << "Create_projeto " << version << '\n' << "Linguagem de desenvolvimento: " << developmentLanguage << '\n';
}

void printUsage(std::ostream& out)
{
    printVersion(out);
    out << R"(
Uso:
  Create_projeto --init <nome> [--lang c|cpp] [opções de criação] [operações]
  Create_projeto --build   [caminho] [--build-type <tipo>] [-D NOME=valor] [-j N] [--build-dir <pasta>]
  Create_projeto --run     [caminho] [--target <executável>] [-D NOME=valor] [-j N] [--build-dir <pasta>]
  Create_projeto --install [caminho]

Exemplos:
  Create_projeto --init meu_app
  Create_projeto --init util_c --lang c --std 11
  Create_projeto --init meu_app --warnings estrito --werror --run
  Create_projeto --init meu_app --module netcore=../netcore --run
  Create_projeto --init meu_app --pm conan --boost --build
  Create_projeto --init meu_app --pm vcpkg --dep fmt --find fmt --link fmt::fmt --run
  Create_projeto --init meu_app --pm cpm --dep gh:fmtlib/fmt#11.2.0 --link fmt::fmt --run
  Create_projeto --init meu_app --pm fetchcontent --poco --run
  Create_projeto --init meu_app --pm hunter --dep fmt --find fmt --link fmt::fmt
  Create_projeto --build
  Create_projeto --run ../meu_app
  Create_projeto --build -DUSAR_X=ON --build-dir build-x -j 2

Opções de criação (exigem --init):
  --lang <c|cpp>                linguagem do projeto (default: cpp)
  --std <padrão>                C++: 17, 20, 23 (default 23); C: 99, 11, 17, 23 (default 17)
  --module <nome=caminho>       módulo em create_projeto.conf; repetível

  Dependências:
  --pm <gerenciador>            nenhum (default), conan, vcpkg, cpm, hunter ou fetchcontent
  --conan                       o mesmo que --pm conan
  --dep <especificação>         dependência (alias: --requires); repetível. Sintaxe por gerenciador:
                                  conan         pacote/versão          fmt/11.2.0
                                  vcpkg         porta[recursos]        fmt, curl[ssl]
                                  cpm,          [nome=]origem [OPÇÃO=valor...]
                                  fetchcontent    gh:fmtlib/fmt#11.2.0, https://…/repo.git#tag,
                                                  https://…/arquivo.tar.gz
                                  hunter        Pacote[:Comp1,Comp2]   fmt, Boost:system
  --option <opção>              opção Conan (ex.: fmt/*:header_only=True); repetível
  --boost, --poco               atalhos: dependência, find_package e linkagem para o gerenciador
  --boost-version <versão>      default: 1.91.0 (conan); 1.92.0 (cpm/fetchcontent)
  --poco-version <versão>       default: 1.15.2
  --drogon                      Drogon instalado no sistema (somente C++)
  --find <Pacote[:Comp1,Comp2]> find_package (CONFIG; "Pacote MODULE" usa FindPacote); repetível
  --link <target>               biblioteca/target ligado ao executável; repetível
  --prefix <caminho>            prefixo de busca do find_package; repetível

  Compilação (gravadas em [compilacao]/[ligacao] de create_projeto.conf):
  --warnings <conjunto>         nenhum, basico (-Wall -Wextra; default) ou estrito (alias: --avisos)
  --werror                      trata avisos como erros
  --flags "<opções>"            opções de compilação extras; repetível (ex.: --flags "-O2 -march=native")
  --link-flags "<opções>"       opções do linker; repetível
                                (prefixo "Debug:" etc. restringe a uma configuração)

Operações:
  --init <nome>                 cria um projeto novo
  --install                     instala as dependências e configura, sem compilar
  --build, -build               configura e compila
  --run, -run                   configura, compila e executa
  --path <caminho>              raiz existente; com --init, pasta pai
  --build-type <tipo>           Release, Debug, RelWithDebInfo ou MinSizeRel
  --target <nome>               target a compilar e, com --run, executável a executar
  -D <NOME[:TIPO]=valor>        variável de cache CMake; repetível (também -DNOME=valor)
  -j, --jobs <N>                compilações paralelas (default: número de núcleos)
  --build-dir <pasta>           pasta de build, relativa à raiz (default: build)
  -v, --version                 versão
  -h, --help                    ajuda

Projetos criados têm create_projeto.conf na raiz: padrão da linguagem, gerenciador,
variáveis CMake ([cmake]), opções de compilação ([compilacao], [ligacao]), dependências
([dependencias]), find_package ([pacotes]), módulos ([modulos]), includes e bibliotecas.
Edite o arquivo e compile de novo: o CMake reconfigura sozinho.
)";
}

} // namespace Create_projeto
