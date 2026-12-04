#include "Create_projeto/build.hpp"
#include "Create_projeto/cli.hpp"
#include "Create_projeto/project.hpp"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>

int main(int argc, char** argv)
{
    using namespace Create_projeto;
    try {
        const auto cl = parseCommandLine(argc, argv);
        if (cl.action == CommandLine::Action::Help) {
            printUsage(std::cout);
            return EXIT_SUCCESS;
        }
        if (cl.action == CommandLine::Action::Version) {
            printVersion(std::cout);
            return EXIT_SUCCESS;
        }
        for (const auto& warning : cl.warnings) std::cerr << "Create_projeto: aviso: " << warning << '\n';

        std::filesystem::path directory = cl.path;
        if (cl.init) {
            directory = createProject(cl.config);
            std::cout << "Projeto criado: " << directory.string() << std::endl;
        }
        if (cl.operations.any()) return processProject(directory, cl.operations, cl.build);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& e) {
        std::cerr << "Create_projeto: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
