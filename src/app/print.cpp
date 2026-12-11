// Aurora UI: print the current window through the Win32 print dialog.
module;

#include <windows.h>
#include <objidl.h>
#include <commdlg.h>
#include <gdiplus.h>
#include <winspool.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

struct PrintDialogMemory {
    PRINTDLGW& dialog;
    ~PrintDialogMemory() {
        if (dialog.hDevMode != nullptr) {
            ::GlobalFree(dialog.hDevMode);
        }
        if (dialog.hDevNames != nullptr) {
            ::GlobalFree(dialog.hDevNames);
        }
    }
};

}  // namespace

std::vector<PrinterInfo> enumeratePrinters() {
    DWORD needed = 0;
    DWORD returned = 0;
    (void)::EnumPrintersW(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, nullptr, 4, nullptr, 0,
                          &needed, &returned);
    if (needed == 0) {
        return {};
    }
    std::vector<unsigned char> buffer(needed);
    if (::EnumPrintersW(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, nullptr, 4,
                        buffer.data(), needed, &needed, &returned) == FALSE) {
        return {};
    }
    DWORD default_size = 0;
    (void)::GetDefaultPrinterW(nullptr, &default_size);
    std::wstring default_name;
    if (default_size > 0) {
        default_name.resize(default_size);
        if (::GetDefaultPrinterW(default_name.data(), &default_size) == FALSE) {
            default_name.clear();
        } else if (!default_name.empty() && default_name.back() == L'\0') {
            default_name.pop_back();
        }
    }
    std::vector<PrinterInfo> printers;
    const auto* entries = reinterpret_cast<const PRINTER_INFO_4W*>(buffer.data());
    printers.reserve(returned);
    for (DWORD index = 0; index < returned; ++index) {
        if (entries[index].pPrinterName == nullptr) {
            continue;
        }
        printers.push_back(PrinterInfo{wideToUtf8(entries[index].pPrinterName),
                                       entries[index].pPrinterName == default_name});
    }
    return printers;
}

Status Window::print(std::string document_name) {
    Image image = renderToImage(1.0f);
    if (image.isNull()) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "window rendered empty image"));
    }
    PRINTDLGW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = static_cast<HWND>(nativeHandle());
    dialog.Flags = PD_RETURNDC | PD_NOSELECTION | PD_NOPAGENUMS;
    if (::PrintDlgW(&dialog) == FALSE) {
        return {};
    }
    if (dialog.hDC == nullptr) {
        return std::unexpected(Error::make(ErrorCode::Win32, "print dialog returned no DC"));
    }
    const PrintDialogMemory dialog_memory{dialog};

    const std::wstring name = utf8ToWide(document_name);
    DOCINFOW document{};
    document.cbSize = sizeof(document);
    document.lpszDocName = name.c_str();
    if (::StartDocW(dialog.hDC, &document) <= 0) {
        ::DeleteDC(dialog.hDC);
        return std::unexpected(Error::fromWin32("StartDoc"));
    }

    Status result{};
    if (::StartPage(dialog.hDC) <= 0) {
        result = std::unexpected(Error::fromWin32("StartPage"));
    } else {
        auto* bitmap = static_cast<Gdiplus::Bitmap*>(image.nativeBitmapHandle());
        if (bitmap == nullptr || bitmap->GetLastStatus() != Gdiplus::Ok) {
            result = std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid print bitmap"));
        } else {
            Gdiplus::Graphics graphics(dialog.hDC);
            graphics.SetPageUnit(Gdiplus::UnitPixel);
            const Size pixels = image.size();
            if (graphics.DrawImage(bitmap, 0, 0, static_cast<INT>(pixels.width),
                                   static_cast<INT>(pixels.height)) != Gdiplus::Ok) {
                result = std::unexpected(Error::make(ErrorCode::Win32, "DrawImage to printer failed"));
            }
        }
        if (result) {
            if (::EndPage(dialog.hDC) <= 0) {
                result = std::unexpected(Error::fromWin32("EndPage"));
            }
        } else {
            (void)::EndPage(dialog.hDC);
        }
    }

    if (result) {
        (void)::EndDoc(dialog.hDC);
    } else {
        (void)::AbortDoc(dialog.hDC);
    }
    ::DeleteDC(dialog.hDC);
    return result;
}

Status Window::printPages(const PrintPageSettings& settings, std::string document_name) {
    std::vector<Image> pages = renderPrintPages(settings);
    if (pages.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "no print pages"));
    }
    PRINTDLGW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = static_cast<HWND>(nativeHandle());
    dialog.Flags = PD_RETURNDC | PD_NOSELECTION | PD_NOPAGENUMS;
    if (::PrintDlgW(&dialog) == FALSE) {
        return {};
    }
    if (dialog.hDC == nullptr) {
        return std::unexpected(Error::make(ErrorCode::Win32, "print dialog returned no DC"));
    }
    const PrintDialogMemory dialog_memory{dialog};
    const std::wstring name = utf8ToWide(document_name);
    DOCINFOW document{};
    document.cbSize = sizeof(document);
    document.lpszDocName = name.c_str();
    if (::StartDocW(dialog.hDC, &document) <= 0) {
        ::DeleteDC(dialog.hDC);
        return std::unexpected(Error::fromWin32("StartDoc"));
    }
    Status result{};
    const int first = std::max(0, settings.first_page);
    const int last = settings.last_page < 0
                         ? static_cast<int>(pages.size()) - 1
                         : std::min(settings.last_page, static_cast<int>(pages.size()) - 1);
    const int copies = std::max(1, settings.copies);
    for (int copy = 0; copy < copies && result; ++copy) {
        for (int page = first; page <= last && result; ++page) {
            if (::StartPage(dialog.hDC) <= 0) {
                result = std::unexpected(Error::fromWin32("StartPage"));
                break;
            }
            auto* bitmap =
                static_cast<Gdiplus::Bitmap*>(pages[static_cast<std::size_t>(page)].nativeBitmapHandle());
            if (bitmap == nullptr || bitmap->GetLastStatus() != Gdiplus::Ok) {
                result = std::unexpected(Error::make(ErrorCode::InvalidFormat,
                                                     "invalid print page bitmap"));
            } else {
                Gdiplus::Graphics graphics(dialog.hDC);
                graphics.SetPageUnit(Gdiplus::UnitPixel);
                if (graphics.DrawImage(bitmap, 0, 0, static_cast<INT>(settings.page_size.width),
                                       static_cast<INT>(settings.page_size.height)) !=
                    Gdiplus::Ok) {
                    result = std::unexpected(
                        Error::make(ErrorCode::Win32, "DrawImage page to printer failed"));
                }
            }
            if (::EndPage(dialog.hDC) <= 0 && result) {
                result = std::unexpected(Error::fromWin32("EndPage"));
            }
        }
    }
    if (result) {
        (void)::EndDoc(dialog.hDC);
    } else {
        (void)::AbortDoc(dialog.hDC);
    }
    ::DeleteDC(dialog.hDC);
    return result;
}

std::vector<Image> Window::renderPrintPages(const PrintPageSettings& settings,
                                            float scale_override) {    Image source = renderToImage(scale_override);
    if (source.isNull()) {
        return {};
    }
    auto* bitmap = static_cast<Gdiplus::Bitmap*>(source.nativeBitmapHandle());
    if (bitmap == nullptr || bitmap->GetLastStatus() != Gdiplus::Ok) {
        return {};
    }
    const int page_width = std::max(1, static_cast<int>(std::lround(settings.page_size.width)));
    const int page_height = std::max(1, static_cast<int>(std::lround(settings.page_size.height)));
    const int margin_left = std::max(0, static_cast<int>(std::lround(settings.margins.left)));
    const int margin_top = std::max(0, static_cast<int>(std::lround(settings.margins.top)));
    const int margin_right = std::max(0, static_cast<int>(std::lround(settings.margins.right)));
    const int margin_bottom = std::max(0, static_cast<int>(std::lround(settings.margins.bottom)));
    const int content_width = std::max(1, page_width - margin_left - margin_right);
    const int content_height = std::max(1, page_height - margin_top - margin_bottom);
    const Size source_size = source.size();
    const float fit = std::min(1.0f, static_cast<float>(content_width) /
                                        std::max(1.0f, source_size.width));
    const int source_slice = std::max(1, static_cast<int>(std::floor(content_height / fit)));
    const int page_count =
        std::max(1, (static_cast<int>(source_size.height) + source_slice - 1) / source_slice);
    std::vector<Image> pages;
    pages.reserve(static_cast<std::size_t>(page_count));
    for (int page = 0; page < page_count; ++page) {
        Image page_image = Image::create(page_width, page_height);
        auto* page_bitmap = static_cast<Gdiplus::Bitmap*>(page_image.nativeBitmapHandle());
        if (page_bitmap == nullptr) {
            break;
        }
        Gdiplus::Graphics graphics(page_bitmap);
        graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        graphics.Clear(Gdiplus::Color(255, 255, 255, 255));
        graphics.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        const int source_y = page * source_slice;
        const int slice_height = std::min(source_slice, static_cast<int>(source_size.height) - source_y);
        if (slice_height > 0) {
            const float destination_width = source_size.width * fit;
            const float destination_height = slice_height * fit;
            const float destination_x =
                margin_left + (content_width - destination_width) * 0.5f;
            graphics.DrawImage(bitmap,
                               Gdiplus::RectF(destination_x, static_cast<float>(margin_top),
                                              destination_width, destination_height),
                               0.0f, static_cast<float>(source_y), source_size.width,
                               static_cast<float>(slice_height), Gdiplus::UnitPixel);
        }
        pages.push_back(std::move(page_image));
    }
    return pages;
}

}  // namespace aurora


