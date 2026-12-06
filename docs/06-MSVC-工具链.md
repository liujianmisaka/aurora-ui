# 06 · MSVC + Ninja + `import std` 工具链与双预设

> 当前工具链：**MSVC 19.51（VS 2022/18 Professional）+ Ninja + CMake 4.3.2**。
> 实际构建使用 CMake 的 Ninja 生成器和 `CXX_MODULE_STD`；另外提供 clang-cl 的
> `compile-commands` preset 生成 `compile_commands.json` 供智能提示。
> 历史：项目曾用 GCC 16.2 MinGW、以及 CMake Visual Studio 生成器；两者都因
> `import std`/模块限制被替换。

## 1. 工具链

| 组件 | 版本/路径 |
|---|---|
| 编译器 | MSVC 19.51.36252（`cl.exe`，x64） |
| IDE | Visual Studio 2022/18 Professional；仅用于提供 MSVC + Windows SDK |
| CMake | 4.3.2（要求 >= 4.2） |
| 生成器 | **Ninja**（`cmake --preset msvc`） |
| Windows SDK | 10.0.26100.0 |
| 构建配置 | Debug / Release（`msvc` / `msvc-release` preset） |\n| IntelliSense | clang-cl 22+（仅 `compile-commands` preset） |

`cmake/msvc-toolchain.cmake` 会自动定位 Visual Studio、最新的 MSVC toolset 和
Windows SDK，并把 include/lib 搜索路径显式传给编译/链接命令；因此**不需要**
打开 Developer Command Prompt，也不需要 vcvars64.bat。

## 2. 为什么是 Ninja + MSVC

- CMake 的 **Visual Studio 生成器不支持 `CXX_MODULE_STD`**（会报
  `Unsupported generator`），无法构建 `std` 模块。
- Ninja 生成器 + MSVC 支持 CMake 4.2+ 的 `import std` 实验支持：
  `CMAKE_EXPERIMENTAL_CXX_IMPORT_STD` + `CMAKE_CXX_MODULE_STD ON`。
- CMake 会生成 `std`/`std.compat` BMI，并把模块引用自动传给实现单元和消费者。
- 使用 Ninja 后仍保持单配置：Debug/Release 使用不同 preset 和构建目录。

## 3. 模块架构

```text
src/aurora.ixx                 聚合入口：export module aurora; export import :core; ...
src/core/*.cpp                  module aurora; import std; 实现单元
src/paint/*.cpp
src/theme/*.cpp
src/layout/*.cpp
src/widgets/*.cpp
src/app/*.cpp
src/detail/native.cpp
src/internal.ixx                 私有分区 aurora:internal（Win32/GDI+ 实现辅助）
```

命名/收集约定：

- 模块接口/分区统一使用 **`.ixx`**：`src/aurora.ixx`（公共接口）+ `src/internal.ixx`（私有分区）；
- 模块实现文件统一使用 **`.cpp`**（共 40 个）；
- CMake 不写死文件名，按后缀收集：
  `src/**/*.ixx` → `FILE_SET CXX_MODULES`，`src/**/*.cpp` → 静态库源文件；
- `tests/check_module_layers.cmake` 会拒绝 `.cppm`/`.hpp`，检查 `.ixx` 接口/分区与 36 个 `.cpp` 实现单元。

实现单元首部：

```cpp
module;

#include <windows.h>                 // Win32/GDI+ 在 GMF
#include <objidl.h>
#include <gdiplus.h>

module aurora;

import std;
import :internal;                    // 私有分区
```

消费者：

```cpp
#include <windows.h>
import std;
import aurora;
```

- 单元测试、示例、benchmark 全部使用 `import std; import aurora;`。
- `src/aurora.ixx` 是公共 API 的 source of truth；`src/internal.ixx` 是私有分区；仓库无 `.hpp`。
- `tests/check_module_layers.cmake` 检查 36 个实现单元的 `module aurora; import std;` 结构。

## 4. 两套预设

| Preset | 编译器/生成器 | 用途 |
|---|---|---|
| `msvc` | MSVC + Ninja | Debug 实际构建（import std） |
| `msvc-release` | MSVC + Ninja | Release 实际构建 |
| `compile-commands` | clang-cl + Ninja，仅 configure | 生成 `build/compile-commands/compile_commands.json` 供 clangd/编辑器 |

```powershell
cmake --preset msvc
cmake --build --preset msvc
ctest --preset msvc

cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release

# 智能提示数据库（不构建库）
cmake --preset compile-commands
```

`.clangd` 已配置：

```yaml
CompileFlags:
  CompilationDatabase: build/compile-commands
```

`compile-commands` 使用 clang-cl 是为了让编辑器获得与 clang 兼容的编译参数；
它不参与库的构建。MSVC 的 std/aurora BMI 是 MSVC 私有格式，clangd 对模块语义的
支持取决于版本；实际构建/测试以 `msvc` preset 为准。

## 5. 构建与验证

```powershell
cmake --preset msvc
cmake --build --preset msvc
ctest --preset msvc
```

本机最终验证：

- Debug/Release 均 `/W4 /WX` 零警告；
- CTest 3/3：`aurora_tests`（120 用例 / 1300 checks）、`aurora_module_smoke`、`aurora_module_layers`；
- `gallery --screenshot` 输出 8 张 PNG 与旧版 SHA-256 逐字节一致；
- Release 基准（MSVC 19.51 + import std）：`paint_only_1x` ≈ 3.3 ms、`layout_and_paint_1x` ≈ 3.3 ms、
  `event_dispatch_mouse_move` ≈ 0.3 µs、`build_scene` ≈ 29.7 µs。

## 6. 常见问题

- **找不到 MSVC/Windows SDK**：安装 Visual Studio 的“使用 C++ 的桌面开发”workload；
  `cmake/msvc-toolchain.cmake` 会自动发现。
- **`Unsupported generator: Visual Studio ...`**：不要用 VS 生成器；本仓库已固定
  Ninja + `CXX_MODULE_STD`。
- **`import std` 报 module 未找到**：确认使用 `msvc` preset（Ninja），不要复用旧
  VS 生成器构建目录；删除对应 `build/<preset>` 后重配置。
- **IntelliSense 报 `module 'aurora' not found`**：clangd 无法读取 MSVC BMI；
  可先继续用 `compile_commands` 做头文件/符号索引，完整模块语义需要 MSVC 工具链。
- **无头文件**：公共 API 在 `src/aurora.ixx`，内部辅助在 `src/internal.ixx`，测试宏在 `tests/aurora_test.inc`。

## 7. 与 GCC 16.2 的关系

仓库历史中曾完成 GCC 16.2.0 源码构建并验证 `import std`；但 GCC 16.2 MinGW 的
`import std` 与 `<windows.h>` 无法在同一 TU 共存。当前只保留 MSVC + Ninja；
GCC presets/脚本已移除。




