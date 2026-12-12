#include <afxwin.h>
#include "workload.inc"

CWinApp application;

class Host final : public CWnd {
public:
    bench::Table table;
    CDC surface;
    CBitmap image;
    CFont font;
    CBitmap* old_image = nullptr;
    CFont* old_font = nullptr;
    bool initialize() {
        if (!CreateEx(0, AfxRegisterWndClass(0), L"MFC comparison", WS_POPUP,
                      0, 0, bench::width, bench::height, nullptr, nullptr)) return false;
        BITMAPINFO desc{};
        desc.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        desc.bmiHeader.biWidth = bench::width;
        desc.bmiHeader.biHeight = -bench::height;
        desc.bmiHeader.biPlanes = 1;
        desc.bmiHeader.biBitCount = 32;
        void* pixels = nullptr;
        if (!surface.CreateCompatibleDC(nullptr) ||
            !image.Attach(::CreateDIBSection(nullptr, &desc, DIB_RGB_COLORS, &pixels, nullptr, 0)) ||
            !font.CreateFont(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI")) return false;
        old_image = surface.SelectObject(&image);
        old_font = surface.SelectObject(&font);
        surface.SetBkMode(TRANSPARENT);
        return old_image && old_font;
    }
    ~Host() override {
        if (old_font) surface.SelectObject(old_font);
        if (old_image) surface.SelectObject(old_image);
        if (GetSafeHwnd()) DestroyWindow();
    }
    static COLORREF color(unsigned rgb) { return RGB(rgb >> 16, rgb >> 8, rgb); }
    bool frame() {
        surface.FillSolidRect(0, 0, bench::width, bench::height, RGB(255, 255, 255));
        table.draw([&](int x, int y, unsigned bg, unsigned fg, const char* text) {
            CRect cell(x, y, x + bench::cell_width, y + bench::row_height);
            surface.FillSolidRect(&cell, color(bg));
            surface.SetTextColor(color(fg));
            cell.left += 4;
            wchar_t label[20]{};
            ::MultiByteToWideChar(CP_UTF8, 0, text, -1, label, 20);
            surface.DrawText(label, -1, &cell, DT_SINGLELINE | DT_LEFT | DT_VCENTER | DT_NOPREFIX);
        });
        return ::GdiFlush() != FALSE;
    }
    void press(int y) { SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, y)); }
    afx_msg void OnLButtonDown(UINT, CPoint point) { table.select(point.y); }
    unsigned rgb(int x, int y) { return color(surface.GetPixel(x, y)); }
    DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(Host, CWnd)
    ON_WM_LBUTTONDOWN()
END_MESSAGE_MAP()

int main() {
    const auto start = bench::Clock::now();
    if (!AfxWinInit(::GetModuleHandle(nullptr), nullptr, ::GetCommandLine(), SW_HIDE)) return 1;
    Host host;
    if (!host.initialize()) return 1;
    return bench::measure("MFC", start, host);
}
