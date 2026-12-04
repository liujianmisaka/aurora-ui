# 06 · MSVC 工具链与 C++ modules 架构

> 当前工具链：**MSVC 19.44.35215（Visual Studio 2022/18 Professional）+ Visual Studio 18 2026 生成器 + CMake 4.3.2**。
> 本文记录工具链选择、真实 module 架构、标准库/Windows 头处理方式与验证命令。
> 历史：项目曾用 GCC 16.2 MinGW 构建，但 GCC/MinGW 的 `std` 模块与 `<windows.h>` 冲突；现按用户要求切换到 MSVC，并把实现单元全部 module 化。

## 1. 工具链

| 组件 | 版本/路径 |
|---|---|
| 编译器 | MSVC 19.44.35215（`cl.exe`，x64） |
| IDE/生成器 | Visual Studio 18 2026 Professional；CMake generator **Visual Studio 18 2026** |
| CMake | 4.3.2（要求 >= 4.2） |
| Windows SDK | 10.0.26100.0 |
| 构建配置 | Debug / Release（多配置生成器） |

CMakePresets 直接使用 Visual Studio 生成器，因此**不需要**先打开 Developer Command Prompt，也不需要 Ninja。
`cmake --preset debug` 会自动定位 VS 与 Windows SDK。

## 2. 为什么不是 `import std`

Visual Studio 的 CMake **生成器**当前不支持 `CXX_MODULE_STD`（CMake 明确报
`Unsupported generator: Visual Studio 18 2026`），因此：

- 模块接口/实现单元**不写** `import std;`；
- 标准库头以文本方式放入每个 module unit 的 **global module fragment (GMF)**：
  - `src/internal/std_prelude.hpp`：公共 API 用到的标准库头集合；
  - `src/internal/platform_prelude.hpp`：`std_prelude` + Win32/GDI+ 头（`windows.h`、`objidl.h`、`gdiplus.h`、`dwmapi.h` 等）。
- 这仍然是完全真实的 C++ module：公共声明在 module purview，消费者 `import aurora;`，不是 header facade。

如果只使用 Ninja 生成器，可以进一步启用 `import std`（CMake 4.2+ 实验支持）；本仓库优先保证 VS 生成器的开箱可用性。

## 3. 模块架构

```text
src/aurora.cppm                 export module aurora; 全部公共声明（module purview）
src/core/*.cpp                  module aurora; 实现单元
src/paint/*.cpp
src/theme/*.cpp
src/layout/*.cpp
src/widgets/*.cpp
src/app/*.cpp
src/detail/native.cpp
src/internal/std_prelude.hpp    文本标准库 GMF prelude
src/internal/platform_prelude.hpp
src/internal/{native,gdi_resources,control_style,window_private}.hpp
                                文本内部头（去掉了旧 include，依赖 module 声明）
```

- `src/aurora.cppm` 是 API 的 **source of truth**：所有类/模板/函数/枚举声明都在 module purview，`export { ... }` 导出。
- 每个 `src/**/*.cpp` 首部：

```cpp
module;

#include "internal/platform_prelude.hpp"   // GMF：标准库 + Win32/GDI+
module aurora;

#include "internal/native.hpp"             // 可选内部头（内部实现）
...
```

- 消费者：

```cpp
#include <windows.h>   // 需要 Win32 类型的 TU 可以包含
#include <memory>
import aurora;
```

- `include/aurora/` 保留为迁移参考/旧头文件，不参与构建，也不作为 API 事实来源。

## 4. 构建与验证

```powershell
# 配置（VS 18 2026 x64；自动检测 MSVC）
cmake --preset debug

# 构建 / 测试
cmake --build --preset debug
ctest --preset debug

# Release
cmake --build --preset release
ctest --preset release
```

本机验证结果（最终）：

- Debug / Release 均 `/W4 /WX` 零警告；
- CTest 3/3：`aurora_tests`（120 用例 / 1300 checks）、`aurora_module_smoke`、`aurora_module_layers`；
- `gallery --screenshot` 输出的 8 张 PNG 与旧版 SHA-256 逐字节一致；
- Release 基准：`paint_only_1x` ≈ 3.32 ms、`layout_and_paint_1x` ≈ 3.33 ms、`event_dispatch_mouse_move` ≈ 0.4 µs、`build_scene` ≈ 28.5 µs（1180×820 DIP）。

## 5. 常见问题

- **找不到 VS/CL**：安装 Visual Studio 2022/18 的 “使用 C++ 的桌面开发” workload；CMakePresets 会自动选择 VS 生成器。
- **`std` 模块报 unsupported generator**：不要给 VS 生成器开启 `CXX_MODULE_STD`；保持标准库头文本 GMF（本仓库默认）。
- **Windows 头顺序**：GDI+ 相关标准头需要 `objidl.h` 在 `gdiplus.h` 前；`platform_prelude.hpp` 已处理。
- **C4996 / getenv**：MSVC 下使用 `_dupenv_s`（painter 缓存 A/B 开关已改）。
- **旧头文件**：`include/aurora/` 不参与构建；修改 API 请改 `src/aurora.cppm` 与对应实现单元。

## 6. 与 GCC 16.2 的关系

仓库历史中曾完成 GCC 16.2.0 源码构建（安装到 `D:\Tools\gcc`）并验证 `import std`；但 GCC 16.2 MinGW
的 `import std` 与 `<windows.h>` 无法在同一 TU 共存（详见历史记录）。MSVC 工具链解决了这个问题，
当前 CMake 配置仅接受 MSVC；GCC 相关 presets/脚本已移除。
