// Aurora UI: dependency-free PDF export for rendered pages.
module aurora.ui;

import std;
import :internal;

namespace aurora {

void PdfDocument::addImagePage(const Image& image, Size page_size) {
    if (image.isNull()) {
        return;
    }
    Page page;
    page.width = std::max(1, static_cast<int>(std::lround(image.size().width)));
    page.height = std::max(1, static_cast<int>(std::lround(image.size().height)));
    page.page_size = page_size.width > 0.0f && page_size.height > 0.0f
                         ? page_size
                         : image.size();
    page.rgb.resize(static_cast<std::size_t>(page.width) *
                    static_cast<std::size_t>(page.height) * 3U);
    if (auto pixels = image.copyRgbPixels(); pixels.has_value()) {
        page.rgb = std::move(*pixels);
    } else {
        std::size_t target = 0;
        for (int y = 0; y < page.height; ++y) {
            for (int x = 0; x < page.width; ++x) {
                const Color color = image.pixelAt(x, y);
                page.rgb[target++] = color.r;
                page.rgb[target++] = color.g;
                page.rgb[target++] = color.b;
            }
        }
    }
    pages_.push_back(std::move(page));
}

int PdfDocument::pageCount() const noexcept {
    return static_cast<int>(pages_.size());
}

Status PdfDocument::save(const std::filesystem::path& file) const {
    if (pages_.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "PDF has no pages"));
    }
    std::string output = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
    std::vector<std::size_t> offsets(1, 0);
    const auto addObject = [&](const std::string& body) -> int {
        const int id = static_cast<int>(offsets.size());
        offsets.push_back(output.size());
        output += std::to_string(id) + " 0 obj\n" + body + "\nendobj\n";
        return id;
    };
    const int catalog = addObject("<< /Type /Catalog /Pages 2 0 R >>");
    (void)catalog;
    std::string kids;
    for (int index = 0; index < pageCount(); ++index) {
        kids += std::to_string(3 + index * 3) + " 0 R ";
    }
    addObject("<< /Type /Pages /Kids [" + kids + "] /Count " +
              std::to_string(pageCount()) + " >>");

    for (int index = 0; index < pageCount(); ++index) {
        const Page& page = pages_[static_cast<std::size_t>(index)];
        const int page_id = 3 + index * 3;
        const int content_id = page_id + 1;
        const int image_id = page_id + 2;
        const int width = std::max(1, static_cast<int>(std::lround(page.page_size.width)));
        const int height = std::max(1, static_cast<int>(std::lround(page.page_size.height)));
        addObject("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " +
                  std::to_string(width) + " " + std::to_string(height) +
                  "] /Resources << /XObject << /Im0 " + std::to_string(image_id) +
                  " 0 R >> >> /Contents " + std::to_string(content_id) + " 0 R >>");
        const std::string content = "q " + std::to_string(width) + " 0 0 " +
                                    std::to_string(height) + " 0 0 cm /Im0 Do Q\n";
        addObject("<< /Length " + std::to_string(content.size()) + " >>\nstream\n" +
                  content + "endstream");
        std::string image_object =
            "<< /Type /XObject /Subtype /Image /Width " + std::to_string(page.width) +
            " /Height " + std::to_string(page.height) +
            " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Length " +
            std::to_string(page.rgb.size()) + " >>\nstream\n";
        image_object.append(reinterpret_cast<const char*>(page.rgb.data()), page.rgb.size());
        image_object += "\nendstream";
        addObject(image_object);
    }

    const std::size_t xref_offset = output.size();
    output += "xref\n0 " + std::to_string(offsets.size()) + "\n";
    output += "0000000000 65535 f \n";
    for (std::size_t index = 1; index < offsets.size(); ++index) {
        char line[24]{};
        std::snprintf(line, sizeof(line), "%010zu 00000 n \n", offsets[index]);
        output += line;
    }
    output += "trailer\n<< /Size " + std::to_string(offsets.size()) + " /Root 1 0 R >>\n";
    output += "startxref\n" + std::to_string(xref_offset) + "\n%%EOF\n";

    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot create PDF"));
    }
    stream.write(output.data(), static_cast<std::streamsize>(output.size()));
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot write PDF"));
    }
    return {};
}

}  // namespace aurora
