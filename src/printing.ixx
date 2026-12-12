export module aurora.ui:printing;

import std;
import aurora.core;

export {
namespace aurora {
// Page geometry for print pagination/preview (pixels at 96 DPI).
struct PrintPageSettings {
    Size page_size{794.0f, 1123.0f};  // A4 portrait at 96 DPI
    Insets margins{48.0f, 48.0f, 48.0f, 48.0f};
    // 0-based inclusive page range; last_page < 0 means "to the end".
    int first_page = 0;
    int last_page = -1;
    int copies = 1;
};

struct PrinterInfo {
    std::string name;
    bool is_default = false;
};

// Installed Windows printers (Win32 spooler enumeration).
std::vector<PrinterInfo> enumeratePrinters();
}  // namespace aurora
}  // export
