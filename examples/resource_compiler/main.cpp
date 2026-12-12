// Aurora UI resource compiler CLI:
//   resource_compiler <input.aurora.ui> <output.auroraui>
//   resource_compiler --validate <input.aurora.ui>
//   resource_compiler --self-test
#include <cstdio>

import std;
import aurora;

namespace {

int compileFile(const std::filesystem::path& input, const std::filesystem::path& output) {
    const aurora::Status result = aurora::UiResource::compileFile(input, output);
    if (!result) {
        std::fprintf(stderr, "resource compile failed: %s\n", result.error().message.c_str());
        return 1;
    }
    std::printf("compiled %s -> %s\n", input.string().c_str(), output.string().c_str());
    return 0;
}

int validateFile(const std::filesystem::path& input, const std::filesystem::path& schemas = {}) {
    const aurora::Result<aurora::UiResource> resource = aurora::UiResource::load(input);
    if (!resource) {
        std::fprintf(stderr, "resource parse failed: %s\n", resource.error().message.c_str());
        return 1;
    }
    if (!schemas.empty()) {
        auto registry = aurora::desktopRegistry();
        if (auto ok = registry.discoverSchemas(schemas); !ok) throw std::runtime_error(ok.error().message);
        for (const auto& diag : registry.diagnostics(aurora::UiResource::serialize(resource->root()))) {
            std::fprintf(stderr, "%d: %s\n", diag.line, diag.message.c_str());
            if (diag.severity == "error") return 1;
        }
    }
    std::printf("valid: %s (%s, %zu children)\n", input.string().c_str(),
                resource->root().type.c_str(), resource->root().children.size());
    return 0;
}

int selfTest() {
    const std::filesystem::path input = "aurora-resource-compiler-test.ui";
    const std::filesystem::path output = "aurora-resource-compiler-test.auroraui";
    {
        std::ofstream stream(input, std::ios::binary | std::ios::trunc);
        stream << "panel name=root width=300 height=200\n"
                  "  label text=\"Compiler\" x=10 y=10 width=120 height=24\n";
    }
    int status = compileFile(input, output);
    if (status == 0) {
        const aurora::Result<aurora::UiResource> resource =
            aurora::UiResource::loadCompiled(output);
        if (!resource || resource->root().type != "panel" ||
            resource->root().children.size() != 1) {
            std::fprintf(stderr, "compiled resource round-trip mismatch\n");
            status = 1;
        }
    }
    std::error_code error;
    std::filesystem::remove(input, error);
    std::filesystem::remove(output, error);
    return status;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        aurora::Application application("Aurora resource compiler");
        if (argc == 2 && std::string_view(argv[1]) == "--self-test") {
            return selfTest();
        }
        if (argc == 5 && std::string_view(argv[1]) == "--validate" && std::string_view(argv[3]) == "--schema-dir")
            return validateFile(argv[2], argv[4]);
        if (argc == 3 && std::string_view(argv[1]) == "--validate") {
            return validateFile(argv[2]);
        }
        if (argc == 3) {
            return compileFile(argv[1], argv[2]);
        }
        std::fprintf(stderr,
                     "usage: resource_compiler <input.aurora.ui> <output.auroraui>\n"
                     "       resource_compiler --validate <input.aurora.ui>\n"
                     "       resource_compiler --self-test\n");
        return 2;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "resource_compiler: %s\n", error.what());
        return 2;
    }
}
