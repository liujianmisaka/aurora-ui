module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

module aurora.ui;

import std;
import :win_state;
import :win_presentation;

namespace aurora {

namespace {
[[nodiscard]] int pixelSize(float dip, float scale) {
    return std::max(1, static_cast<int>(std::lround(dip * scale)));
}

void configureGraphics(Gdiplus::Graphics& graphics) {
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    graphics.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
}

}  // namespace

void Window::setPresentationBackend(PresentationBackend backend, int adapter) {
    impl_->presenter.select(backend, adapter);
    update();
}

PresentationInfo Window::presentationInfo() const noexcept {
    return impl_->presenter.info();
}

void Window::resetPresentationResources() {
    impl_->presenter.reset();
    update();
}

void Window::paintContent(Painter& painter, Rect dirty) {
    if (!impl_->content) {
        return;
    }
    paintWidgetTree(*impl_->content, painter, dirty);
}

void Window::paintWidgetTree(Widget& widget, Painter& painter, Rect dirty) {
    if (!widget.isVisible()) {
        return;
    }
    const Rect local_dirty = dirty.translated(-widget.position());
    const Rect widget_rect = widget.rect();
    const Rect visible_dirty = local_dirty.intersected(widget_rect);
    if (visible_dirty.isEmpty()) {
        return;
    }
    painter.save();
    painter.translate(widget.position());
    // Clip to the dirty intersection as well: a partial repaint must not touch
    // pixels outside the requested region (renderInto(dirty) contract).
    painter.clipRect(visible_dirty);
    PaintEvent event(painter, visible_dirty);
    widget.paintEvent(event);
    for (Widget* child : widget.children()) {
        if (child != nullptr) {
            paintWidgetTree(*child, painter, local_dirty);
        }
    }
    widget.paintOverlayEvent(event);
    painter.restore();
}

void Window::ensureBackbuffer(int pixel_width, int pixel_height) {
    if (impl_->backbuffer && impl_->backbuffer_width == pixel_width && impl_->backbuffer_height == pixel_height) {
        return;
    }
    impl_->backbuffer_graphics.reset();
    impl_->backbuffer = std::make_unique<Gdiplus::Bitmap>(pixel_width, pixel_height, PixelFormat32bppPARGB);
    impl_->backbuffer_width = pixel_width;
    impl_->backbuffer_height = pixel_height;
    impl_->backbuffer_graphics = std::make_unique<Gdiplus::Graphics>(impl_->backbuffer.get());
}

void Window::paintNative(void* native_dc) {
    HDC dc = static_cast<HDC>(native_dc);
    if (!impl_->content || dc == nullptr) {
        return;
    }
    ensureLayout();
    const Size client_size = impl_->client_dip;
    if (client_size.isEmpty()) {
        return;
    }
    const int pixel_width = pixelSize(client_size.width, impl_->scale);
    const int pixel_height = pixelSize(client_size.height, impl_->scale);
    ensureBackbuffer(pixel_width, pixel_height);
    if (!impl_->backbuffer || !impl_->backbuffer_graphics ||
        impl_->backbuffer->GetLastStatus() != Gdiplus::Ok) {
        return;
    }

    const Rect full{0.0f, 0.0f, client_size.width, client_size.height};
    Rect dirty = impl_->dirty_full ? full : impl_->dirty.intersected(full);
    if (dirty.isEmpty()) {
        // A WM_PAINT without a recorded dirty region must still be correct.
        dirty = full;
    }
    impl_->dirty_full = false;
    impl_->dirty = {};
    paintScene(static_cast<void*>(impl_->backbuffer_graphics.get()), impl_->scale, dirty);
    impl_->presenter.present(impl_->hwnd, dc, impl_->backbuffer.get(), pixel_width, pixel_height,
                             dirty, impl_->scale);
}

Image Window::renderToImage(float scale_override) {
    if (!impl_->content) {
        return {};
    }
    ensureLayout();
    const Size client_size = impl_->client_dip;
    if (client_size.isEmpty()) {
        return {};
    }
    const float render_scale = scale_override > 0.0f ? scale_override : impl_->scale;
    const int pixel_width = pixelSize(client_size.width, render_scale);
    const int pixel_height = pixelSize(client_size.height, render_scale);

    Image image = Image::create(pixel_width, pixel_height);
    if (image.isNull()) {
        return {};
    }
    auto* bitmap = static_cast<Gdiplus::Bitmap*>(image.nativeBitmapHandle());
    if (bitmap == nullptr || bitmap->GetLastStatus() != Gdiplus::Ok) {
        return {};
    }
    Gdiplus::Graphics graphics(bitmap);
    paintScene(static_cast<void*>(&graphics), render_scale,
               {0.0f, 0.0f, client_size.width, client_size.height});
    return image;
}

namespace {

void paintD2DWidgetTree(Widget& widget, D2DRenderer& renderer, float scale) {
    if (!widget.isVisible()) {
        return;
    }
    const Rect bounds = widget.mapToWindow(widget.rect());
    const Rect pixel_bounds{bounds.x * scale, bounds.y * scale, bounds.width * scale,
                            bounds.height * scale};
    widget.paintD2D(renderer, pixel_bounds);
    for (Widget* child : widget.children()) {
        paintD2DWidgetTree(*child, renderer, scale);
    }
}

}  // namespace

void Window::paintScene(void* native_graphics, float render_scale, Rect dirty) {
    if (native_graphics == nullptr || !impl_->content) {
        return;
    }
    auto& graphics = *static_cast<Gdiplus::Graphics*>(native_graphics);
    graphics.ResetTransform();
    graphics.ResetClip();
    configureGraphics(graphics);
    graphics.ScaleTransform(render_scale, render_scale);
    const Size client_size = impl_->client_dip;
    const int target_width = static_cast<int>(std::lround(client_size.width * render_scale));
    const int target_height = static_cast<int>(std::lround(client_size.height * render_scale));
    const Rect full{0.0f, 0.0f, client_size.width, client_size.height};
    const Rect target = dirty.isEmpty() ? full : dirty.intersected(full);
    if (target.isEmpty()) {
        return;
    }
    Painter painter(static_cast<void*>(&graphics), render_scale, impl_->options.direct2d_text,
                    target_width, target_height, target);
    painter.clipRect({0.0f, 0.0f, client_size.width, client_size.height});
    painter.fillRect(target, theme().palette.window);
    paintContent(painter, target);
    if (impl_->options.d2d_widgets) {
        D2DRenderer renderer;
        if (renderer.beginOffscreen({static_cast<float>(target_width),
                                     static_cast<float>(target_height)})) {
            renderer.clear(Color{0, 0, 0, 0});
            paintD2DWidgetTree(*impl_->content, renderer, render_scale);
            renderer.end();
            const Image layer = renderer.toImage();
            if (!layer.isNull()) {
                painter.drawImage({0.0f, 0.0f, client_size.width, client_size.height}, layer,
                                  true);
            }
        }
    }
    if (!impl_->overlay_image.isNull() && impl_->overlay_opacity > 0.0f) {
        painter.drawImage({0.0f, 0.0f, client_size.width, client_size.height},
                          impl_->overlay_image, impl_->overlay_opacity, true);
    }
}

Status Window::renderInto(Image& target, float scale_override) {
    return renderIntoRegion(target, Rect{0.0f, 0.0f, 0.0f, 0.0f}, scale_override);
}

Status Window::renderInto(Image& target, Rect dirty, float scale_override) {
    return renderIntoRegion(target, dirty, scale_override);
}

Status Window::renderIntoRegion(Image& target, Rect dirty, float scale_override) {
    if (!impl_->content) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "window has no content"));
    }
    if (target.isNull()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "target image is empty"));
    }
    auto* bitmap = static_cast<Gdiplus::Bitmap*>(target.nativeBitmapHandle());
    if (bitmap == nullptr) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "target image is empty"));
    }
    ensureLayout();
    const Size client_size = impl_->client_dip;
    if (client_size.isEmpty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "window has no client area"));
    }
    const float render_scale = scale_override > 0.0f ? scale_override : impl_->scale;
    const int expected_width = pixelSize(client_size.width, render_scale);
    const int expected_height = pixelSize(client_size.height, render_scale);
    if (static_cast<int>(bitmap->GetWidth()) != expected_width ||
        static_cast<int>(bitmap->GetHeight()) != expected_height) {
        return std::unexpected(Error::make(
            ErrorCode::InvalidArgument,
            std::format("target image must be {}x{} pixels for scale {:.2f}", expected_width,
                        expected_height, render_scale)));
    }
    Gdiplus::Graphics graphics(bitmap);
    paintScene(static_cast<void*>(&graphics), render_scale, dirty);
    return {};
}

Status Window::saveScreenshot(const std::filesystem::path& file, float scale_override) {
    Image image = renderToImage(scale_override);
    if (image.isNull()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "cannot render window to image"));
    }
    return image.savePng(file);
}

}  // namespace aurora
