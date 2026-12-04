#include "Create_projeto/package_manager.hpp"
#include "Create_projeto/util.hpp"

#include <regex>
#include <sstream>
#include <stdexcept>

namespace Create_projeto {
namespace fs = std::filesystem;
namespace {

struct ManagerInfo {
    PackageManager manager;
    const char* name;
};

constexpr ManagerInfo managers[] = {
    {PackageManager::None, "nenhum"},       {PackageManager::Conan, "conan"},
    {PackageManager::Vcpkg, "vcpkg"},       {PackageManager::Cpm, "cpm"},
    {PackageManager::Hunter, "hunter"},     {PackageManager::FetchContent, "fetchcontent"},
};

// Origem de uma dependência baixada pelo CMake (cpm/fetchcontent).
struct SourceSpec {
    std::string name;
    std::string origin;
    std::vector<std::string> options; // OPÇÃO=valor
};

const std::regex& archivePattern()
{
    static const std::regex pattern(R"(.*\.(zip|tar|tgz|tbz2|txz|7z|tar\.gz|tar\.bz2|tar\.xz|tar\.zst)(#.*)?$)",
                                    std::regex::icase);
    return pattern;
}

// Nome derivado da origem: repositório (gh:dono/repo, .../repo.git) ou arquivo sem versão.
std::string derivedName(std::string origin)
{
    if (const auto hash = origin.find('#'); hash != std::string::npos) origin.erase(hash);
    if (const auto at = origin.rfind('@'); at != std::string::npos && origin.starts_with("gh:")) origin.erase(at);
    while (!origin.empty() && origin.back() == '/') origin.pop_back();
    auto name = origin.substr(origin.find_last_of("/:") + 1);
    if (name.ends_with(".git")) name.erase(name.size() - 4);
    if (std::regex_match(origin, archivePattern())) {
        static const std::regex extension(R"(\.(zip|tar|tgz|tbz2|txz|7z|tar\.gz|tar\.bz2|tar\.xz|tar\.zst)$)",
                                          std::regex::icase);
        name = std::regex_replace(name, extension, "");
        static const std::regex version(R"([-_]v?[0-9].*$)");
        name = std::regex_replace(name, version, "");
    }
    return name;
}

bool validSourceName(const std::string& name)
{
    static const std::regex pattern("[A-Za-z_][A-Za-z0-9_.+-]*");
    return std::regex_match(name, pattern) && !std::regex_match(name, std::regex("v[0-9].*"));
}

// "[nome=]origem [OPÇÃO=valor ...]"; a origem pode vir entre aspas (caminhos com espaços).
SourceSpec parseSource(const std::string& spec)
{
    auto rest = util::trim(spec);
    if (rest.empty()) throw std::runtime_error("dependência vazia");
    SourceSpec result;
    static const std::regex namePrefix(R"(^([A-Za-z_][A-Za-z0-9_.+-]*)=)");
    if (std::smatch match; std::regex_search(rest, match, namePrefix)) {
        result.name = match[1].str();
        rest = rest.substr(static_cast<std::size_t>(match.length(0)));
    }
    std::size_t end = 0;
    if (rest.starts_with('"')) {
        end = rest.find('"', 1);
        if (end == std::string::npos) throw std::runtime_error("aspas sem fechamento na dependência: " + spec);
        result.origin = rest.substr(1, end - 1);
        ++end;
    }
    else {
        end = rest.find_first_of(" \t");
        result.origin = rest.substr(0, end);
    }
    if (result.origin.empty()) throw std::runtime_error("dependência sem origem: " + spec);
    if (result.name.empty()) result.name = derivedName(result.origin);
    if (!validSourceName(result.name))
        throw std::runtime_error("não foi possível obter um nome válido para a dependência \"" + spec +
                                 "\"; use nome=origem, por exemplo fmt=gh:fmtlib/fmt#11.2.0");
    if (result.origin.find_first_of(";\"\\") != std::string::npos || result.origin.find(" #") != std::string::npos)
        throw std::runtime_error("origem inválida (não use ; \" \\ ou ' #'): " + result.origin);
    const auto& o = result.origin;
    const bool shorthand = std::regex_match(o, std::regex(R"((gh|gl|bb):[A-Za-z0-9_.-]+/[A-Za-z0-9_./-]+([#@].+)?)"));
    const bool located = o.find("://") != std::string::npos || o.starts_with('/') || o.starts_with("~/") ||
                         o.starts_with("git@");
    if (!shorthand && !located)
        throw std::runtime_error("origem não reconhecida \"" + o +
                                 "\": use gh:dono/repo#tag, uma URL git (…repo.git#tag), "
                                 "uma URL de arquivo (.tar.gz, .tar.xz, .zip) ou um caminho absoluto");
    static const std::regex option("[A-Za-z_][A-Za-z0-9_]*=.*");
    for (const auto& word : util::words(end == std::string::npos ? std::string{} : rest.substr(end))) {
        if (!std::regex_match(word, option))
            throw std::runtime_error("opção de dependência inválida \"" + word + "\": use OPÇÃO=valor");
        if (word.find_first_of(";\"\\#") != std::string::npos)
            throw std::runtime_error("opção de dependência inválida (não use ; \" \\ ou #): " + word);
        result.options.push_back(word);
    }
    return result;
}

void requireManager(const Config& config, const std::string& option)
{
    if (config.manager == PackageManager::None)
        throw std::runtime_error(option + " exige um gerenciador de dependências: --pm conan, vcpkg, cpm, "
                                          "hunter ou fetchcontent");
    if (config.language == Language::C)
        throw std::runtime_error(option + " é uma biblioteca C++; não se aplica a projetos C");
}

std::string jsonString(const std::string& value)
{
    std::string out = "\"";
    for (char c : value) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + '"';
}

std::string vcpkgManifest(const Config& config)
{
    std::ostringstream out;
    out << "{\n"
        << "    \"$schema\": \"https://raw.githubusercontent.com/microsoft/vcpkg-tool/main/docs/vcpkg.schema.json\",\n"
        << "    \"dependencies\": [";
    for (std::size_t i = 0; i < config.dependencies.size(); ++i) {
        const auto& spec = config.dependencies[i];
        out << (i ? ",\n" : "\n") << "        ";
        const auto bracket = spec.find('[');
        if (bracket == std::string::npos) {
            out << jsonString(spec);
            continue;
        }
        out << "{ \"name\": " << jsonString(spec.substr(0, bracket)) << ", \"features\": [";
        const auto features = util::split(spec.substr(bracket + 1, spec.size() - bracket - 2), ',');
        for (std::size_t f = 0; f < features.size(); ++f) out << (f ? ", " : "") << jsonString(features[f]);
        out << "] }";
    }
    out << (config.dependencies.empty() ? "]\n" : "\n    ]\n") << "}\n";
    return out.str();
}

std::string conanfile(const Config& config)
{
    std::ostringstream out;
    if (!config.dependencies.empty()) {
        out << "[requires]\n";
        for (const auto& requirement : config.dependencies) out << requirement << '\n';
        out << '\n';
    }
    if (!config.conanOptions.empty()) {
        out << "[options]\n";
        for (const auto& option : config.conanOptions) out << option << '\n';
        out << '\n';
    }
    out << "[generators]\n"
        << "CMakeDeps\n"
        << "CMakeToolchain\n\n"
        << "[layout]\n"
        << "cmake_layout\n";
    return out.str();
}

} // namespace

std::string managerName(PackageManager manager)
{
    for (const auto& info : managers)
        if (info.manager == manager) return info.name;
    return "nenhum";
}

bool parseManager(const std::string& text, PackageManager& manager)
{
    auto value = util::lower(util::trim(text));
    if (value == "none" || value.empty()) value = "nenhum";
    if (value == "fetch" || value == "fetch_content" || value == "fetch-content") value = "fetchcontent";
    if (value == "cpm.cmake") value = "cpm";
    for (const auto& info : managers)
        if (value == info.name) {
            manager = info.manager;
            return true;
        }
    return false;
}

std::string managerNames()
{
    std::vector<std::string> names;
    for (const auto& info : managers) names.emplace_back(info.name);
    return util::joinAlternatives(names);
}

bool sourceManager(PackageManager manager)
{
    return manager == PackageManager::Cpm || manager == PackageManager::FetchContent;
}

void validateDependency(PackageManager manager, const std::string& spec)
{
    if (util::hasLineBreak(spec)) throw std::runtime_error("dependências não podem conter quebras de linha");
    switch (manager) {
    case PackageManager::None:
        throw std::runtime_error("--dep exige um gerenciador de dependências (--pm)");
    case PackageManager::Conan: {
        static const std::regex pattern(R"([A-Za-z0-9_][A-Za-z0-9_.+-]*/[^\s#][^#]*)");
        if (!std::regex_match(spec, pattern))
            throw std::runtime_error("dependência Conan inválida \"" + spec + "\": use pacote/versão, por exemplo fmt/11.2.0");
        return;
    }
    case PackageManager::Vcpkg: {
        static const std::regex pattern(R"([a-z0-9]+(-[a-z0-9]+)*(\[[a-z0-9]+(-[a-z0-9]+)*(,[a-z0-9]+(-[a-z0-9]+)*)*\])?)");
        if (!std::regex_match(spec, pattern))
            throw std::runtime_error("dependência vcpkg inválida \"" + spec +
                                     "\": use porta ou porta[recurso1,recurso2], por exemplo fmt ou curl[ssl]");
        return;
    }
    case PackageManager::Hunter: {
        static const std::regex pattern(R"([A-Za-z0-9_.+-]+(:[A-Za-z0-9_.+-]+(,[A-Za-z0-9_.+-]+)*)?)");
        if (!std::regex_match(spec, pattern))
            throw std::runtime_error("dependência Hunter inválida \"" + spec +
                                     "\": use Pacote ou Pacote:Comp1,Comp2, por exemplo fmt ou Boost:system");
        return;
    }
    case PackageManager::Cpm:
    case PackageManager::FetchContent:
        (void)parseSource(spec);
        return;
    }
}

std::string dependencyLine(PackageManager manager, const std::string& spec)
{
    if (!sourceManager(manager)) return spec;
    const auto source = parseSource(spec);
    const bool spaces = source.origin.find_first_of(" \t") != std::string::npos;
    std::string line = source.name + " = " + (spaces ? "\"" + source.origin + "\"" : source.origin);
    for (const auto& option : source.options) line += " " + option;
    return line;
}

void addBoost(Config& config, const std::string& requested)
{
    requireManager(config, "--boost");
    switch (config.manager) {
    case PackageManager::Conan:
        config.dependencies.push_back("boost/" + (requested.empty() ? std::string(defaultBoostVersion) : requested));
        config.conanOptions.push_back("boost/*:without_cobalt=True");
        config.cmakePackages.push_back("Boost");
        config.linkTargets.push_back("Boost::headers");
        break;
    case PackageManager::Vcpkg:
        config.dependencies.push_back("boost-headers");
        config.cmakePackages.push_back("Boost");
        config.linkTargets.push_back("Boost::headers");
        break;
    case PackageManager::Hunter:
        config.dependencies.push_back("Boost");
        config.cmakePackages.push_back("Boost");
        config.linkTargets.push_back("Boost::boost");
        break;
    case PackageManager::Cpm:
    case PackageManager::FetchContent: {
        const auto version = requested.empty() ? std::string(defaultBoostSourceVersion) : requested;
        config.dependencies.push_back("Boost=https://github.com/boostorg/boost/releases/download/boost-" + version +
                                      "/boost-" + version + "-cmake.tar.xz BOOST_ENABLE_CMAKE=ON");
        config.linkTargets.push_back("Boost::headers");
        break;
    }
    case PackageManager::None:
        break;
    }
}

void addPoco(Config& config, const std::string& requested)
{
    requireManager(config, "--poco");
    const auto version = requested.empty() ? std::string(defaultPocoVersion) : requested;
    switch (config.manager) {
    case PackageManager::Conan: config.dependencies.push_back("poco/" + version); break;
    case PackageManager::Vcpkg: config.dependencies.push_back("poco"); break;
    case PackageManager::Hunter: config.dependencies.push_back("PocoCpp"); break;
    case PackageManager::Cpm:
    case PackageManager::FetchContent:
        // Compila só Foundation e Net: os demais componentes exigiriam OpenSSL, bancos etc.
        config.dependencies.push_back("Poco=gh:pocoproject/poco#poco-" + version +
                                      "-release ENABLE_TESTS=OFF ENABLE_CRYPTO=OFF ENABLE_NETSSL=OFF ENABLE_JWT=OFF "
                                      "ENABLE_DATA=OFF ENABLE_MONGODB=OFF ENABLE_REDIS=OFF ENABLE_PROMETHEUS=OFF "
                                      "ENABLE_ACTIVERECORD=OFF ENABLE_ACTIVERECORD_COMPILER=OFF "
                                      "ENABLE_PAGECOMPILER=OFF ENABLE_PAGECOMPILER_FILE2PAGE=OFF");
        break;
    case PackageManager::None: break;
    }
    if (!sourceManager(config.manager)) config.cmakePackages.push_back("Poco:Foundation,Net");
    config.linkTargets.push_back("Poco::Foundation");
    config.linkTargets.push_back("Poco::Net");
}

void addDrogon(Config& config)
{
    if (config.language == Language::C)
        throw std::runtime_error("--drogon é uma biblioteca C++; não se aplica a projetos C");
    // Drogon é procurado no sistema (ou no prefixo do gerenciador) com find_package.
    config.useDrogon = true;
    config.cmakePackages.push_back("Drogon");
    config.linkTargets.push_back("Drogon::Drogon");
}

std::vector<std::pair<std::string, std::string>> managerFiles(const Config& config)
{
    switch (config.manager) {
    case PackageManager::Conan: return {{"conanfile.txt", conanfile(config)}};
    case PackageManager::Vcpkg: return {{"vcpkg.json", vcpkgManifest(config)}};
    default: return {};
    }
}

PackageManager detectManager(const fs::path& root)
{
    std::error_code ec;
    if (fs::is_regular_file(root / "conanfile.txt", ec) || fs::is_regular_file(root / "conanfile.py", ec))
        return PackageManager::Conan;
    if (fs::is_regular_file(root / "vcpkg.json", ec)) return PackageManager::Vcpkg;
    return PackageManager::None;
}

} // namespace Create_projeto
