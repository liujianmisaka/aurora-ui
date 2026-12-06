# ABI、安装与发布策略

Aurora 当前是 **Windows-only、C++23 modules、静态库优先** 的控件库。本文件说明
当前承诺的兼容性边界，避免调用方误以为它可以像 Qt 一样跨编译器/跨版本链接。

## 1. 当前产物

```text
build/<preset>/lib/aurora.lib       静态库
build/<preset>/bin/*.exe            示例 / 测试 / 基准
dist/
  lib/aurora.lib
  lib/aurora_abi.lib
  include/aurora/src/aurora.ixx      聚合入口
  include/aurora/src/{core,events,system,paint,theme,layout,widget,controls,model_view,app,dialog}.ixx
                                      公共模块分区
  include/aurora/src/internal.ixx    私有分区源码（消费者不会 import）
  include/aurora/src/abi/abi.ixx     稳定 C ABI 模块
  lib/cmake/Aurora/AuroraConfig.cmake
  lib/cmake/Aurora/AuroraTargets.cmake
```

安装：

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
cmake --install build/msvc-release --prefix dist
```

消费者：

```cmake
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(App LANGUAGES CXX)
set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora CONFIG REQUIRED)
target_link_libraries(app PRIVATE Aurora::aurora)
```

```cpp
import aurora;
```

## 2. ABI 策略

当前承诺的是 **源码/模块 ABI（source & module ABI）**，不是二进制 ABI：

- 版本号遵循 `MAJOR.MINOR.PATCH`；
- 同一 `MINOR` 内尽量保持源码兼容，`MAJOR` 允许破坏性变更；
- 静态库 `aurora.lib` 与模块 BMI 必须使用**同一编译器、同一运行时、同一
  `_WIN32_WINNT`、同一 `/std:c++latest` 级别**重建；不得混用不同 MSVC 版本生成的
  BMI；
- 公共模块 `aurora` 不暴露 `<windows.h>`/GDI+ 类型；`aurora:internal` 是私有分区，
  消费者不得 `import :internal`；
- 当前不承诺 DLL/COM 式二进制 ABI。

## 3. 为什么暂不发 DLL

C++23 modules 的 DLL 导出比传统头文件库复杂：

1. MSVC 仍需要 `__declspec(dllexport/dllimport)` 控制符号跨 DLL 边界；
2. module interface 的 BMI 与实现版本必须严格匹配，不能作为稳定 ABI 分发；
3. 模板/内联实体、RTTI、异常和分配器边界需要额外的导出策略。

因此当前优先静态库 + `find_package(Aurora)`；DLL 化会作为后续版本单独设计导出宏、
版本化导入库和 ABI 测试，不会在无测试的情况下偷偷打开。

## 4. 质量门禁

- Debug 与 Release 两套 `msvc`/`msvc-release` 构建；
- `ctest` 运行单元测试、模块架构门禁、module smoke、UIA 树、stress、fuzz、memory smoke；
- 安装后在 CI 中用独立 consumer 工程执行 `find_package(Aurora)` + `import aurora;`
  做真实消费者验证；
- 任何新增 `.hpp`/`.cppm` 会被 `tests/check_module_layers.cmake` 拒绝。

## 5. 版本与发布清单

发布前至少执行：

```powershell
cmake --preset msvc
cmake --build --preset msvc
ctest --preset msvc

cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release

cmake --install build/msvc-release --prefix dist
```

并在干净目录中构建 `tests/consumer`，确认安装包不依赖源码树。





