// @dottalk.file v1
// subsystem: datadict
// layer: tool
// owner: member.derald
// status: supported
#include "datadict/ddict_catalog_view.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) {
    using dottalk::datadict::CatalogScope;
    auto scope = CatalogScope::Official;
    const std::string option = argc == 3 ? argv[1] : "";
    if (option == "--legacy") scope = CatalogScope::Legacy;
    else if (option == "--both") scope = CatalogScope::Both;
    if (argc != 2 && scope == CatalogScope::Official) {
        std::cerr << "Usage: ddict_export [--legacy|--both] <catalog-directory> (JSON to stdout; 0 clean, 2 review, 1 failure)\n";
        return 1;
    }
    try {
        if (!std::filesystem::is_directory(argv[argc - 1])) throw std::runtime_error("catalog directory missing");
        const auto view = dottalk::datadict::read_catalog_view(argv[argc - 1], scope);
        dottalk::datadict::write_catalog_json(view, std::cout);
        if (!std::cout) return 1;
        return view.diagnostics.empty() ? 0 : 2;
    } catch (const std::exception& e) {
        std::cerr << "DDICT export failed: " << e.what() << '\n';
        return 1;
    }
}
