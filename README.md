# Aurora UI

> 自研 Windows 桌面 UI 库 · **C++23** · **C++ modules** · **Win32 + GDI+** · 静态库 · **MIT**

Aurora UI 是一个从零实现的 Windows 桌面 UI 库，形态上接近 **Qt**（Widget 树、布局、信号槽、主题、DPI）与 **MFC**（Win32 消息驱动），但**全部自绘**，不依赖 Qt / MFC / .NET / Direct2D。

- **纯 C++23 + Modules**：公共 API 以 `import aurora;` 提供（module facade + 显式导出 101 个 API 名称），内部仍用 C++23 `std::expected`、`std::format`、`std::move_only_function`、deducing this、`std::ranges`、concepts，无 moc、无反射、无代码生成。
- **模块化内核**：公共 API 由 `modules/aurora.cppm` module facade 暴露（`import aurora;`），名称由 `tools/gen_module_facade.py` 从 AST 生成；`aurora_module_layers` CTest 检查 facade，`aurora_module_smoke` 纯 module 消费。GCC 16.2 的 MinGW 工具链无法把 Win32 实现单元全 module 化（`import std` 与 `<windows.h>` 冲突，见 `docs/06`），实现层保留传统 TU。
- **性能可测量**：内置 `aurora_benchmarks`（构造/布局/绘制/事件/文本/主题/局部重绘）；GDI+ 双缓冲、脏矩形 blit、文本测量/圆角路径/StringFormat 缓存。详见 [docs/05-性能与模块化.md](docs/05-性能与模块化.md)。
- **Win32 + GDI+**：窗口、消息、DPI、DWM 暗色标题栏走 Win32；绘制走 GDI+（抗锯齿、圆角、渐变、PNG 编解码）。公共头文件**不包含** `<windows.h>`。
- **DIP 坐标系**：所有公共几何 API 使用 DIP（1/96 英寸，`float`）；启动即设置 per-monitor DPI awareness v2，窗口跨显示器自动响应 `WM_DPICHANGED`。
- **可验证**：窗口可离屏渲染为 PNG；支持程序化注入鼠标/键盘事件；测试跑 CTest。

> **状态**：`v0.1.0` 开发中。核心框架（Application / Window / Widget / 事件 / 布局 / Painter / Theme / DPI / 截图）已可用；控件与示例按里程碑推进，详见 [功能状态](#功能状态) 与 [Roadmap](#roadmap)。

## 目录

- [截图](#截图)
- [性能与模块化](#性能与模块化)
- [功能状态](#功能状态)
- [环境要求](#环境要求)
- [快速开始](#快速开始)
- [最小示例](#最小示例)
- [核心用法速览](#核心用法速览)
- [目录结构](#目录结构)
- [C++23 特性](#c23-特性)
- [与 Qt / MFC 对比](#与-qt--mfc-对比)
- [设计约定](#设计约定)
- [已知限制](#已知限制)
- [Roadmap](#roadmap)
- [文档](#文档)
- [脚本](#脚本)
- [贡献](#贡献)
- [License](#license)

## 截图

以下截图均由 `gallery --screenshot` **离屏渲染**生成（无窗口、可复现），源文件在 [`docs/screenshots/`](docs/screenshots/)：

| 亮色主题（1180×820 DIP @1x） | 暗色主题（1180×820 DIP @1x） |
|---|---|
| ![light](docs/screenshots/gallery-light.png) | ![dark](docs/screenshots/gallery-dark.png) |

| 悬停 / 焦点状态 | 关于对话框 |
|---|---|
| ![focus](docs/screenshots/gallery-light-focus.png) | ![dialog](docs/screenshots/gallery-dialog.png) |

高 DPI 版本见 `docs/screenshots/gallery-light@1.5x.png` / `gallery-dark@1.5x.png`（1.5 倍像素密度，用于验证 DPI 缩放）。

## 性能与模块化

- **基准可复现**：`aurora_benchmarks` 覆盖构造/布局/绘制/事件/文本测量/主题切换/局部重绘；详见 [docs/05-性能与模块化.md](docs/05-性能与模块化.md)。
- **Release 关键数字**（GCC 16.2 + module facade；1180×820 DIP 场景，约 90 控件）：鼠标事件 ~0.1 µs、Tab 焦点链 ~0.1 µs、重复文本测量 ~0.1 µs、场景构造 ~24 µs；全窗绘制 ~3.6 ms，主要成本仍是 GDI+ 软件光栅（500 次 DrawString ≈ 12.5 ms）。
- **已优化路径**：GDI+ 画刷/画笔/StringFormat/圆角路径/文本测量缓存、backbuffer `Graphics` 复用、只 blit 脏矩形、`renderInto(Image&, dirty)` 局部渲染、无协程的 `forEachPreorder`、布局 dirty 标记、hover 命中复用、DWM 暗色标题状态缓存。
- **模块化**：公共模块 `import aurora;`（facade 导出全部 API）；实现仍按 `src/{core,paint,theme,layout,widgets,app}` 分层编译；`aurora_module_layers` CTest 与 module smoke 检查模块消费路径。GCC 16.2 源码构建与 MinGW 限制见 [docs/06-GCC16.2-工具链.md](docs/06-GCC16.2-工具链.md)。

## 功能状态

| 模块 | 状态 | 说明 |
|---|---|---|
| Application / Window / Widget 树 | ✅ 已实现 | 单实例 Application、消息循环、顶层 `Window`（HWND 封装）、`Widget` 父子所有权树、默认根 `Panel` 内容区 |
| 事件系统 | ✅ 已实现 | 命中测试 → 目标事件 → 父链**冒泡**；焦点（`FocusPolicy`）、悬停、鼠标捕获；`Mouse/Wheel/Key/TextInput/Paint/Resize/Focus/Close/ContextMenu` 事件 |
| 布局 | ✅ 已实现 | `Constraints` + `Layout` 两阶段接口；`BoxLayout` / `GridLayout` / `FlowLayout`；`layoutStretch` / `layoutAlignment` / 边距 / `invalidateLayout` |
| 绘制 | ✅ 已实现 | GDI+ 双缓冲（无闪烁）、`Painter`（填充/描边/渐变/路径/文本/图像）、`Path`、`Font`、`Image`；`measureText` 可脱离 Painter 测量 |
| 主题 | ✅ 已实现 | `Theme::light()` / `Theme::dark()` 值类型，`Application::setTheme()` 热切换；DWM 暗色标题栏（不支持时静默降级） |
| DPI | ✅ 已实现 | per-monitor v2、`Window::dpi()/scale()`、`WM_DPICHANGED` 重排；公共 API 全 DIP |
| 离屏渲染 / 截图 | ✅ 已实现 | `Window::renderToImage(scale)` / `saveScreenshot(path, scale)`，窗口不可见时同样可用 |
| Timer / 剪贴板 | ✅ 已实现 | 绑定消息循环的 `Timer`；UTF-8 文本剪贴板 `clipboardText()` / `setClipboardText()` |
| 信号槽 / 错误处理 | ✅ 已实现 | 无 moc 的 `Signal<...>`（槽为 `std::move_only_function`）；`Connection` 可丢弃句柄 + `ScopedConnection` RAII；`Result<T>` / `Status`（`std::expected`） |
| 基础控件（B 组） | ✅ 已实现 | `Label` / `Button` / `CheckBox` / `RadioButton` / `ProgressBar` / `Slider` / `GroupBox` / `Separator` / `Spacer` / `StatusBar` |
| 文本与滚动控件（C 组） | ✅ 已实现 | `ScrollBar` / `TextBox` / `ListBox` / `ScrollView` / `ComboBox` |
| 复杂控件（D 组） | ✅ 已实现 | `TabView` / `MenuBar` / `Dialog` / `MessageDialog`（见 [docs/03](docs/03-控件与实现约定.md) 契约） |
| 模块化构建 | ✅ 已实现 | 公共 `import aurora;`（facade 导出 101 个 API 名称）；`tests/module/aurora_module_smoke` 只使用 modules；Win32 实现因 GCC/MinGW 限制保留传统 TU |
| `gallery` 示例 + 截图模式 | ✅ 已实现 | `gallery.exe`：可交互控件画廊；`gallery --screenshot <dir>` 离屏输出 light/dark、1x/1.5x、hover/focus 与对话框 PNG（无需可见窗口） |
| 测试套件 | ✅ 已建立 | 自研框架 + **120 用例 / 1300 checks**；另含 **module smoke**（`import aurora;`）与模块 facade CTest；高 DPI 像素回归、局部渲染一致性、gallery 截图冒烟 |
| 性能基准 | ✅ 已建立 | `aurora_benchmarks`：绘制/布局/事件/文本/主题/局部重绘；Release 下事件 ~0.1 µs、场景构造 ~24 µs；数据与优化记录见 [docs/05](docs/05-性能与模块化.md) |
| 日志设施 | ❌ 未提供 | 暂无专用 Log API（roadmap）；错误优先通过 `Result` 返回 |

> 功能状态以 `include/aurora/`、`src/` 与 `tests/` 的实际内容为准；最近一次全量构建 `-Werror` 零警告，`ctest` 120 用例 / 1300 checks 全绿，gallery 截图人工审查通过。

## 环境要求

| 项目 | 要求 | 说明 |
|---|---|---|
| 操作系统 | **Windows 10 版本 2004（build 19041）及以上 / Windows 11，x64** | 使用 per-monitor DPI v2、DWM 暗色标题栏；Windows 7/8 未支持 |
| 编译器 | **MinGW-w64 GCC >= 16**（本仓库使用 **GCC 16.2.0**，源码构建并安装到 `D:\Tools\gcc`） | 需要 C++ modules；CMake 配置阶段对 GCC < 16 直接报错。构建/安装细节见 [docs/06](docs/06-GCC16.2-工具链.md) |
| CMake | **>= 4.2**（实测 4.3.2） | 使用 `FILE_SET CXX_MODULES` 与 CMake Presets v6 |
| 生成器 | **Ninja** | 预设固定 `Ninja`；需在 `PATH` 中 |
| 工具链 | `g++`、`cmake`、`ninja` 在 `PATH` | `CMakePresets.json` 固定 `CMAKE_CXX_COMPILER=D:/Tools/gcc/bin/g++.exe`，同时把 GCC bin 加入 PATH |
| PowerShell | Windows PowerShell 5.1 或 PowerShell 7+ | `scripts/*.ps1` 同时兼容两者 |

运行时依赖仅为系统自带的 Win32 / GDI+ / DWM 等 DLL（`gdiplus`、`user32`、`gdi32`、`ole32`、`dwmapi`、`imm32` 等，由 CMake 自动链接），静态库本身无第三方依赖。

## 快速开始

在项目根目录（`README.md` 所在目录）打开 PowerShell：

```powershell
# 1. 配置（Debug）
cmake --preset debug

# 2. 构建
cmake --build --preset debug

# 3. 运行 hello 示例（GUI 窗口）
.\build\debug\bin\hello.exe

# 4. 运行 gallery 控件画廊（交互式）
.\build\debug\bin\gallery.exe

# 5. 生成 gallery 离线截图（离屏渲染，无需可见窗口；输出到 docs/screenshots）
.\build\debug\bin\gallery.exe --screenshot docs\screenshots

# 6. 运行测试（120 用例 + module smoke + 模块 facade gate）
ctest --preset debug

# 7. 性能基准（推荐 release）
cmake --preset release
cmake --build --preset release --target aurora_benchmarks
.\build\release\bin\aurora_benchmarks.exe
```

Release 版本：把 `debug` 换成 `release`（`cmake --preset release`、`cmake --build --preset release`）。产物目录：

```
build/<preset>/
├─ bin/    # hello.exe、gallery.exe、aurora_tests.exe
└─ lib/    # libaurora.a
```

常用 CMake 开关（在配置命令后追加）：

```powershell
cmake --preset debug -DAURORA_BUILD_EXAMPLES=OFF    # 不构建示例
cmake --preset debug -DAURORA_BUILD_TESTS=OFF       # 不构建测试
cmake --preset debug -DAURORA_BUILD_BENCHMARKS=OFF  # 不构建性能基准
cmake --preset debug -DAURORA_WARNINGS_AS_ERRORS=OFF   # 临时关闭 -Werror
```

### 模块化引入

公共 API 是一个真正的 C++ module：

```cpp
import aurora;   // 导入 aurora::Application / Widget / Painter / Theme / 全部控件

// 模块 facade 不导出 std（GCC + MinGW 的 std 模块与 <windows.h> 冲突），
// 使用标准库时正常包含所需头文件即可：
#include <memory>
#include <string>
```

Win32-aware 入口（需要 `<windows.h>` 的 TU）继续使用公共头文件；需要模块入口时把 Win32 入口放到单独 TU，其余 UI 逻辑用 `import aurora;`。参见 `examples/module_demo` 与 `tests/module/`。

### 用脚本（等价封装）

```powershell
.\scripts\build.ps1                          # 配置 + 构建 debug
.\scripts\build.ps1 -Preset release -Clean   # 清掉 build/release 后重新构建
.\scripts\test.ps1                           # 构建 + ctest --preset debug --output-on-failure
.\scripts\test.ps1 -NoBuild -TestFilter aurora
.\scripts\screenshot.ps1                     # gallery --screenshot 输出到 docs/screenshots/
.\scripts\bench.ps1 -Preset release          # 构建并运行性能基准
```

若提示脚本被禁止运行，可绕过执行策略：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1
```

### 在自己的项目中使用

当前以 CMake 子目录方式集成（仓库尚未提供 `install` / `find_package` 导出）：

```cmake
cmake_minimum_required(VERSION 4.2)
project(MyApp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES ON)

# 只引入库，不构建 Aurora 自己的示例和测试
set(AURORA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(AURORA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/aurora-ui aurora-build)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE Aurora::aurora)

# GUI 子系统 + wWinMain 入口
set_target_properties(my_app PROPERTIES WIN32_EXECUTABLE TRUE)
if(MINGW)
    target_link_options(my_app PRIVATE -municode)
endif()
```

## 最小示例

用 `Application` + `Window` + 自定义 `Widget::paintEvent` 画一个窗口（参照 [`examples/hello/main.cpp`](examples/hello/main.cpp)）：

```cpp
// main.cpp — GUI 子系统，入口为 wWinMain（MinGW 需 -municode）。
#include <windows.h>

#include <exception>
#include <memory>

#include "aurora/aurora.hpp"

namespace {

class HelloContent : public aurora::Widget {
public:
    HelloContent() : Widget("HelloContent") {}

    // 自然尺寸（DIP）；窗口会把它拉伸到客户区大小。
    aurora::Size sizeHint() const override { return {720.0f, 480.0f}; }

    void paintEvent(aurora::PaintEvent& event) override {
        aurora::Painter& painter = event.painter();
        const aurora::Theme& theme = this->theme();  // 当前主题（含 light/dark）
        const aurora::Rect bounds = rect();          // 局部坐标，单位 DIP

        painter.fillRect(bounds, theme.palette.window);

        const aurora::Rect card = bounds.deflated(aurora::Insets::all(48.0f));
        painter.fillRoundedRect(card, theme.metrics.cornerRadius, theme.palette.surface);
        painter.drawRoundedRect(card, theme.metrics.cornerRadius, theme.palette.border);

        const aurora::TextAlignment centered{aurora::TextHAlign::Center, aurora::TextVAlign::Middle};
        painter.drawText(card, "Hello, Aurora UI", theme.fonts.heading, theme.palette.text, centered);
    }
};

}  // namespace

int WINAPI wWinMain(HINSTANCE /*instance*/, HINSTANCE /*previous*/, PWSTR /*command_line*/, int /*show*/) {
    try {
        aurora::Application application("Aurora Demo");

        aurora::Window window(aurora::WindowOptions{
            .title = "Aurora Demo",
            .size = {720.0f, 480.0f},
        });
        window.setContent(std::make_unique<HelloContent>());
        window.show();

        return application.run();  // 消息循环，直到 quit() 或最后一个窗口关闭
    } catch (const std::exception& error) {
        MessageBoxA(nullptr, error.what(), "Aurora UI — error", MB_OK | MB_ICONERROR);
        return 1;
    }
}
```

要点：

1. **`Application` 必须有且只有一个**，且最先构造、最后析构（它持有 GDI+ 与窗口类）。
2. **`Window` 是顶层 HWND 封装，不是 Widget**；它拥有一个 `content` 根 Widget（构造时默认是 `Panel`，可 `setContent()` 替换）。
3. **Widget 由父节点拥有**（`std::unique_ptr`），通过 `addChild()` / `emplaceChild<T>()` 挂载；不能拷贝。
4. 绘制全部在 `paintEvent` 中完成，坐标是**相对本控件的 DIP**；需要重绘时调用 `update()`。
5. 所有初始化失败（GDI+、窗口类注册、无 `Application` 时创建 `Window`）都会**抛异常**，入口处捕获并报错。

更多内容（Widget 树、布局、事件、主题、DPI、截图、测试、排错）见 [docs/02-快速上手.md](docs/02-快速上手.md)。

### 模块入口（`import aurora;`）

不需要 `<windows.h>` 的 TU 可以直接消费公共模块；Win32/GDI+ 实现仍由库内部传统 TU 完成：

```cpp
// main.cpp — 控制台子系统也可以创建窗口并运行消息循环。
#include <memory>

import aurora;

int main() {
    aurora::Application application("Aurora module demo");
    aurora::Window window;
    window.setTitle("Aurora module demo");
    window.setSize({640.0f, 400.0f});

    auto content = std::make_unique<aurora::Panel>();
    auto label = std::make_unique<aurora::Label>();
    label->setText("Hello from import aurora;");
    content->addChild(std::move(label));
    window.setContent(std::move(content));
    window.show();

    return application.run();
}
```

完整示例见 [`examples/module_demo/main.cpp`](examples/module_demo/main.cpp)；module smoke 见 [`tests/module/main.cpp`](tests/module/main.cpp)。注意：**同一 TU 不要同时 `import aurora;` 和 `#include <windows.h>`**（GCC 16.2 MinGW 的 std module/Windows 头冲突；用头文件方式或拆分 TU）。

## 核心用法速览

### 事件处理

重写受保护的 `*Event` 虚函数；**处理了就 `event.accept()`**，未处理的鼠标/键盘事件继续向父控件冒泡（坐标自动平移）：

```cpp
class Swatch : public aurora::Widget {
public:
    Swatch() : Widget("Swatch") { setFocusPolicy(aurora::FocusPolicy::StrongFocus); }
    aurora::Size sizeHint() const override { return {96.0f, 96.0f}; }

protected:
    void mousePressEvent(aurora::MouseEvent& event) override {
        aurora::Widget::mousePressEvent(event);  // 基类负责 Click 焦点
        if (event.button() != aurora::MouseButton::Left) return;
        pressed_ = true;
        update();        // 请求重绘
        event.accept();  // 停止冒泡
    }
    void mouseReleaseEvent(aurora::MouseEvent& event) override {
        if (!pressed_) return;
        pressed_ = false;
        update();
        if (rect().contains(event.position())) { /* 点击命中逻辑 */ }
        event.accept();
    }

private:
    bool pressed_ = false;
};
```

- **悬停**：框架维护 `isHovered()`，进入/离开时调用 `mouseEnterEvent` / `mouseLeaveEvent`。
- **焦点**：`setFocusPolicy(FocusPolicy::Click / Tab / StrongFocus)`；`setFocus()`、`hasFocus()`、焦点链 Tab 遍历。
- **捕获**：鼠标按下后该控件获得捕获，直到抬起（拖拽类控件依赖此语义）。
- **键盘/文本**：`keyPressEvent` / `keyReleaseEvent` / `textInputEvent`（UTF-8 文本）。
- **关闭拦截**：重写 `closeEvent(CloseEvent&)`，`event.ignore()` 可阻止窗口关闭。

没有事件过滤器（不做 Qt 式 filter）；需要拦截就在虚函数里处理并 `accept()`。

### 信号槽

无 moc：`Signal<...>` 的 `connect()` 接受任意可调用对象（内部是 `std::move_only_function`，可捕获 move-only 类型）。
`Connection` 是**可丢弃句柄**（丢弃不会断连，仍需 `disconnect()` 或等 `Signal` 销毁）；需要 RAII 时用
`ScopedConnection`（析构自动断开）。

```cpp
aurora::Application application("Demo");

// Connection 是句柄，不保存也不会断连；需要用 disconnect() 时才保存。
application.themeChanged.connect([&application] { /* ... */ });

// ScopedConnection：析构时自动断开（RAII）
aurora::ScopedConnection quit_connection{application.aboutToQuit.connect([&application] { /* ... */ })};

// Window 信号：closed / resized(Size) / activated / deactivated / keyPressed(Key, Modifier)
aurora::Window window;
aurora::Connection resize_connection = window.resized.connect([&window](aurora::Size size) {
    // size 为 DIP 客户区大小
});

// Widget 析构信号（析构开始时发出，此时子控件尚未销毁）
window.content().destroyed.connect([&window] { /* ... */ });
```

自定义控件时直接暴露 `aurora::Signal<...>` 公有成员即可；已提供的基础控件信号如 `Button::clicked`、`CheckBox::toggled(bool)` / `clicked`、`RadioButton::toggled(bool)`。

### 主题切换

`Theme` 是值类型，`Application::setTheme()` 会热切换并自动重排/重绘所有窗口：

```cpp
application.setTheme(aurora::Theme::dark());   // 或 Theme::light()

// 基于当前主题微调后应用
aurora::Theme theme = application.theme().isDark() ? aurora::Theme::light() : aurora::Theme::dark();
theme.palette.accent = aurora::Color::fromRgb(0x7A, 0x5C, 0xFF);
theme.metrics.cornerRadius = 8.0f;
application.setTheme(std::move(theme));
```

自绘控件应从 `theme().palette` / `theme().metrics` / `theme().fonts` 取色取尺寸，不要硬编码颜色（否则暗色主题会失效）。
需要“记住颜色”时优先保存 `ColorRole`（如 `ColorRole::Accent`），绘制时用 `theme().color(role)` 解析，这样主题切换后自动跟随；
`Panel` / `Label` 等也提供 `setBackgroundRole` / `setColorRole` 等语义化接口。

### DPI

```cpp
const int dpi = window.dpi();        // 96、120、144、192 ...
const float scale = window.scale();  // 1.0、1.25、1.5、2.0 ...
```

公共 API 已经是 DIP，**不要**自己把布局尺寸乘以 `scale`（Painter 内部会按窗口 scale 放大）；`scale` 只在需要像素级决策时使用（位图、发丝线等）。跨显示器移动窗口会触发 `WM_DPICHANGED`，框架自动调整并重排。

### 离屏截图

```cpp
// 不要求窗口可见，也不需要消息循环
aurora::Status status = window.saveScreenshot("shot.png", 1.5f);
if (!status) {
    std::fprintf(stderr, "screenshot failed: %s\n", status.error().toString().c_str());
}

// 或者拿 Image 自行处理/断言像素
aurora::Image image = window.renderToImage(2.0f);
if (!image.isNull()) {
    const aurora::Color pixel = image.pixelAt(10, 10);
    image.savePng("shot@2x.png");
}
```

`scale_override <= 0` 时使用窗口当前 DPI scale。

## 目录结构

```
aurora-ui/
├─ CMakeLists.txt / CMakePresets.json
├─ cmake/AuroraHelpers.cmake           # 警告策略、示例/测试辅助函数、运行时 DLL 复制
├─ modules/aurora.cppm                 # 公共 module facade（由 tools/gen_module_facade.py 生成）
├─ include/aurora/                     # 公共头（实现与 Win32-aware TU 使用；不包含 <windows.h>）
│  ├─ core.hpp / paint.hpp / ...       # 六个 umbrella 头
│  ├─ core/                            # types, constraints, event, signal, error, strings
│  ├─ app/                             # application, window, timer, clipboard
│  ├─ paint/                           # painter, font, image
│  ├─ layout/                          # layout, box_layout, grid_layout, flow_layout
│  ├─ theme/                           # theme（Palette / Metrics / Typography）
│  └─ widgets/                         # widget, panel + 各控件
├─ src/                                # Win32/GDI+ 实现；core/paint/theme + layout/widgets/app
│  ├─ core/ app/ paint/ layout/ widgets/
│  └─ detail/                          # GDI+ 资源、控件绘制辅助等内部工具
├─ benchmarks/                         # aurora_benchmarks：绘制/布局/事件/文本/主题/局部重绘
├─ examples/
│  ├─ hello/                           # 最小窗口 + 自绘示例（多态入口，头文件方式）
│  ├─ gallery/                         # 控件画廊 + 离线截图模式
│  └─ module_demo/                     # `import aurora;` module 消费者示例
├─ tests/
│  ├─ aurora_test.hpp                  # CTest 轻量框架
│  └─ module/                          # module smoke（只 import aurora）
├─ docs/                               # 架构、快速上手、控件约定、审查记录、性能与模块化、GCC16.2 工具链
└─ scripts/                            # build.ps1 / test.ps1 / screenshot.ps1 / bench.ps1 / capture-window.ps1
```

编译产物在 `build/<preset>/{bin,lib}`（已被 `.gitignore` 忽略）。

## C++23 特性

| 特性 | 状态 | 使用位置 / 说明 |
|---|---|---|
| `std::expected` / `Result<T>` | ✅ 已使用 | `core/error.hpp`；`Image::loadFromFile`、`saveScreenshot`、剪贴板等可恢复错误 |
| `std::format` | ✅ 已使用 | 错误消息、`Widget::debugString()`、字符串拼接 |
| `std::generator` | ❌ 未采用 | 遍历曾用协程 generator，性能/编译实测后改为模板 `Widget::forEachPreorder`（无协程帧分配；Tab 焦点遍历 7.6→0.9 µs） |
| `std::move_only_function` | ✅ 已使用 | `Signal::connect` 的槽类型（支持 move-only 捕获） |
| deducing this | ✅ 已使用 | `Widget::self(this auto&&)`，在泛型辅助中保持 const / 值类别 |
| `std::ranges` | ✅ 已使用 | 焦点链查找等遍历（`std::ranges::find`） |
| concepts | ✅ 已使用 | `WidgetT`、`emplaceChild` / `setLayout` 的派生类约束 |
| `std::span` / `std::string_view` / `std::optional` | ✅ 已使用 | `children()`、`windows()`、零拷贝字符串参数、可选颜色等 |
| `[[nodiscard]]` / `constexpr` 几何 | ✅ 已使用 | 全库静态检查；`Point/Size/Rect/Insets` 为 `constexpr` 值类型 |
| `std::flat_map` | ❌ 未采用 | 评估后认为主题/测量缓存收益不足，未列入实现（设计文档已同步） |
| `std::print` / `std::println` | ❌ 禁用 | 源码构建的 MinGW GCC 16.2 仍缺少 `std::__open_terminal` 链接符号；统一使用 `std::format` + `std::fprintf` / `std::cout` |
| C++ modules | ✅ 公共 API 使用 | `import aurora;`（module facade）；Win32 实现受 GCC/MinGW 限制保留传统 TU，详见 [docs/06](docs/06-GCC16.2-工具链.md) |

其他约定：`CMAKE_CXX_EXTENSIONS OFF`，严格 `-std=c++23`；公共 module 不导出 std（见工具链限制），消费者按需包含标准头。

## 与 Qt / MFC 对比

| 维度 | Qt | MFC | Aurora UI |
|---|---|---|---|
| 对象模型 | QObject 元对象 + moc | `CWnd` 派生 + 消息映射 | 纯 C++ 类，无 moc / 无反射；信号槽用模板 |
| 控件 | 自绘 + 原生混合 | 原生封装为主 | **全部自绘**（统一的主题 / DPI / 暗色表现） |
| 布局 | QLayout + QSizePolicy | 手写 `OnSize` | `Constraints` + `Layout` 两阶段（measure / arrange），`stretch` + `alignment`，不做完整 QSizePolicy |
| 事件 | 虚函数 + 事件过滤器 + 冒泡 | 消息映射 + 子类化 | Win32 消息 → 类型化事件 → **命中目标 + 父链冒泡**；无事件过滤器 |
| 顶层窗口 | `QWidget`(top-level) | `CFrameWnd` | `Window`（HWND 包装）与 `Widget`（纯逻辑）分离 |
| 渲染 | 多后端（Raster/OpenGL/Direct3D） | GDI | GDI+ 双缓冲；后续视需要再加后端 |
| 资源 | `.qrc` / moc | `.rc` | 代码即资源；主题为值类型；图片按需加载 |
| 依赖 | 较大 | 系统组件 | 仅 Win32 + GDI+；静态库 |

## 设计约定

实现者与使用者都建议遵守（细节见 [docs/01-架构与设计.md](docs/01-架构与设计.md)）：

- **分层依赖严格向下**：`widgets → layout → core → platform`；Win32/GDI+ 只出现在 `src/app/`、`src/paint/`、`src/detail/`。
- **公共头不包含 `<windows.h>`**；需要原生句柄处使用 `void*`（如 `Window::nativeHandle()`）。
- **坐标与尺寸一律 DIP（`float`）**；Win32 物理像素只在平台层边界转换。
- **字符串一律 UTF-8**（`std::string`）；内部需要 UTF-16 时才经 `utf8ToWide` / `wideToUtf8`。
- **所有权清晰**：Widget 树用 `std::unique_ptr` 父子所有权；`Widget/Window/Application/Timer` 不可拷贝或不可移动，`Signal` 仅可移动；不用裸 `new/delete`。
- **错误策略**：可恢复错误返回 `Result<T>` / `Status`；构造期致命错误抛 `std::runtime_error`；参数错误抛 `std::invalid_argument` / `std::logic_error`。
- **零警告**：`-Wall -Wextra -Wshadow -Wnon-virtual-dtor -Wno-unused-parameter -Werror`（`AURORA_WARNINGS_AS_ERRORS=ON` 默认开启）。
- **主题化**：颜色、圆角、控件高、间距一律来自 `Theme`，不硬编码；控件状态（hover/focus/disabled）统一从 `detail/control_style.hpp` 取视觉状态。
- **生命周期**：`Application` 最先构造、最后析构；`Window` 及其 Widget 树必须先于 `Application` 销毁（GDI+ 在 Application 析构时关闭）。

## 已知限制

- **延迟销毁**：不支持在控件自身的信号/事件回调中同步销毁该控件或其祖先（会 UAF）。请用
  `Application::post()` 把 UI 重建推迟到当前事件派发结束之后；库内 ComboBox/MenuBar 弹窗已用延迟关闭规避。
- **`heightForWidth` 覆盖有限**：竖向 `BoxLayout` 在 arrange 阶段会按最终宽度修正 wrap Label 的高度；
  `GridLayout` / `FlowLayout` 仍按单行 `sizeHint` 测量，长文本换行建议显式 `setFixedSize` 或放入竖向 Box。
- **`ScrollView` 尺寸**：未显式设置 stretch/尺寸时，其 `sizeHint` 等于内容完整尺寸（放进 Box 可能撑大父窗口）；
  实际使用请 `setLayoutStretch(1)` 或 `setFixedSize`。
- **窗口坐标语义**：`MouseEvent/WheelEvent::globalPosition()` 当前是窗口内容区 DIP 坐标，`ContextMenuEvent` 是屏幕物理像素，统一语义留待 0.2。
- **IME / 复杂文本**：无输入法候选窗接入、无 BiDi / 字形簇级光标；`TextBox` 编辑按 UTF-16 码元并跳过代理对，但未做复杂文本整形。
- **可访问性**：未实现 UIA / MSAA，无高对比度主题。
- **渲染后端**：仅 GDI+（CPU 光栅）；无 Direct2D / DirectWrite，无硬件加速动画与合成器。全窗绘制成本主要由 GDI+ 文本/AA 填充决定（基准见 [docs/05](docs/05-性能与模块化.md)），进一步优化需要字形/控件光栅缓存或新后端。
- **其他非目标**：原生控件嵌入、多线程 UI、跨平台、可视化设计器、资源编译器、字符串国际化（预留位置，不实现）。
- **工程化**：仓库未提供 `install` / `find_package` 导出，集成方式是 `add_subdirectory`；无 CI 配置。
- **日志**：暂无统一日志设施；需要时用 `std::format` + `std::fprintf` / `OutputDebugStringW`。
- **编译器/模块限制**：Win32 实现 TU 不能同时 `import std;` 与 `<windows.h>`（GCC 16.2 MinGW 上游限制）；因此实现保持传统 TU，公共 API 通过 module facade 导出。Win32-aware 消费者同样应使用公共头文件或拆分 TU。详见 [docs/06](docs/06-GCC16.2-工具链.md)。
- **编译器**：MinGW-w64 GCC 16.2（源码构建）；CMake 需要 4.2+ 与 Ninja。`import aurora;` 的消费 TU 不要包含 `<windows.h>`。

## Roadmap

| 里程碑 | 内容 | 状态 |
|---|---|---|
| M1 | 核心框架：Application / Window / Widget 树 / 事件 / 布局接口 / Painter / Theme / DPI / 截图 / Timer / 剪贴板 / 信号槽 | ✅ |
| M2 | 基础控件（Label/Button/CheckBox/RadioButton/ProgressBar/Slider/GroupBox/Separator/Spacer/StatusBar）+ Box/Grid/Flow 布局 | ✅ |
| M3 | 文本与滚动控件（TextBox/ListBox/ScrollBar/ScrollView/ComboBox） | ✅ |
| M4 | 复杂控件（TabView/MenuBar/Dialog/MessageDialog）+ `gallery` + `--screenshot` 视觉审查 | ✅ |
| M5 | 测试套件（120 用例 / 1300 checks，含控件交互、高 DPI 像素回归、局部渲染一致性、gallery 冒烟）、完整文档、R1 审查修复 | ✅ |
| M6 | 性能基准与优化、公共 C++ modules（`import aurora;`）、GCC 16.2 源码工具链 | ✅ |
| 后续 | IME、可访问性、高对比度、Direct2D/DirectWrite 后端、文本/控件光栅缓存、延迟销毁机制、图表等高级控件、安装包与 CMake 导出 | ⏳ |

## 文档

| 文档 | 内容 |
|---|---|
| [docs/01-架构与设计.md](docs/01-架构与设计.md) | 目标与非目标、分层、对象模型、事件/布局/绘制/主题/DPI 设计、C++23 特性清单（**实现的事实来源**） |
| [docs/02-快速上手.md](docs/02-快速上手.md) | 从环境到运行：Widget 树、布局、自绘、事件、信号槽、主题、DPI、截图、测试、排错 |
| [docs/03-控件与实现约定.md](docs/03-控件与实现约定.md) | 控件 API 契约、实现约定、逐控件验收标准、已知限制 |
| [docs/04-审查与修正记录.md](docs/04-审查与修正记录.md) | 设计/实现/审查/修正循环记录，包括 R1 独立审查与回归验证 |
| [docs/05-性能与模块化.md](docs/05-性能与模块化.md) | 基准方法、热点分解、优化前后数据、模块迁移、依赖方向与模块消费 gate |
| [docs/06-GCC16.2-工具链.md](docs/06-GCC16.2-工具链.md) | GCC 16.2 源码构建/安装到 `D:\Tools\gcc`、模块验证、MinGW `windows.h` 限制与复现命令 |

## 脚本

| 脚本 | 用途 |
|---|---|
| [`scripts/build.ps1`](scripts/build.ps1) | 配置 + 构建指定 preset；`-Clean` 先删除 `build/<preset>`；失败返回非零退出码 |
| [`scripts/test.ps1`](scripts/test.ps1) | 构建（可 `-NoBuild` 跳过）后运行 `ctest --preset <preset> --output-on-failure`；支持 `-TestFilter` |
| [`scripts/screenshot.ps1`](scripts/screenshot.ps1) | 调用 `gallery --screenshot <dir>` 输出离线截图；默认输出到 `docs/screenshots/`，支持 `-Preset` / `-OutDir` / `-FailIfMissing` |
| [`scripts/bench.ps1`](scripts/bench.ps1) | 构建并运行 `aurora_benchmarks`；默认 release，支持 `-Preset debug/release` / `-NoBuild` |
| [`scripts/capture-window.ps1`](scripts/capture-window.ps1) | 开发期内用 `PrintWindow` 抓取 `hello.exe` 窗口的辅助脚本 |

脚本均用 Windows PowerShell 5.1 / PowerShell 7 兼容语法编写，自动定位项目根，无硬编码绝对路径。截图模式：`gallery --screenshot <dir>` 在目录下生成 `gallery-light.png`、`gallery-light@1.5x.png`、`gallery-dark.png`、`gallery-dark@1.5x.png`，以及与交互态/对话框相关的 `gallery-light-hover.png`、`gallery-light-focus.png`、`gallery-dark-hover.png`、`gallery-dialog.png`；脚本会校验目录内确实产生了 PNG。

## 贡献

1. **先读文档**：实现以 [docs/01-架构与设计.md](docs/01-架构与设计.md) 为事实来源；控件 API 以 [docs/03-控件与实现约定.md](docs/03-控件与实现约定.md) 为契约。发现必须偏离时先改文档再改代码。
2. **遵守约定**：公共头不引入 `<windows.h>`、坐标用 DIP、字符串用 UTF-8、所有权用 `unique_ptr`、不裸 `new/delete`。
3. **零警告**：提交前确保 `-Werror` 下编译通过；开发期可只编译单个 TU，避免打断并行开发：
   ```powershell
   g++ -std=c++23 -Wall -Wextra -Wshadow -Wnon-virtual-dtor -Werror -Wno-unused-parameter `
       -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN `
       -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 `
       -Iinclude -Isrc -c src/widgets/label.cpp -o label.o
   ```
4. **验证**：`cmake --build --preset debug` + `ctest --preset debug` 全绿；新控件/示例需可运行、可截图。
5. **不要修改** 共享构建文件与基础头（`CMakeLists.txt`、`include/aurora/widgets/widget.hpp` 等）除非任务明确授权；新 `.cpp` 会被 CMake 的 GLOB 自动收集。
6. 修 bug 请附最小复现；视觉问题附 light/dark + DPI 缩放截图。

## License

[MIT](LICENSE) © 2026 Aurora UI contributors




