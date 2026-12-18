# Aurora UI

> 自研 Windows 桌面 UI 库 · **C++23** · **C++ modules** · **Win32 + GDI+** · 静态库 · **MIT**

Aurora UI 是一个从零实现的 Windows 桌面 UI 库，形态上接近 **Qt**（Widget 树、布局、信号槽、主题、DPI）与 **MFC**（Win32 消息驱动），常用控件自绘，不依赖 Qt / MFC / .NET。文本编辑使用 Windows 系统 ICU、DirectWrite 与 Direct2D。

- **C++23 模块**。应用可用 `import aurora;`，也可按需链接 core、models、ui、network、data、media、com、webview。编写自定义控件可以直接继承 `Widget` 并注册到应用自己的 `UiRegistry`。
- **MSVC 19.51 + Ninja + import std**：真实 module 接口/实现单元与标准库模块；`/std:c++latest`、`/W4 /WX`。另外提供 `compile-commands` preset（clang-cl）生成 `compile_commands.json` 供编辑器智能提示。
- **性能可测量**：内置 `aurora_benchmarks`（构造/布局/绘制/事件/文本/主题/局部重绘）；GDI+ 双缓冲、脏矩形 blit、文本测量/圆角路径/StringFormat 缓存。详见 [docs/05-性能与模块化.md](docs/05-性能与模块化.md)。
- **Win32 + GDI+**：窗口、消息、DPI、DWM 暗色标题栏走 Win32；绘制走 GDI+（抗锯齿、圆角、渐变、PNG 编解码）。公共头文件**不包含** `<windows.h>`。
- **DIP 坐标系**：所有公共几何 API 使用 DIP（1/96 英寸，`float`）；启动即设置 per-monitor DPI awareness v2，窗口跨显示器自动响应 `WM_DPICHANGED`。
- **可验证**：窗口可离屏渲染为 PNG；支持程序化注入鼠标/键盘事件；测试跑 CTest。

> **当前版本 `v0.8.0`（本地候选）**。用[工具包快速创建应用](templates/README.md)，在[设计器中调整表单](templates/settings/README.md)，再用 `aurora.ps1 publish` 生成便携 ZIP。P25 至 P36 均为 0.8.0，请核对提交和 SHA-256，在空目录重编 C++ 应用及插件。参见[P35 设备管理应用开发实战](docs/102-P35-设备管理应用开发实战.md)、[完整工程模板](templates/device_manager/README.md)、[P34 控件开发](docs/97-P34-自定义控件与组合控件开发指南.md)、[控件库集成与预览](docs/98-P34-控件库集成与预览指南.md)、[P33 表单与数据绑定指南](docs/93-P33-表单设计与数据绑定指南.md)、[控件能力矩阵](docs/92-P33-控件属性事件与绑定能力矩阵.md)、[设计器操作指南](docs/89-P32-可视化设计器操作指南.md)、[P32 验收报告](docs/90-P32-验收报告.md)、[设备管理器示例](docs/67-P20-数据与应用架构.md#p30-设备告警与共享请求)、[兼容策略](docs/55-API稳定性与兼容策略.md)和[支持矩阵](docs/56-P17-支持矩阵.md)。

[P39 共享选择与安全提交](docs/113-P39-共享选择与安全提交.md)介绍树表联动、隐藏目标、修订检查、外部模型自检和异步结果处理。

[P38 业务控件与批量选择](docs/111-P38-业务控件与批量选择指南.md)介绍搜索同名选项、数值粘贴校验、树分组勾选、列筛选与阈值编辑。详见[P38 本机验收报告](docs/112-P38-验收报告.md)。

[P37 强类型字段与批量阈值](docs/109-P37-强类型字段与批量阈值.md)介绍可空值、枚举、跨字段校验和按设备保存告警阈值。详见[P37 本机验收报告](docs/110-P37-验收报告.md)。

[P36 设计器工程与交付指南](docs/107-P36-设计器工程与交付指南.md)介绍如何创建工程、批量编辑控件、管理表单与图片、构建和发布。详见[P36 本机验收报告](docs/108-P36-验收报告.md)。后续规划见 [P36–P45 桌面应用开发路线图](docs/106-P36-P45-桌面应用开发路线图.md)。

前序设计见 [P20–P24 路线](docs/66-P20-P24-实施路线.md)与 [P20 数据、绑定和命令](docs/67-P20-数据与应用架构.md)、[P21 桌面控件与工作区](docs/68-P21-桌面控件与工作区.md)、[P22 文本与国际化](docs/69-P22-文本与国际化.md)、[P23 设计与工具](docs/70-P23-设计器与开发工具.md)、[P24 渲染与实测](docs/71-P24-渲染与性能.md)。

## 目录

- [截图](#截图)
- [作为库使用](#作为库使用)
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

Aurora Notes 便签看板（`sticky_notes.exe --screenshot` 离屏渲染）：

![Aurora Notes](docs/screenshots/aurora-notes.png)

## 作为库使用

Aurora 的发布形态是**静态库 + CMake package**。0.8.x 的 C++ 兼容承诺以源码为准。共享 DLL 仍为实验功能。

```cmake
cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(MyApp LANGUAGES CXX)
set(CMAKE_CXX_MODULE_STD ON)

find_package(Aurora CONFIG REQUIRED COMPONENTS core ui)
add_executable(myapp main.cpp)
target_link_libraries(myapp PRIVATE Aurora::core Aurora::ui)
```

```cpp
import aurora.core;
import aurora.ui;

int main() {
    aurora::Application app("MyApp");
    aurora::Window window({.title = "MyApp", .size = {640.0f, 480.0f}});
    auto& label = window.content().emplaceChild<aurora::Label>("Hello Aurora");
    label.setGeometry({20, 20, 200, 32});
    window.show();
    return app.run();
}
```

- 完整 facade：`find_package(Aurora COMPONENTS aurora)` + `Aurora::aurora` + `import aurora;`
- 组件：`Aurora::core` / `Aurora::ui` / `Aurora::network` / `Aurora::data` / `Aurora::media` / `Aurora::com` / `Aurora::webview`
- 稳定 C ABI：`Aurora::aurora_abi` + `import aurora.abi;`
- 消费示例见 `tests/consumer_minimal`、`consumer_components`、`consumer_abi`、`consumer_upgrade`、`consumer_webview`。
- `import aurora;` 聚合八个 C++ 模块。只需基础 UI 时可按上例选择 core 和 ui。单独的 `aurora.abi` 提供稳定 C ABI v2。WebView2 SDK 只用于构建启用浏览器的库，使用控件需把包内 Loader 复制到应用目录并安装 Runtime，详见 [安装说明](docs/07-ABI与发布.md)。
- 支持矩阵与稳定性等级见 [docs/56](docs/56-P17-支持矩阵.md)、[docs/55](docs/55-API稳定性与兼容策略.md)

## 性能与模块化

- **基准可复现**：`aurora_benchmarks` 覆盖构造/布局/绘制/事件/文本测量/主题切换/局部重绘；详见 [docs/05-性能与模块化.md](docs/05-性能与模块化.md)。
- **Release 关键数字**（MSVC 19.51 x64；1180×820 DIP 场景，约 90 控件）：鼠标事件 ~0.3 µs、Tab 焦点链 ~0.3 µs、重复文本测量 ~0.2 µs、场景构造 ~27.9 µs；全窗绘制 ~3.3 ms，主要成本仍是 GDI+ 软件光栅（500 次 DrawString ≈ 11 ms）。
- **已优化路径**：GDI+ 画刷/画笔/StringFormat/圆角路径/文本测量缓存、backbuffer `Graphics` 复用、只 blit 脏矩形、`renderInto(Image&, dirty)` 局部渲染、无协程的 `forEachPreorder`、布局 dirty 标记、hover 命中复用、DWM 暗色标题状态缓存。
- **模块化**：`aurora.ixx` 只作为聚合入口，按 `core → events → i18n → system → animation → paint → theme → layout → widget → controls → model_view → app → dialog` 分层为 13 个 module partitions；`aurora_module_layers` CTest 校验聚合入口、partition 依赖与 implementation unit 结构，`aurora_module_smoke` 纯 `import aurora;` 冒烟。工具链/模块说明见 [docs/06-MSVC-工具链.md](docs/06-MSVC-工具链.md)。

## 功能状态

| 模块 | 状态 | 说明 |
|---|---|---|
| Application / Window / Widget 树 | ✅ 已实现 | 单实例 Application、消息循环、顶层 `Window`（HWND 封装）、`Widget` 父子所有权树、默认根 `Panel` 内容区 |
| 事件系统 | ✅ 已实现 | 命中测试 → 目标事件 → 父链**冒泡**；焦点（`FocusPolicy`）、悬停、鼠标捕获；`Mouse/Wheel/Key/TextInput/Composition/Paint/Resize/Focus/Close/ContextMenu` 事件；IME 组合文本内联显示 |
| 布局 | ✅ 已实现 | `Constraints` + `Layout` 两阶段接口；`BoxLayout` / `GridLayout` / `FlowLayout`；`layoutStretch` / `layoutAlignment` / 边距 / `invalidateLayout` |
| 绘制 | ✅ 已实现 | GDI+ 双缓冲 + `Painter`；文本布局/度量/字体回退走 DirectWrite；`WindowOptions::direct2d_text` 可选 Direct2D 批处理后端（形状/渐变/Path/图像/文本，WIC frame 一次合成，默认 GDI+ 快速路径）；`Path` / `Font` / `Image` |
| 主题/样式 | ✅ 已实现（基础） | `Theme` 亮/暗/高对比度；`StyleSheet` 强类型 class/state 选择器、资源文本 parser、全局/局部覆盖；Button/Label/Panel/TextBox/ListBox/CheckBox/ComboBox/TableView/TreeView/ScrollView/TabView/GroupBox/StatusBar/ProgressBar/Slider 已接入 |
| 动画 | ✅ 已实现（基础） | `Animation` + 4 种 easing + `advance()`；全局事件循环驱动、AnimationGroup、Widget 几何过渡、Window 透明度/淡入淡出已接入；合成器待补 |
| DPI | ✅ 已实现 | per-monitor v2、`Window::dpi()/scale()`、`WM_DPICHANGED` 重排；公共 API 全 DIP |
| 离屏渲染 / 截图 | ✅ 已实现 | `Window::renderToImage(scale)` / `saveScreenshot(path, scale)`，窗口不可见时同样可用 |
| Timer / 剪贴板 | ✅ 已实现 | 绑定消息循环的 `Timer`；UTF-8 文本剪贴板 `clipboardText()` / `setClipboardText()` |
| 信号槽 / 错误处理 | ✅ 已实现 | 无 moc 的 `Signal<...>`（槽为 `std::move_only_function`）；`Connection` 可丢弃句柄 + `ScopedConnection` RAII；`Result<T>` / `Status`（`std::expected`） |
| 基础控件（B 组） | ✅ 已实现 | `Label` / `Button` / `CheckBox` / `RadioButton` / `ProgressBar` / `Slider` / `GroupBox` / `Separator` / `Spacer` / `StatusBar` |
| 文本与滚动控件（C 组） | ✅ 已实现 | `ScrollBar` / `TextBox` / `TextArea` / `ListBox` / `ScrollView` / `ComboBox`；`TextArea` 支持多行编辑、滚动、inline IME、Undo/Redo、字形簇导航；新增 `RichTextLabel`/`RichTextEditor` 富文本展示与基础编辑、`TextArea` 基础 RTL 方向 |
| 模型/视图与树表 | ✅ 已实现 | 抽象 `TableModel` + `FilteredTableModel` + `TableView`（选择/键盘/滚轮/双击激活/双击内联编辑/表头排序/过滤代理）；自持有 `TreeNode` + `TreeView`（展开/折叠/键盘导航/双击重命名/拖拽节点重挂载） |
| 复杂控件（D 组） | ✅ 已实现 | `TabView` / `MenuBar` / `ToolBar` / `Ribbon` / `DatePicker` / `Dialog` / `MessageDialog` / `FileDialog`（见 [docs/03](docs/03-控件与实现约定.md) 契约） |
| 无障碍 | ✅ 已实现（UIA 客户端测试） | 顶层窗口 UIA provider + 控件级 fragment 树（Name/ControlType/Bounds/Enabled/Focus、父子/兄弟导航、SetFocus）；Button/CheckBox/RadioButton/TextBox 的 Invoke/Toggle/Value Pattern，ComboBox 的 ExpandCollapse Pattern，ListBox 的 Selection/SelectionItem Pattern，TextBox/TextArea 的 TextPattern，TableView/TreeView 的 Selection Pattern、TableView 的 Table/Grid Pattern，TreeItem 的 ExpandCollapse/SelectionItem 和复选树的 Toggle，ScrollView 的 Scroll Pattern；`WM_GETOBJECT` 暴露完整 fragment 树；焦点/名称变更事件；高对比度主题 |
| 安装 / 分发 | ✅ 已实现 | `cmake --install`、`find_package(Aurora CONFIG COMPONENTS ...)`、`Aurora::aurora`、组件 targets、`Aurora::aurora_abi`；CPack ZIP `aurora-ui-0.8.0-win64.zip`；静态库优先，DLL/ABI 策略见 [docs/07](docs/07-ABI与发布.md) 与 [docs/55](docs/55-API稳定性与兼容策略.md) |
| 模块化构建 | ✅ 已实现 | 八个独立 C++ 组件、聚合入口 `aurora` 和单独的 `aurora.abi`。组件具有独立 CMake 目标，私有实现分区不随包安装 |
| `gallery` 示例 + 截图模式 | ✅ 已实现 | `gallery.exe`：可交互控件画廊；`gallery --screenshot <dir>` 离屏输出 light/dark、1x/1.5x、hover/focus 与对话框 PNG（无需可见窗口） |
| Aurora Notes 看板示例 | ✅ 已实现 | `sticky_notes.exe`：三列看板、卡片拖放/滚动、选中编辑、增删/移动、`%APPDATA%/AuroraNotes/board.dat` 本地持久化；`--screenshot <path>` 离屏截图 |
| i18n | ✅ 已实现（基础） | `aurora.core:i18n` partition：`Translator`/`tr()`、key=value catalog、文件加载、缺失 key 回退、Window/TabView/Label/Button/TextBox retranslate |
| Settings | ✅ 已实现（基础） | INI 持久化：string/int/bool、reload/remove/sync、窗口几何与主题保存/恢复 |
| COM | ✅ 已实现（基础） | `ComApartment` RAII 封装 |
| 插件边界 | ✅ 已实现（基础） | `Plugin` LoadLibrary/GetProcAddress 封装、move-only 生命周期、`aurora_plugin_init` ABI 校验 |
| 打印预览 | ✅ 已实现（多页） | `PrintPreviewDialog` + `ImageView`、上一页/下一页、`printRequested` |
| 无障碍工具 | ✅ 已实现（基础） | `uia_audit.exe`：UIA Pattern 审计；`--interactive` 供 Narrator/NVDA 遍历 |
| 测试套件 | ✅ 已建立 | 自研框架 + **主测试与独立进程回归**；module smoke、module 结构门禁、stress、fuzz smoke、memory smoke；高 DPI 像素回归、局部渲染一致性、gallery 截图冒烟 |
| 性能基准 | ✅ 已建立 | `aurora_benchmarks`：绘制/布局/事件/文本/主题/局部重绘；Release 下事件 ~0.4 µs、场景构造 ~28.5 µs；数据与优化记录见 [docs/05](docs/05-性能与模块化.md) |
| 日志设施 | ❌ 未提供 | 暂无专用 Log API（roadmap）；错误优先通过 `Result` 返回 |

> [P20 至 P24 本地验收](docs/72-P20-P24-本地验收报告.md)保留上一阶段的 Debug、Release、安装包和待验收项。[P19 验收报告](docs/64-P19-验收报告.md)保留原有基线。运行 `scripts/library-gate.ps1` 后可在 `build/msvc-release/unit-results.log` 和 `ctest-results.xml` 查看当次结果。

## 环境要求

| 项目 | 要求 | 说明 |
|---|---|---|
| 操作系统 | **Windows 11 x64 主目标 / Windows 10 22H2 x64 代码级支持，实机矩阵待验收** | 使用 per-monitor DPI v2、DWM 暗色标题栏；Windows 7/8 未支持 |
| 编译器 | **MSVC 19.40+**（实测 19.51.36252 / Visual Studio 18 Professional） | Ninja + `import std`；CMake 配置阶段检查 MSVC |
| CMake | **>= 4.2**（实测 4.3.2） | `FILE_SET CXX_MODULES`、`CXX_MODULE_STD` 与 CMake Presets v6 |
| 生成器 | **Ninja** | 单配置；`cmake/msvc-toolchain.cmake` 自动定位 MSVC/SDK，无需 Developer Prompt |
| 工具链 | Visual Studio C++ workload + Windows 10/11 SDK | `cmake/msvc-toolchain.cmake` 自动发现；`import std` 由 CMake 构建 `std`/`std.compat` BMI |
| 可选（IntelliSense） | clang-cl 22+ | `compile-commands` preset 生成 compile_commands.json；不参与实际构建 |
| PowerShell | Windows PowerShell 5.1 或 PowerShell 7+ | `scripts/*.ps1` 同时兼容两者 |

运行时依赖仅为系统自带的 Win32 / GDI+ / DWM 等 DLL（`gdiplus`、`user32`、`gdi32`、`ole32`、`dwmapi`、`imm32` 等，由 CMake 自动链接），静态库本身无第三方依赖。

## 快速开始

在项目根目录（`README.md` 所在目录）打开 PowerShell：

```powershell
# 1. 配置 MSVC + Ninja（import std，Debug）
cmake --preset msvc

# 2. 构建
cmake --build --preset msvc

# 3. 运行 hello 示例（GUI 窗口）
.\build\msvc\bin\hello.exe

# 4. 运行 gallery 控件画廊（交互式）
.\build\msvc\bin\gallery.exe

# 5. 运行 Aurora Notes 便签看板（交互式；支持看板拖放和本地持久化）
.\build\msvc\bin\sticky_notes.exe

# 6. 生成 gallery 离线截图（离屏渲染，无需可见窗口；输出到 docs/screenshots）
.\build\msvc\bin\gallery.exe --screenshot docs\screenshots

# 7. 生成 Aurora Notes 离线截图
.\build\msvc\bin\sticky_notes.exe --screenshot build\sticky-shots

# 8. 运行测试（主测试 + module smoke + module gate + Aurora Notes smoke）
ctest --preset msvc

# 9. Release 构建与性能基准
cmake --preset msvc-release
cmake --build --preset msvc-release
.\build\msvc-release\bin\aurora_benchmarks.exe

# 8. IntelliSense：生成 compile_commands.json（不构建；供 clangd/编辑器使用）
cmake --preset compile-commands
# 输出：build/compile-commands/compile_commands.json（.clangd 已指向该目录）
```

产物目录：

```
build/msvc/                 # Debug 构建
build/msvc-release/         # Release 构建
build/compile-commands/     # 仅 compile_commands.json（clang-cl 工具链，不参与实际构建）
```

`bin/` 与 `lib/` 在 `build/<msvc-preset>/` 下。常用开关：

```powershell
cmake --preset msvc -DAURORA_BUILD_EXAMPLES=OFF      # 不构建示例
cmake --preset msvc -DAURORA_BUILD_TESTS=OFF         # 不构建测试
cmake --preset msvc -DAURORA_BUILD_BENCHMARKS=OFF    # 不构建性能基准
cmake --preset msvc -DAURORA_WARNINGS_AS_ERRORS=OFF  # 临时关闭 /WX（默认 ON）
```

### 两套预设的职责

| Preset | 编译器/生成器 | 作用 |
|---|---|---|
| `msvc` / `msvc-release` | MSVC + Ninja | **真实构建**：`import std`、module implementation units、测试/示例/benchmark |
| `compile-commands` | clang-cl + Ninja（仅 configure） | **智能提示**：生成 `build/compile-commands/compile_commands.json`，`.clangd` 已配置 |

`compile-commands` preset 使用 clang-cl 只为给 clangd 提供编译参数；它不参与库的构建。
MSVC 的 std/aurora BMI 是 MSVC 私有格式，clangd 对 module 语义的解析能力取决于其版本；
实际构建、链接与测试始终以 `msvc` preset 为准。

### 模块化引入

公共 API 是一个真正的 C++ module，标准库也使用 `import std`：

```cpp
#include <windows.h>   // 需要 Win32 类型的入口 TU 照常包含系统头

import std;            // 标准库模块
import aurora;         // 聚合入口：重新导出全部 layer partitions

int main() {
    aurora::Application application;
    aurora::Window window;
    window.setContent(std::make_unique<aurora::Panel>());
    window.show();
    return application.run();
}
```

说明：

- `src/aurora.ixx` 提供聚合入口。`aurora.ui` 重导出 `aurora.models`。只处理模型可链接 `Aurora::models`。参见 [无界面示例](tests/consumer_models/main.cpp) 和 [自定义控件示例](tests/consumer_extensions/main.cpp)。
- MSVC 允许 `#include <windows.h>` 与 `import std;` / `import aurora;` 出现在同一 TU；
  示例/测试都采用这种写法。
- 构建系统使用 Ninja + MSVC，因为 CMake 的 Visual Studio 生成器不支持 `CXX_MODULE_STD`；
  IntelliSense 走单独的 `compile-commands` preset。

### 用脚本（等价封装）

```powershell
.\scripts\build.ps1                          # 配置 + 构建 msvc
.\scripts\build.ps1 -Preset msvc-release -Clean # 清掉 build/msvc-release 后重新构建
.\scripts\test.ps1                           # 构建 + ctest --preset msvc
.\scripts\test.ps1 -NoBuild -TestFilter aurora
.\scripts\screenshot.ps1                     # gallery --screenshot 输出到 docs/screenshots/
.\scripts\bench.ps1 -Preset msvc-release     # 构建并运行性能基准
```

若提示脚本被禁止运行，可绕过执行策略：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1
```

### 后台运行测试

CTest、`aurora_tests.exe`、事件循环和压力测试、性能基准、设计器自动化与 UIA 审计默认在后台运行。
普通应用和手动启动的设计器仍正常显示。测试入口只设置本进程及子进程的 `AURORA_TEST_WINDOW_MODE`，无需修改系统环境变量。

- 压力测试和文本点击基准使用隐藏窗口。需要真实绘制、弹窗或模态循环的测试保留原生窗口，使用 DWM 隐藏，同时禁止置顶、激活和任务栏按钮。若 DWM 无法隐藏窗口，窗口仍会在底层显示。
- 模拟输入保留控件焦点与拖动逻辑，不申请系统键盘焦点和鼠标捕获。后台 UIA 遍历检查当前窗口的控件焦点。检查桌面焦点时可用交互模式，读屏器人工检查仍用 `uia_audit.exe --interactive`。
- 需要看窗口时可单次运行以下命令。`cmake -E env` 只改变这次命令的环境。已经编译好的旧版 SDK 和外部程序不识别此选项。

```powershell
cmake -E env AURORA_TEST_WINDOW_MODE=interactive ctest --preset msvc -R "^aurora_events_modal$"
```

### 在自己的项目中使用

已有交付物时，按[独立工具包说明](templates/README.md)解压同批次的 `aurora-ui-0.8.0-win64.zip` 和 `aurora-tools-0.8.0-win64.zip`。工具包包含最小窗口、监控、设置与共享控件源码。旧项目迁移时，先阅读[版本选择与回退](docs/07-ABI与发布.md)。

安装后通过 `find_package(Aurora CONFIG)` 使用（推荐）：

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
cmake --install build/msvc-release --prefix dist
```

```cmake
cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(MyApp LANGUAGES CXX)

set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora CONFIG REQUIRED)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE Aurora::aurora)
```

也可以继续用 `add_subdirectory` 集成：

```cmake
set(AURORA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(AURORA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/aurora-ui aurora-build)
target_link_libraries(my_app PRIVATE Aurora::aurora)
```

消费 TU 直接 `import std; import aurora;`（并在需要时包含 `<windows.h>`）。安装/ABI
约束见 [docs/07-ABI与发布.md](docs/07-ABI与发布.md)。

## 最小示例

用 `Application` + `Window` + 自定义 `Widget::paintEvent` 画一个窗口（参照 [`examples/hello/main.cpp`](examples/hello/main.cpp)）：

```cpp
// main.cpp — MSVC /ENTRY:wWinMainCRTStartup
#include <windows.h>

#include <memory>

import aurora;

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
        aurora::Window window(aurora::WindowOptions{.title = "Aurora Demo", .size = {720.0f, 480.0f}});
        window.setContent(std::make_unique<HelloContent>());
        window.show();
        return application.run();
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

完整示例见 [`examples/module_demo/main.cpp`](examples/module_demo/main.cpp)；module smoke 见 [`tests/module/main.cpp`](tests/module/main.cpp)。MSVC 支持 `#include <windows.h>` 与 `import aurora;` 同 TU 使用，示例/测试均采用此方式。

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
aurora::Status status = window.saveScreenshot("shot.png", 1.5f);
if (!status) {
    std::fprintf(stderr, "screenshot failed: %s\n", status.error().toString().c_str());
    return 1;
}
```

`scale_override <= 0` 时使用窗口当前 DPI scale。

## 目录结构

```
aurora-ui/
├─ CMakeLists.txt / CMakePresets.json
├─ cmake/AuroraHelpers.cmake           # 警告/示例/测试辅助函数
├─ cmake/msvc-toolchain.cmake          # 自动发现 MSVC/SDK，Ninja 构建
├─ .clangd                             # compile_commands -> build/compile-commands
├─ src/
│  ├─ aurora.ixx                       # 聚合入口，重导出主模块
│  ├─ core.ixx events.ixx system.ixx   # 基础 value/event/timer/clipboard partitions
│  ├─ paint.ixx theme.ixx layout.ixx   # 绘制、主题、布局 partitions
│  ├─ widget.ixx controls.ixx          # Widget 基类与标准控件 partitions
│  ├─ models.ixx model_view.ixx        # 无界面模型与 UI 视图
│  ├─ application.ixx app.ixx dialog.ixx # 应用、窗口、对话框
│  ├─ detail/*.ixx                    # 按职责组织的私有分区
│  ├─ core/ model_view/ paint/ theme/ layout/ widgets/ app/ detail/
│  │                                   # 实现单元归属各自组件，如 module aurora.ui;
├─ tests/
│  ├─ aurora_test.inc                  # 测试框架宏/注册器（仅测试 TU 文本包含）
│  ├─ module/                          # 只使用 import std/aurora 的 module smoke
│  └─ *.cpp                            # 主测试与独立进程回归
├─ examples/hello, examples/module_demo, samples/apps/{gallery,sticky_notes}
├─ benchmarks/                         # aurora_benchmarks
├─ docs/（01 架构 / 02 快速上手 / 03 控件 / 04 审查 / 05 性能与模块化 / 06 MSVC 工具链与模块）
└─ scripts/                            # build/test/screenshot/bench 辅助
```

公共接口和分区位于 `src/*.ixx` 及 `src/abi/abi.ixx`。窗口、绘制与控件样式各自导入所需的私有分区。
私有分区位于 `src/detail/`。测试宏在 `tests/aurora_test.inc`。
编译产物在 `build/msvc{,-release}/{bin,lib}`（已被 `.gitignore` 忽略）；IntelliSense 数据库在
`build/compile-commands/compile_commands.json`。

## C++23 特性

| 特性 | 状态 | 使用位置 / 说明 |
|---|---|---|
| `std::expected` / `Result<T>` | ✅ 已使用 | `src/core.ixx`（`Result/Status/Error`）；`Image::loadFromFile`、`saveScreenshot`、剪贴板等可恢复错误 |
| `std::format` | ✅ 已使用 | 错误消息、`Widget::debugString()`、字符串拼接 |
| `std::generator` | ❌ 未采用 | 遍历曾用协程 generator，性能/编译实测后改为模板 `Widget::forEachPreorder`（无协程帧分配；Tab 焦点遍历 7.6→0.9 µs） |
| `std::move_only_function` | ✅ 已使用 | `Signal::connect` 的槽类型（支持 move-only 捕获） |
| deducing this | ✅ 已使用 | `Widget::self(this auto&&)`，在泛型辅助中保持 const / 值类别 |
| `std::ranges` | ✅ 已使用 | 焦点链查找等遍历（`std::ranges::find`） |
| concepts | ✅ 已使用 | `WidgetT`、`emplaceChild` / `setLayout` 的派生类约束 |
| `std::span` / `std::string_view` / `std::optional` | ✅ 已使用 | `children()`、`windows()`、零拷贝字符串参数、可选颜色等 |
| `[[nodiscard]]` / `constexpr` 几何 | ✅ 已使用 | 全库静态检查；`Point/Size/Rect/Insets` 为 `constexpr` 值类型 |
| `std::flat_map` | ❌ 未采用 | 评估后认为主题/测量缓存收益不足，未列入实现（设计文档已同步） |
| `std::print` / `std::println` | ❌ 禁用 | 当前输出统一使用 `std::format` + `std::fprintf` / `std::cout`，避免不同 STL/工具链差异 |
| C++ modules | ✅ 真实模块实现 | `src/aurora.ixx` 聚合八个命名模块；`src/**/*.cpp` 是 module implementation units；消费者 `import aurora;`，详见 [docs/06](docs/06-MSVC-工具链.md) |

其他约定：MSVC `/std:c++latest`、`/W4 /WX`；标准库以 `import std;` 使用。

## 与 Qt / MFC 对比

完整差距分析见 [docs/09-Qt-MFC-差距.md](docs/09-Qt-MFC-差距.md)。一句话：Aurora 是 Windows-only 的现代 C++ modules 自绘工具包，不是 Qt/MFC 的生产级替代品。

| 维度 | Qt | MFC | Aurora UI |
|---|---|---|---|
| 定位 | 跨平台应用框架 | Windows 原生 C++ 类库 | Windows-only 自绘 UI 工具包 |
| 对象模型 | QObject 元对象 + moc | `CWnd` + 消息映射 | 纯 C++ 类，无 moc / 无反射；模板信号槽 |
| 控件广度 | 数百个类、完整生态 | 原生控件封装 + 文档/视图/Ribbon | 基础控件、富文本、图表、属性表和可选媒体模块 |
| 布局 | QLayout + sizePolicy | 手写 `OnSize` | Constraints + measure/arrange，简化 stretch/alignment |
| 文本/IME | 成熟富文本、i18n、无障碍 | 原生控件 + 系统 IME | DirectWrite 排版、系统字体回退、ICU 字素边界和段落编辑，真实输入法待实机复核 |
| 渲染 | 多后端 + 合成器 | GDI 为主 | 默认 GDI+，可选 D2D 和 DXGI。支持指令回放、图层缓存和局部上传 |
| 无障碍 | 完整 UIA/QML 无障碍 | 原生控件 UIA | UIA fragment + 部分 Pattern；缺屏幕阅读器验收 |
| 框架服务 | 网络/SQL/多媒体/i18n/插件 | 文档视图/OLE/打印 | 文档视图、诊断、网络、SQLite、OLE 和媒体组件 |
| 工具链 | Designer/Creator/部署 | 资源编辑器/VS | 布局和事件编辑、表单预览、扩展目录、LSP，MSVC + Ninja + modules |
| ABI/部署 | 稳定二进制兼容 | Windows 原生 | 静态库优先，独立 C ABI v2 稳定，共享 C++ DLL 实验性 |

Aurora 的相对优势：真实 C++23 modules、无需第三方 UI 框架、Windows-only 专注、自绘主题/DPI 一致、源码透明、可回归的测试与安装消费者验证。

在 [P25 同机复测](docs/74-P25-验收报告.md)中，Aurora 的程序和所需框架文件合计最小，点击重绘时间介于 Qt 和 MFC 之间。[P26 同机 SDK 对照](docs/76-P26-验收报告.md)表明高频变化场景的进程私有提交量下降，高频滚动耗时仍有改进空间。本轮没有重新测量 Qt 或 MFC。参见[差距与适用边界](docs/09-Qt-MFC-差距.md)。

## 设计约定

实现者与使用者都建议遵守（细节见 [docs/01-架构与设计.md](docs/01-架构与设计.md)）：

- **平台依赖**集中在窗口、绘制、文档和系统服务等实现。`src/widgets`、`src/layout`、`src/resources` 和 `src/model_view` 不直接包含 Windows 头。
- **坐标与尺寸一律 DIP（`float`）**；Win32 物理像素只在平台层边界转换。
- **字符串一律 UTF-8**（`std::string`）；内部需要 UTF-16 时才经 `utf8ToWide` / `wideToUtf8`。
- **所有权清晰**：Widget 树用 `std::unique_ptr` 父子所有权；`Widget/Window/Application/Timer` 不可拷贝或不可移动，`Signal` 仅可移动。COM Provider 按引用计数管理。
- **错误策略**：可恢复错误返回 `Result<T>` / `Status`；构造期致命错误抛 `std::runtime_error`；参数错误抛 `std::invalid_argument` / `std::logic_error`。
- **零警告**：`/W4 /WX`（`AURORA_WARNINGS_AS_ERRORS=ON` 默认开启）。
- **主题化**：颜色、圆角、控件高、间距一律来自 `Theme`，不硬编码；控件状态（hover/focus/disabled）统一从私有分区 `aurora.ui:control_style` 的 `detail::ControlVisualState` 取视觉状态。
- **生命周期**：`Application` 最先构造、最后析构；`Window` 及其 Widget 树必须先于 `Application` 销毁（GDI+ 在 Application 析构时关闭）。

## 已知限制

- **延迟销毁**。在控件自身的信号或事件回调内，直接释放该控件或其祖先可能引发悬空访问。有父控件时使用 `Widget::deleteLater()`。嵌套的 `processEvents()` 或 `Dialog::exec()` 可以提前执行普通 `post` 任务。参见[事件处理与模态窗口](docs/60-API参考.md#p28-事件处理与模态窗口)。
- **`heightForWidth` 覆盖有限**：竖向 `BoxLayout` 在 arrange 阶段会按最终宽度修正 wrap Label 的高度；
  `GridLayout` / `FlowLayout` 仍按单行 `sizeHint` 测量，长文本换行建议显式 `setFixedSize` 或放入竖向 Box。
- **`ScrollView` 尺寸**：未显式设置 stretch/尺寸时，其 `sizeHint` 等于内容完整尺寸（放进 Box 可能撑大父窗口）；
  实际使用请 `setLayoutStretch(1)` 或 `setFixedSize`。
- **窗口坐标语义**：`MouseEvent/WheelEvent::globalPosition()` 当前是窗口内容区 DIP 坐标，`ContextMenuEvent` 是屏幕物理像素，统一语义留待 0.2。
- **文本**使用系统 ICU 划分字素，支持 IME 预编辑和 DirectWrite 双向排版。可用字形取决于系统字体，真实输入法、超长富文本和非 ASCII 搜索仍有[使用边界](docs/69-P22-文本与国际化.md)。
- **可访问性**支持控件树及部分 Pattern。属性表已验证 Grid、Table 与值列读写，有操作的 Toast 支持 Invoke 和键盘。真实读屏顺序和语音仍待 [实机验收](docs/13-屏幕阅读器验收.md)。
- **渲染后端**：默认 GDI+ CPU 光栅；文本布局/度量/回退走 DirectWrite；`WindowOptions::direct2d_text`
  可选 Direct2D 批处理后端（`gallery --direct2d`）：形状/渐变/Path/图像/文本批量画到 WIC bitmap，
  再一次性合成到 GDI+ backbuffer；硬件加速动画/合成器未做。
- **工具与服务**有独立设计器、语言服务器、资源编译器、翻译工具和 `Diagnostics::log`。多 UI 线程、跨平台后端及完整的 IDE 设计体验仍不在支持范围。
- **工程化**提供安装包、CI 和压力测试。C ABI 与 C++ 布局的不同保证见 [兼容策略](docs/55-API稳定性与兼容策略.md)。
- **工具链**：当前仅支持 **MSVC 19.40+ + Ninja**。CMake 的 Visual Studio 生成器不支持 `CXX_MODULE_STD`，因此不使用 VS 生成器；`compile-commands` preset 只生成 IntelliSense 数据库，不参与构建。
- **构建警告**：库/示例/测试统一 `/W4 /WX`；新增代码必须零警告。

## Roadmap

已完成 [P20 至 P24](docs/66-P20-P24-实施路线.md) 的[本机验收](docs/72-P20-P24-本地验收报告.md)。[P25 计划](docs/73-P25-生产化与生态计划.md)的本地工程结果、实机待验收项和交付物哈希见[验收记录](docs/74-P25-验收报告.md)。后续的本地验收覆盖 [P26 表格绘制](docs/76-P26-验收报告.md)、[P27 记录身份](docs/78-P27-验收报告.md)、[P28 事件循环与控件生命周期](docs/80-P28-验收报告.md)、[P29 后台刷新与取消](docs/82-P29-验收报告.md)、[P30 多页面请求与资源回收](docs/85-P30-验收报告.md)、[P31 应用开发流程与基础可用性](docs/87-P31-验收报告.md)、[P32 可视化设计器](docs/90-P32-验收报告.md)和 [P33 业务表单](docs/94-P33-验收报告.md)。[P34 自定义控件与独立控件库](docs/95-P34-自定义控件与独立控件库计划.md)新增[第三版控件描述](docs/96-P34-控件描述与Schema规范.md)，详见[P34 验收报告](docs/99-P34-验收报告.md)。[P35](docs/100-P35-完整桌面应用开发与独立交付计划.md)将[应用架构](docs/101-P35-桌面应用架构与工程组织指南.md)、[复杂布局与树表联动](docs/103-P35-复杂布局与树表联动指南.md)和[独立交付](docs/104-P35-应用打包与交付指南.md)串联到同一工程。详见[P35 本机验收报告](docs/105-P35-验收报告.md)。下表保留早期里程碑。

| 里程碑 | 内容 | 状态 |
|---|---|---|
| M1 | 核心框架：Application / Window / Widget 树 / 事件 / 布局接口 / Painter / Theme / DPI / 截图 / Timer / 剪贴板 / 信号槽 | ✅ |
| M2 | 基础控件（Label/Button/CheckBox/RadioButton/ProgressBar/Slider/GroupBox/Separator/Spacer/StatusBar）+ Box/Grid/Flow 布局 | ✅ |
| M3 | 文本与滚动控件（TextBox/ListBox/ScrollBar/ScrollView/ComboBox） | ✅ |
| M4 | 复杂控件（TabView/MenuBar/Dialog/MessageDialog）+ `gallery` + `--screenshot` 视觉审查 | ✅ |
| M5 | 测试套件（主测试与独立进程回归，含控件交互、高 DPI 像素回归、局部渲染一致性、gallery 冒烟）、完整文档、R1 审查修复 | ✅ |
| M6 | 性能基准与优化、真实 C++ modules（接口 + 36 个实现单元 + import std）、MSVC/Ninja 双预设（构建 + compile_commands） | ✅ |
| 后续 | IME、可访问性、高对比度、Direct2D/DirectWrite 后端、文本/控件光栅缓存、延迟销毁机制、图表等高级控件、安装包与 CMake 导出 | ⏳ |

## 文档

| 文档 | 内容 |
|---|---|
| [docs/01-架构与设计.md](docs/01-架构与设计.md) | 目标与非目标、分层、对象模型、事件/布局/绘制/主题/DPI 设计、C++23 特性清单（**实现的事实来源**） |
| [docs/02-快速上手.md](docs/02-快速上手.md) | 从环境到运行：Widget 树、布局、自绘、事件、信号槽、主题、DPI、截图、测试、排错 |
| [docs/03-控件与实现约定.md](docs/03-控件与实现约定.md) | 控件 API 契约、实现约定、逐控件验收标准、已知限制 |
| [docs/04-审查与修正记录.md](docs/04-审查与修正记录.md) | 设计/实现/审查/修正循环记录，包括 R1 独立审查与回归验证 |
| [docs/05-性能与模块化.md](docs/05-性能与模块化.md) | 基准方法、热点分解、优化前后数据、模块迁移、依赖方向与模块消费 gate |
| [docs/06-MSVC-工具链.md](docs/06-MSVC-工具链.md) | MSVC 19.51 + Ninja + import std、真实 module 架构、两套预设与复现命令 |
| [docs/07-ABI与发布.md](docs/07-ABI与发布.md) | 模块 BCI/静态库/DLL 策略、`aurora.abi` 稳定 C ABI、安装与 consumer |
| [docs/08-Aurora-Notes.md](docs/08-Aurora-Notes.md) | Aurora Notes 便签看板示例：功能、运行、持久化与实现结构 |
| [docs/09-Qt-MFC-差距.md](docs/09-Qt-MFC-差距.md) | 与 Qt/MFC 的差距、优劣势和适用边界 |
| [docs/archive/10-P0-验收.md](docs/archive/10-P0-验收.md) | 历史 P0 交付项、测试结果与剩余 P0 项 |
| [docs/12-C++-ABI策略.md](docs/12-C%2B%2B-ABI策略.md) | C ABI 稳定边界与 C++ module 源码兼容策略 |
| [docs/13-屏幕阅读器验收.md](docs/13-屏幕阅读器验收.md) | UIA 自动化审计 + Narrator/NVDA 人工验收清单 |
| [docs/archive/14-P1-进度.md](docs/archive/14-P1-进度.md) | 动画、样式、Model/View、资源/设计器、GPU 的 P1 进度 |
| [docs/archive/15-P2-进度.md](docs/archive/15-P2-进度.md) | i18n、Settings、打印/插件/COM、D2D 的 P2 进度 |
| [docs/archive/16-P3-进度.md](docs/archive/16-P3-进度.md) | P3 生产硬化进度（D2D 直接绘制等） |
| [docs/archive/17-P4-P6-路线图.md](docs/archive/17-P4-P6-路线图.md) | P4 生产硬化 / P5 框架服务 / P6 工具链生态的缺失项计划 |
| [docs/archive/18-P4-进度.md](docs/archive/18-P4-进度.md) | P4 生产硬化实际进度 |
| [docs/archive/19-P4-发布矩阵.md](docs/archive/19-P4-发布矩阵.md) | P4 发布检查矩阵与安装脚本用法 |
| [docs/archive/20-P4-外部验收指南.md](docs/archive/20-P4-外部验收指南.md) | Narrator/NVDA、DPI、GPU、Windows 版本人工验收步骤 |
| [docs/archive/21-P4-验收报告.md](docs/archive/21-P4-验收报告.md) | P4 本机自动化结果、功能矩阵与外部清单 |
| [docs/archive/22-P5-进度.md](docs/archive/22-P5-进度.md) | P5 高级控件、HTTP/SQLite、媒体/WebView、OLE、资源、插件进度 |
| [docs/archive/23-P5-验收报告.md](docs/archive/23-P5-验收报告.md) | P5 自动化结果与功能矩阵 |
| [docs/archive/24-P6-快速上手.md](docs/archive/24-P6-快速上手.md) | P6 模板、资源编译器、MSIX、安全审计 |
| [docs/archive/25-P6-ABI与包管理.md](docs/archive/25-P6-ABI与包管理.md) | P6 ABI/依赖/包管理策略 |
| [docs/archive/26-P6-进度.md](docs/archive/26-P6-进度.md) | P6 工具链与生态进度 |
| [docs/archive/27-P6-验收报告.md](docs/archive/27-P6-验收报告.md) | P6 自动化结果与功能矩阵 |
| [docs/archive/28-P7-计划.md](docs/archive/28-P7-计划.md) | P7 应用级框架能力计划 |
| [docs/archive/29-P7-验收报告.md](docs/archive/29-P7-验收报告.md) | P7 自动化结果与功能矩阵 |
| [docs/archive/30-P8-计划.md](docs/archive/30-P8-计划.md) | P8 1.0 稳定化与交付计划 |
| [docs/31-API-1.0.md](docs/31-API-1.0.md) | API/ABI 稳定性政策 |
| [docs/32-P7-P8-迁移与诊断.md](docs/32-P7-P8-迁移与诊断.md) | P7→P8 迁移与诊断指南 |
| [docs/33-跨平台可行性分析.md](docs/33-跨平台可行性分析.md) | 跨平台可行性分析（仅分析） |
| [docs/archive/34-P8-QA与发布检查.md](docs/archive/34-P8-QA与发布检查.md) | P8 QA/发布检查清单 |
| [docs/archive/35-P8-验收报告.md](docs/archive/35-P8-验收报告.md) | P8 自动化结果与功能矩阵 |
| [docs/archive/36-P9-质量提升计划.md](docs/archive/36-P9-质量提升计划.md) | P9 API/模块/依赖/大文件/文档质量计划 |
| [docs/archive/37-P9-质量审计.md](docs/archive/37-P9-质量审计.md) | P9 质量审计结果 |
| [docs/archive/38-P9-验收报告.md](docs/archive/38-P9-验收报告.md) | P9 验收结果与质量控制矩阵 |
| [docs/archive/39-P10-模块拆分设计.md](docs/archive/39-P10-模块拆分设计.md) | P10 模块拆分设计（core/ui + network/data/media/com/webview） |
| [docs/archive/40-P10-验收报告.md](docs/archive/40-P10-验收报告.md) | P10 模块拆分验收结果与组件消费者矩阵 |
| [docs/archive/41-P11-便携应用EXE.md](docs/archive/41-P11-便携应用EXE.md) | P11 应用打包为便携 EXE 的使用方式与依赖门禁 |
| [docs/archive/42-P12-发布检查清单.md](docs/archive/42-P12-发布检查清单.md) | P12 生产验证、自动化结果与待人工项 |
| [docs/archive/43-P13-工具链与设计器.md](docs/archive/43-P13-工具链与设计器.md) | P13 设计器网格/缩放/复制/撤销与 i18n 工具 |
| [docs/archive/44-P13-控件契约矩阵.md](docs/archive/44-P13-控件契约矩阵.md) | P13 控件行为契约、测试覆盖与统一视觉/API 约定 |
| [docs/archive/45-P13-验收报告.md](docs/archive/45-P13-验收报告.md) | P13 设计器/ModelView/BiDi/LSP/控件契约验收证据 |
| [docs/archive/46-P13-VSCode与P12签名.md](docs/archive/46-P13-VSCode与P12签名.md) | P13 VS Code 扩展与 P12 代码签名工具说明 |
| [docs/archive/47-P14-进度.md](docs/archive/47-P14-进度.md) | P14 网络 HTTP2/代理与打印分页进度 |
| [docs/archive/48-P14-Benchmark基线.md](docs/archive/48-P14-Benchmark基线.md) | P14 渲染/打印/D2D benchmark 参考值与回归约定 |
| [docs/archive/49-P14-验收报告.md](docs/archive/49-P14-验收报告.md) | P14 网络/打印/SQL/shared/ABI/benchmark 验收证据 |
| [docs/archive/50-P17-进度.md](docs/archive/50-P17-进度.md) | P17 设计器 8 向缩放、复制粘贴与后续能力进度 |
| [docs/archive/51-P17-验收报告.md](docs/archive/51-P17-验收报告.md) | P17 设计器/富文本/PDF/GPU/BiDi 验收证据 |
| [docs/52-P15-质量审计与修复.md](docs/52-P15-质量审计与修复.md) | P15 四路独立审计、已修复项与优先级 Backlog |
| [docs/53-P15-验收报告.md](docs/53-P15-验收报告.md) | P15 质量改进/优化验收与已知残项 |
| [docs/54-P17-库生产化计划.md](docs/54-P17-库生产化计划.md) | P17 库定位生产化计划与阶段验收 |
| [docs/55-API稳定性与兼容策略.md](docs/55-API稳定性与兼容策略.md) | 公共 API 分级、版本、废弃与 shared DLL 边界 |
| [docs/56-P17-支持矩阵.md](docs/56-P17-支持矩阵.md) | Windows/MSVC/CMake/CRT/组件支持范围 |
| [docs/57-P17-验收报告.md](docs/57-P17-验收报告.md) | P17 库生产化验收与残项 |
| [docs/58-P16-技术补齐计划.md](docs/58-P16-技术补齐计划.md) | P16 文本/控件/模型/UIA/可选模块补齐计划 |
| [docs/59-P16-验收报告.md](docs/59-P16-验收报告.md) | P16 文本/控件/UIA/可选模块验收与残项 |
| [docs/60-API参考.md](docs/60-API参考.md) | 库消费者 API 入口、控件/模块/诊断/生命周期 |
| [docs/61-P18-稳定性与发布可靠性计划.md](docs/61-P18-稳定性与发布可靠性计划.md) | P18 生命周期、文档与控件状态、高 DPI、安装包迁移及发布验收计划 |
| [docs/62-P18-验收报告.md](docs/62-P18-验收报告.md) | 0.7.1 的候选提交、测试、性能、ZIP 哈希与待验收项 |
| [docs/63-P19-模块化与可扩展性计划.md](docs/63-P19-模块化与可扩展性计划.md) | 模块边界、扩展示例、兼容约束和验收方法 |
| [docs/64-P19-验收报告.md](docs/64-P19-验收报告.md) | 0.7.2 的编译范围、行为回归、外部消费和待验收项 |
| [docs/65-P19-成熟框架对比.md](docs/65-P19-成熟框架对比.md) | P19 阶段对比与外部来源 |
| [docs/66-P20-P24-实施路线.md](docs/66-P20-P24-实施路线.md) | 五阶段实施顺序和验收目标 |
| [docs/67-P20-数据与应用架构.md](docs/67-P20-数据与应用架构.md) | 记录身份、增量通知、绑定和命令 |
| [docs/68-P21-桌面控件与工作区.md](docs/68-P21-桌面控件与工作区.md) | 高级桌面控件、停靠与多文档 |
| [docs/69-P22-文本与国际化.md](docs/69-P22-文本与国际化.md) | 字素、输入法、排版与富文本 |
| [docs/70-P23-设计器与开发工具.md](docs/70-P23-设计器与开发工具.md) | 设计器、事件、语言服务和扩展目录 |
| [docs/71-P24-渲染与性能.md](docs/71-P24-渲染与性能.md) | 绘制与缓存、Aurora / Qt / MFC 本机实测 |
| [docs/72-P20-P24-本地验收报告.md](docs/72-P20-P24-本地验收报告.md) | 五阶段本地验收、包哈希及待验收项 |
| [docs/73-P25-生产化与生态计划.md](docs/73-P25-生产化与生态计划.md) | P25 规划、实施顺序、升级与工具链验收条件 |
| [docs/74-P25-验收报告.md](docs/74-P25-验收报告.md) | 0.8.0 本地候选、升级、开发工具与性能实测 |

## 脚本

| 脚本 | 用途 |
|---|---|
| [`scripts/build.ps1`](scripts/build.ps1) | 配置 + 构建指定 preset；`-Clean` 先删除 `build/<preset>`；失败返回非零退出码 |
| [`scripts/test.ps1`](scripts/test.ps1) | 构建（可 `-NoBuild` 跳过）后运行 `ctest --preset <preset> --output-on-failure`；支持 `-TestFilter` |
| [`scripts/screenshot.ps1`](scripts/screenshot.ps1) | 调用 `gallery --screenshot <dir>` 输出离线截图；默认输出到 `docs/screenshots/`，支持 `-Preset` / `-OutDir` / `-FailIfMissing` |
| [`scripts/bench.ps1`](scripts/bench.ps1) | 构建并运行 `aurora_benchmarks`；默认 msvc-release，支持 `-Preset msvc/msvc-release` / `-NoBuild` |
| [`scripts/qa-matrix.ps1`](scripts/qa-matrix.ps1) | UIA 三主题审计 + gallery 截图矩阵，输出 `build/qa-matrix.md` |
| [`scripts/api-audit.ps1`](scripts/api-audit.ps1) | 公共 API native 泄漏、大文件、文档计数、shared DLL 依赖审计 |
| [`scripts/api-baseline.ps1`](scripts/api-baseline.ps1) | 校验/更新公共 module 与 C ABI 基线 |
| [`scripts/library-gate.ps1`](scripts/library-gate.ps1) | 库发布门禁：build/tests/CTest/API/package/install/consumer/docs/security/SBOM |\n| [`scripts/bench-gate.ps1`](scripts/bench-gate.ps1) | P16 文本/绘制性能回归阈值 |
| [`scripts/release-gate.ps1`](scripts/release-gate.ps1) | 全量 QA（含应用打包/便携应用）；不是库发布必需 |
| [`scripts/package-app-exe.ps1`](scripts/package-app-exe.ps1) | 将应用打包为便携 EXE 文件夹/ZIP，自动收集 VC Runtime 与 WebView2Loader |
| [`scripts/i18n-tool.ps1`](scripts/i18n-tool.ps1) | 提取/合并 `tr("...")` 翻译键，支持 `-SelfTest` |
| [`scripts/test-lsp.ps1`](scripts/test-lsp.ps1) | 通过 stdio JSON-RPC 验证 aurora_lsp hover/symbol/formatting/definition |
| [`scripts/visual-baseline.ps1`](scripts/visual-baseline.ps1) | 生成/校验 gallery 截图视觉基线（SHA256） |
| [`extras/signing/sign-artifacts.ps1`](extras/signing/sign-artifacts.ps1) | 可选：用 PFX/thumbprint + 时间戳签名发布物并验证（不属于库发布） |
| [`scripts/test-vscode-extension.ps1`](scripts/test-vscode-extension.ps1) | 校验 VS Code 扩展语法与 package 贡献 |
| [`scripts/test-shared-consumer.ps1`](scripts/test-shared-consumer.ps1) | 验证 shared DLL 的 facade/ABI consumer |
| [`scripts/p14-gate.ps1`](scripts/p14-gate.ps1) | P14 shared 包/consumer + 渲染/打印 benchmark 门禁 |
| [`scripts/security-audit.ps1`](scripts/security-audit.ps1) | 无 `.hpp`、禁用 C 字符串 API、源文件扫描 |
| [`scripts/sbom.ps1`](scripts/sbom.ps1) | 生成轻量 SBOM |
| [`extras/signing/package-msix.ps1`](extras/signing/package-msix.ps1) | 可选：生成 full-trust MSIX，可选签名证书 |
| [`extras/signing/test-sign-msix.ps1`](extras/signing/test-sign-msix.ps1) | 可选：自签名证书签名 MSIX 并校验 signer |
| [`scripts/capture-window.ps1`](scripts/capture-window.ps1) | 开发期内用 `PrintWindow` 抓取 `hello.exe` 窗口的辅助脚本 |

脚本均用 Windows PowerShell 5.1 / PowerShell 7 兼容语法编写，自动定位项目根，无硬编码绝对路径。截图模式：`gallery --screenshot <dir>` 在目录下生成 `gallery-light.png`、`gallery-light@1.5x.png`、`gallery-dark.png`、`gallery-dark@1.5x.png`，以及与交互态/对话框相关的 `gallery-light-hover.png`、`gallery-light-focus.png`、`gallery-dark-hover.png`、`gallery-dialog.png`；脚本会校验目录内确实产生了 PNG。

## 贡献

1. **先读文档**：实现以 [docs/01-架构与设计.md](docs/01-架构与设计.md) 为事实来源；控件 API 以 [docs/03-控件与实现约定.md](docs/03-控件与实现约定.md) 为契约。发现必须偏离时先改文档再改代码。
2. **遵守约定**：公共头不引入 `<windows.h>`、坐标用 DIP、字符串用 UTF-8、所有权用 `unique_ptr`、不裸 `new/delete`。
3. **零警告**：提交前确保 `-Werror` 下编译通过；开发期可只编译单个 TU，避免打断并行开发：
   ```powershell
   cl /std:c++latest /W4 /permissive- /utf-8 /EHsc /c /I src `
      /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN `
      /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 src\widgets\label.cpp
   ```
4. **验证**：`cmake --build --preset msvc` + `ctest --preset msvc` 全绿；新控件/示例需可运行、可截图。
5. **不要修改** 共享构建文件与模块接口（`CMakeLists.txt`、`src/aurora.ixx` 等）除非任务明确授权；CMake 按后缀收集 `src/**/*.ixx`（模块接口）与 `src/**/*.cpp`（实现单元），新增文件无需改 CMakeLists。
6. 修 bug 请附最小复现；视觉问题附 light/dark + DPI 缩放截图。

## License

[MIT](LICENSE) © 2026 Aurora UI contributors






























































































































































































