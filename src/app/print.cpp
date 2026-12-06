// Aurora UI: print the current window through the Win32 print dialog.
module;

#include <windows.h>
#include <objidl.h>
#include <commdlg.h>
#include <gdiplus.h>

module aurora;

import std;
import :internal;

namespace aurora {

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

}  // namespace aurora

