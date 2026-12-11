// Aurora UI standalone D2D compositor CLI: renders a source layer, composites
// it onto a background and applies a Gaussian blur effect, then saves a PNG.
#include <cstdio>

import std;
import aurora;

int main(int argc, char** argv) {
    const std::filesystem::path output =
        argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("d2d-composite.png");
    try {
        aurora::Application application("Aurora UI D2D Compositor");

        aurora::D2DRenderer source_renderer;
        if (!source_renderer.beginOffscreen({128.0f, 128.0f})) {
            std::fprintf(stderr, "source renderer unavailable\n");
            return 1;
        }
        source_renderer.clear(aurora::Color::fromRgb(32, 32, 48));
        source_renderer.fillRect({16.0f, 16.0f, 96.0f, 96.0f},
                                 aurora::Color::fromRgb(230, 80, 60));
        source_renderer.drawRect({16.0f, 16.0f, 96.0f, 96.0f},
                                 aurora::Color::fromRgb(255, 220, 180), 3.0f);
        source_renderer.end();
        const aurora::Image source = source_renderer.toImage();
        if (source.isNull()) {
            std::fprintf(stderr, "source render failed\n");
            return 1;
        }

        aurora::D2DCompositor compositor;
        if (!compositor.begin({256.0f, 256.0f})) {
            std::fprintf(stderr, "compositor unavailable\n");
            return 1;
        }
        compositor.clear(aurora::Color::fromRgb(18, 20, 26));
        compositor.fillRect({0.0f, 180.0f, 256.0f, 76.0f},
                            aurora::Color::fromRgb(30, 34, 44));
        compositor.drawImage({48.0f, 32.0f, 160.0f, 160.0f}, source, 0.9f);
        if (!compositor.applyGaussianBlur(3.0f)) {
            std::fprintf(stderr, "blur effect failed\n");
            return 1;
        }
        compositor.end();
        const aurora::Image result = compositor.toImage();
        if (result.isNull()) {
            std::fprintf(stderr, "composite readback failed\n");
            return 1;
        }
        const aurora::Status saved = result.savePng(output);
        if (!saved) {
            std::fprintf(stderr, "save failed: %s\n", saved.error().message.c_str());
            return 1;
        }
        std::printf("composited %dx%d -> %s\n", static_cast<int>(result.size().width),
                    static_cast<int>(result.size().height), output.string().c_str());
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "d2d_compositor failed: %s\n", error.what());
        return 1;
    }
}
