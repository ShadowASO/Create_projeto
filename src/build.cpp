// --install, --build e --run em projetos existentes (criados ou não pela ferramenta).

#include "Create_projeto/build.hpp"
#include "Create_projeto/cmake_file_api.hpp"
#include "Create_projeto/config_file.hpp"
#include "Create_projeto/package_manager.hpp"
#include "Create_projeto/project.hpp"

#include <sys/wait.h>

#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace Create_projeto {
namespace {
namespace fs = std::filesystem;

std::string quote(const std::string& value)
{
    std::string out = "'";
    for (char c : value) out += c == '\'' ? "'\\''" : std::string(1, c);
    return out + "'";
}

// Executa na raiz do projeto e devolve o código de saída (128+sinal se encerrado por sinal).
int execute(const fs::path& root, const std::vector<std::string>& args)
{
    std::string cmd = "cd " + quote(root.string()) + " &&";
    for (const auto& arg : args) cmd += " " + quote(arg);
    std::cout << std::flush;
    const int status = std::system(cmd.c_str());
    if (status == -1) throw std::runtime_error("não foi possível iniciar " + args.front());
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

void command(const fs::path& root, const std::vector<std::string>& args)
{
    std::cout << "Etapa: " << args.front() << std::endl;
    if (execute(root, args) != 0)
        throw std::runtime_error("falha ao executar " + args.front() + "; etapas seguintes canceladas");
}

std::string cacheValue(const fs::path& cache, const std::string& key)
{
    std::ifstream in(cache);
    std::string line;
    while (std::getline(in, line)) {
        if (line.starts_with(key + ":")) {
            const auto eq = line.find('=');
            if (eq != std::string::npos) return line.substr(eq + 1);
        }
    }
    return {};
}

bool defines(const std::vector<std::string>& definitions, const std::string& variable)
{
    return std::any_of(definitions.begin(), definitions.end(), [&](const std::string& definition) {
        return definition.starts_with(variable + "=") || definition.starts_with(variable + ":");
    });
}

// vcpkg precisa de um toolchain: VCPKG_ROOT, CMAKE_TOOLCHAIN_FILE ([cmake]/-D) ou o cache.
void checkVcpkg(const std::vector<std::string>& definitions, const fs::path& binary)
{
    if (defines(definitions, "CMAKE_TOOLCHAIN_FILE")) return;
    if (!cacheValue(binary / "CMakeCache.txt", "CMAKE_TOOLCHAIN_FILE").empty()) return;
    if (const char* root = std::getenv("VCPKG_ROOT"); root && *root) {
        if (fs::is_regular_file(fs::path(root) / "scripts/buildsystems/vcpkg.cmake")) return;
        throw std::runtime_error(std::string("VCPKG_ROOT não aponta para uma instalação do vcpkg: ") + root);
    }
    throw std::runtime_error("projeto vcpkg: defina a variável de ambiente VCPKG_ROOT (pasta do vcpkg) ou "
                             "CMAKE_TOOLCHAIN_FILE em [cmake] de create_projeto.conf");
}

} // namespace

std::string conanPresetName(const std::string& buildType)
{
    if (buildType == "Debug") return "conan-debug";
    if (buildType == "RelWithDebInfo") return "conan-relwithdebinfo";
    if (buildType == "MinSizeRel") return "conan-minsizerel";
    return "conan-release";
}

int processProject(const fs::path& directory, const Operations& operations, const BuildOptions& options)
{
    std::error_code ec;
    const auto root = fs::canonical(directory, ec);
    if (ec) throw std::runtime_error("pasta do projeto não encontrada: " + directory.string());
    if (!fs::is_regular_file(root / "CMakeLists.txt"))
        throw std::runtime_error("a raiz informada não contém CMakeLists.txt: " + root.string());

    const auto settings = readProjectSettings(root);
    const auto manager = settings.manager.value_or(detectManager(root));
    const bool conan = manager == PackageManager::Conan;
    const int standard = settings.standard ? settings.standard : defaultStandard(settings.language);

    if (operations.install && manager == PackageManager::None)
        throw std::runtime_error("--install: o projeto não usa gerenciador de dependências (defina gerenciador em "
                                 "create_projeto.conf, ou tenha conanfile.txt ou vcpkg.json na raiz)");
    if (conan && !options.buildDir.empty())
        throw std::runtime_error("--build-dir não se aplica a projetos Conan (o build fica em build/build/<tipo>)");
    if (conan && !fs::is_regular_file(root / "conanfile.txt") && !fs::is_regular_file(root / "conanfile.py"))
        throw std::runtime_error("projeto Conan sem conanfile.txt ou conanfile.py na raiz");

    auto buildDir = (root / (options.buildDir.empty() ? std::string("build") : options.buildDir)).lexically_normal();
    if (!buildDir.has_filename()) buildDir = buildDir.parent_path(); // remove a barra final
    if (std::error_code eq; buildDir == root || fs::equivalent(buildDir, root, eq))
        throw std::runtime_error("--build-dir não pode ser a própria raiz do projeto");

    // Build type: create_projeto.conf < cache CMake < --build-type.
    std::string buildType = settings.buildType.empty() ? "Release" : settings.buildType;
    auto binary = conan ? root / "build/build" / buildType : buildDir;
    if (const auto cached = cacheValue(binary / "CMakeCache.txt", "CMAKE_BUILD_TYPE"); !cached.empty())
        buildType = cached;
    if (!options.buildType.empty()) buildType = options.buildType;
    if (!validBuildType(buildType)) throw std::runtime_error("build type inválido: \"" + buildType + "\"");

    // [cmake] de create_projeto.conf e depois -D da linha de comando (a última definição prevalece).
    std::vector<std::string> definitions = settings.definitions;
    definitions.insert(definitions.end(), options.definitions.begin(), options.definitions.end());
    if (manager == PackageManager::Vcpkg) checkVcpkg(definitions, binary);

    const bool build = operations.build || operations.run;
    if (conan) {
        std::vector<std::string> args{"conan", "install", ".", "--output-folder=build", "--build=missing", "-s",
                                      "build_type=" + buildType};
        // Em projetos C, compiler.cppstd não se aplica; vale o perfil Conan.
        if (settings.language == Language::Cpp) {
            args.push_back("-s");
            args.push_back("compiler.cppstd=" + std::to_string(standard));
        }
        command(root, args);
        binary = root / "build/build" / buildType;
    }
    if (operations.run) requestCodeModel(binary);
    auto configure = conan ? std::vector<std::string>{"cmake", "--preset", conanPresetName(buildType)}
                           : std::vector<std::string>{"cmake", "-S", ".", "-B", binary.string(),
                                                      "-DCMAKE_BUILD_TYPE=" + buildType};
    for (const auto& definition : definitions) configure.push_back("-D" + definition);
    command(root, configure);
    if (conan) {
        // Localiza o diretório efetivo pelo cache, incluindo layout multi-config.
        std::vector<fs::path> matches;
        if (fs::exists(root / "build"))
            for (const auto& entry : fs::recursive_directory_iterator(root / "build")) {
                if (entry.path().filename() != "CMakeCache.txt") continue;
                const auto home = cacheValue(entry.path(), "CMAKE_HOME_DIRECTORY");
                const auto type = cacheValue(entry.path(), "CMAKE_BUILD_TYPE");
                if (std::error_code eq; !home.empty() && fs::equivalent(home, root, eq) &&
                                        (type.empty() || type == buildType))
                    matches.push_back(entry.path().parent_path());
            }
        if (matches.size() == 1) binary = matches.front();
        else if (!fs::exists(binary / "CMakeCache.txt"))
            throw std::runtime_error("não foi possível determinar o diretório de build Conan dentro de build/");
        if (operations.run && !fs::exists(binary / ".cmake/api/v1/query/codemodel-v2")) {
            requestCodeModel(binary);
            command(root, configure);
        }
    }
    if (!build) {
        std::cout << "Dependências instaladas e projeto configurado em " << binary.string() << '.' << std::endl;
        return 0;
    }

    fs::path program;
    if (operations.run) program = findExecutable(binary, buildType, options.target);
    const unsigned jobs = options.jobs ? options.jobs : std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::string> args{"cmake", "--build", binary.string(), "--config", buildType,
                                  "--parallel", std::to_string(jobs)};
    if (!options.target.empty()) {
        args.push_back("--target");
        args.push_back(options.target);
    }
    command(root, args);
    std::cout << "Compilação concluída." << std::endl;
    if (!operations.run) return 0;

    if (!fs::is_regular_file(program)) throw std::runtime_error("executável não encontrado: " + program.string());
    std::cout << "Executando: " << program.string() << std::endl;
    const int code = execute(root, {program.string()});
    if (code == 128 + SIGINT) std::cout << "\nExecução interrompida (Ctrl+C)." << std::endl;
    else if (code != 0) std::cerr << "Create_projeto: o programa terminou com código " << code << std::endl;
    return code;
}

} // namespace Create_projeto
