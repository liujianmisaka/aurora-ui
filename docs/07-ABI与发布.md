# 07 · 安装、ABI 与库发布

> P17 起 Aurora 以**库产品**发布：Windows-only、C++23 modules、静态库优先。
> 应用打包、安装器、MSIX、代码签名不属于库发布链路。

## 1. 发布产物

```text
build/<preset>/lib/aurora.lib               facade（core + ui 常用入口）
build/<preset>/lib/aurora_core.lib
build/<preset>/lib/aurora_ui.lib
build/<preset>/lib/aurora_network.lib       Preview
build/<preset>/lib/aurora_data.lib          Preview
build/<preset>/lib/aurora_media.lib         Preview
build/<preset>/lib/aurora_com.lib           Preview
build/<preset>/lib/aurora_webview.lib       Preview
build/<preset>/lib/aurora_abi.lib           稳定 C ABI

安装前缀/
  lib/*.lib
  include/aurora/src/*.ixx                   公共 module + 私有 implementation 分区
  include/aurora/src/abi/abi.ixx
  lib/cmake/Aurora/AuroraConfig.cmake
  lib/cmake/Aurora/AuroraTargets.cmake
```

CPack ZIP：

```text
build/msvc-release/package/aurora-ui-0.8.0-win64.zip
```

## 2. 安装

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
cmake --install build/msvc-release --prefix dist
```

## 3. 消费者

```cmake
cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(App LANGUAGES CXX)
set(CMAKE_CXX_MODULE_STD ON)

find_package(Aurora CONFIG REQUIRED COMPONENTS core ui)
target_link_libraries(app PRIVATE Aurora::core Aurora::ui)
```

```cpp
import aurora.core;
import aurora.ui;
```

Facade：

```cmake
find_package(Aurora CONFIG REQUIRED COMPONENTS aurora)
target_link_libraries(app PRIVATE Aurora::aurora)
```

```cpp
import aurora;
```

稳定 C ABI：

```cmake
find_package(Aurora CONFIG REQUIRED COMPONENTS aurora_abi)
target_link_libraries(app PRIVATE Aurora::aurora_abi)
```

### 仅使用数据模型

在已启用 C++23 模块和 `import std;` 的项目中可以单独使用模型组件。

```cmake
find_package(Aurora 0.8.0 CONFIG REQUIRED COMPONENTS models)
target_link_libraries(app PRIVATE Aurora::models)
```

源文件导入 `aurora.models`。示例见 [consumer_models](../tests/consumer_models/main.cpp)。使用控件时，`Aurora::ui` 已传递链接 models。

## 4. 兼容性承诺

| 层 | 承诺 |
|---|---|
| `aurora.abi` C ABI v2 | 稳定；只增不减；兼容性查询 |
| `aurora.core` / `aurora.models` / `aurora.ui` | 0.8.x 内源码兼容；同 MINOR |
| Preview 组件 | 可能随 MINOR 调整 |
| C++ module BMI / 静态库 | 必须用同一 MSVC/CMake/`_WIN32_WINNT`/`/std:c++latest` 重建 |
| shared DLL | **experimental**；不承诺跨 DLL C++ ABI |

详细策略见 [docs/55-API稳定性与兼容策略.md](55-API稳定性与兼容策略.md)。

## 5. 库发布门禁

```powershell
.\scripts\library-gate.ps1
```

覆盖：

- build；
- 单元测试 + CTest；
- API baseline；
- package；
- install；
- 从 ZIP 分别构建和运行七个基础消费者、监控程序和设置程序。
- 视觉与 Release 性能检查。宽表为预热后七次中位数，其他绘制基准为五批中位数。
- install layout（不得含测试/应用）；
- docs consistency；
- security audit；
- SBOM；
- library manifest + SHA-256。

**不包含**：portable app、MSIX、安装器、代码签名、应用商店。

全量 QA 仍可用：

```powershell
.\scripts\release-gate.ps1
```

但应用相关步骤不属于库发布必需条件。

## 6. shared DLL

`AURORA_BUILD_SHARED=ON` 仅用于 facade/ABI 实验：

- 只导出 facade/ABI 子集；
- C++ module 跨 DLL ABI 不承诺；
- 0.8.0 发布包只含静态库；
- 需要 DLL 形态时应重新设计显式导出层。

## 7. 版本

当前 `0.8.0`：

- CMake `project(VERSION 0.8.0)`；
- 发布字符串 `0.8.0`；
- API baseline：`cmake/api-baseline.txt`；
- 支持矩阵：[docs/56](56-P17-支持矩阵.md)。

## 8. 发布前检查

- [ ] `library-gate.ps1` 通过；
- [ ] API baseline 无未评审变更；
- [ ] 支持矩阵与 CI 一致；
- [ ] README/安装文档命令可复现；
- [ ] ZIP 解压后 consumer 可 `find_package`；
- [ ] 无测试/示例/构建中间物进入安装包；
- [ ] SBOM/manifest 已生成。

## 9. 在另一台机器消费 ZIP

解压后将包含 `lib/cmake/Aurora` 的目录传给 `CMAKE_PREFIX_PATH`。工具链和九个工程可单独复制。`scripts/test-zip-consumers.ps1` 要求 ZIP、`cmake/msvc-toolchain.cmake`、`templates/{controls,monitor,settings}` 与 `tests/consumer_{minimal,components,models,extensions,abi,upgrade,webview}` 目录，使用新构建目录和空 NuGet 配置。示例命令如下。

```powershell
./scripts/test-zip-consumers.ps1 -ZipPath build/msvc-release/package/aurora-ui-0.8.0-win64.zip -Version 0.8.0 -WebView ON
```

构建库时，以 `-DAURORA_ENABLE_WEBVIEW2=OFF` 关闭浏览器支持。默认开启探测，可用 `-DAURORA_WEBVIEW2_ROOT=<SDK>/build/native` 指定 SDK。`Aurora_WEBVIEW2_ENABLED` 表示包内是否启用了实现。仅实现文件使用 SDK 头，加载器函数在运行时解析，不链接导入库。启用时 ZIP 带 `bin/WebView2Loader.dll`。浏览器应用按 [CMake 示例](../tests/consumer_webview/CMakeLists.txt) 把 `Aurora_WEBVIEW2_LOADER` 复制到 EXE 同一目录，目标机另装 WebView2 Runtime。基础 UI 无此运行时要求。静态链接调用方若原先只通过 PATH 查找 Loader，升级后需改为随应用部署。

`library-gate.ps1` 运行静态库检查，`release-gate.ps1` 另测实验 DLL、旧消费脚本与便携应用。两者都会重新打包，请按各自清单核对哈希并单独归档。

## 10. 核对交付批次和管理安装

库与应用验收的正式输入保存在 `build/<preset>/delivery/<完整提交>/<ON或OFF>/<种类及批次>/`。`build/<preset>/library-batch.txt` 和 `release-batch.txt` 指向本机最近一次通过的目录。顶层兼容输出可能由后一次运行更新。归档和分发时保留整个批次，避免混用同名包。应用验收默认复用同一提交的库包。`-Repackage` 会重新生成归档，另存清单并把压缩文件与逐文件哈希的比较写入 `comparison.json`。清单和哈希用于一致性核验，正式签名另行安排。

在含脚本的源码检出中，用独立确认的完整提交号校验，`$batch` 为收到的应用批次目录。库批次指定 `library-manifest.json` 与 `-ExpectedKind library`。

```powershell
./scripts/check-release.ps1 -Manifest "$batch/release-manifest.json" -PackageDir $batch -ExpectedKind release -ExpectedCommit $commit -ExpectedWebView ON
```

源码检出或已解压工具包均可执行下列命令。`$prefix` 为专用安装路径。脚本需要能编译并启动本机 C++ 消费者。普通 `cmake --install` 目录没有归属清单，请另选前缀。

```powershell
$zip = "$batch/aurora-ui-0.8.0-win64.zip"
./scripts/install.ps1 -ZipPath $zip -InstallDir $prefix -Manifest "$batch/release-manifest.json" -ExpectedCommit $commit -Force
./scripts/aurora-pkg.ps1 list $prefix
```

`aurora-pkg.ps1 install <ZIP> <前缀>` 与直接安装共用 `install-manifest.json`。其中保存版本、提交、路径、SHA-256、原始文件和上一版信息。请保留前缀内的 `.aurora-sdk.zip` 和 `.aurora-previous.zip`。脚本会从归档重建文件清单，发现未受管目录、链接、占用或归属冲突时停止。升级前关闭占用 SDK 的程序。安装期间避免其他进程写入前缀。

- `rollback <前缀>` 重新验证上一份不同的包，重新构建并运行探针。重复安装同一个包保留上一版。
- `recover <前缀>` 处理未完成事务。仅在确认上一进程已终止后执行。保留的 `.recovered-…` 目录可能包含表单和用户配置，按本地数据管理。
- `remove <前缀>` 仅移除校验通过的 SDK 和管理记录。保留用户文件。原文本记录需要原始包，旧 JSON 记录可指定 `-LegacyZip`。历史样本在源码树中按固定哈希识别，其他旧安装需提供可信同批清单，无法确认时保留原目录。
