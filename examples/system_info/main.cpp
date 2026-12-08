// Aurora UI system report: OS/build, monitors/DPI, high-contrast and DXGI
// adapters. Used as release-matrix evidence on real machines.
#include <cstdio>

#include <windows.h>
#include <shellscalingapi.h>
#include <winternl.h>

import std;
import aurora;

namespace {

struct MonitorReport {
    RECT rect{};
    UINT dpi = 96;
    bool primary = false;
};

BOOL CALLBACK monitorCallback(HMONITOR monitor, HDC, LPRECT, LPARAM context) {
    auto* monitors = reinterpret_cast<std::vector<MonitorReport>*>(context);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info) == FALSE) {
        return TRUE;
    }
    MonitorReport report;
    report.rect = info.rcMonitor;
    report.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
    UINT dpi_x = 96;
    UINT dpi_y = 96;
    if (SUCCEEDED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y))) {
        report.dpi = dpi_x;
    }
    monitors->push_back(report);
    return TRUE;
}

}  // namespace

int main() {
    RTL_OSVERSIONINFOW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    const auto rtl_get_version = reinterpret_cast<LONG(WINAPI*)(PRTL_OSVERSIONINFOW)>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    if (rtl_get_version != nullptr) {
        (void)rtl_get_version(&version);
    }
    std::printf("windows=%lu.%lu.%lu\n", version.dwMajorVersion, version.dwMinorVersion,
                version.dwBuildNumber);

    SYSTEM_INFO system_info{};
    GetNativeSystemInfo(&system_info);
    std::printf("processors=%lu page_size=%lu arch=%u\n", system_info.dwNumberOfProcessors,
                system_info.dwPageSize, static_cast<unsigned>(system_info.wProcessorArchitecture));

    HIGHCONTRASTW high_contrast{};
    high_contrast.cbSize = sizeof(high_contrast);
    const bool contrast_on =
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(high_contrast), &high_contrast, 0) != FALSE &&
        (high_contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    std::printf("high_contrast=%d\n", contrast_on ? 1 : 0);

    std::vector<MonitorReport> monitors;
    EnumDisplayMonitors(nullptr, nullptr, monitorCallback, reinterpret_cast<LPARAM>(&monitors));
    std::printf("monitors=%zu\n", monitors.size());
    for (const MonitorReport& monitor : monitors) {
        std::printf("monitor=%ldx%ld at %ld,%ld dpi=%u primary=%d\n",
                    monitor.rect.right - monitor.rect.left,
                    monitor.rect.bottom - monitor.rect.top, monitor.rect.left,
                    monitor.rect.top, monitor.dpi, monitor.primary ? 1 : 0);
    }

    for (const aurora::GpuAdapterInfo& adapter : aurora::enumerateGpuAdapters()) {
        std::printf("gpu=%s software=%d dedicated=%llu shared=%llu\n", adapter.name.c_str(),
                    adapter.software ? 1 : 0,
                    static_cast<unsigned long long>(adapter.dedicated_video_memory),
                    static_cast<unsigned long long>(adapter.shared_system_memory));
    }

    for (const aurora::Theme& theme : {aurora::Theme::light(), aurora::Theme::dark(),
                                       aurora::Theme::highContrast()}) {
        std::printf("theme=%s text_contrast=%.2f accent_contrast=%.2f\n", theme.name.c_str(),
                    aurora::contrastRatio(theme.palette.text, theme.palette.window),
                    aurora::contrastRatio(theme.palette.onAccent, theme.palette.accent));
    }
    return 0;
}
