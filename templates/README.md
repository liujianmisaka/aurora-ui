# Aurora UI 0.8 开发工具包

准备 Windows x64、Visual Studio 的 MSVC C++ 工具和标准库模块、Windows SDK、Ninja、CMake 4.2 和 PowerShell 7。把开发工具包和同一批次的 SDK ZIP 分别解压。以下命令从开发工具包根目录执行，SDK 根目录与工具包根目录相邻。路径允许中文和空格。

从可信渠道取得完整的 40 位提交号，赋给 `$commit`。确认工具包本身的 SHA-256 后，令 `$batch` 指向原始交付目录。该目录应包括清单、SBOM、SDK、工具和两个便携 ZIP。先检查再解压 SDK。库批次单独使用 `library-manifest.json` 和 `library`。

```powershell
./scripts/check-release.ps1 -Manifest "$batch/release-manifest.json" -PackageDir $batch -ExpectedKind release -ExpectedCommit $commit -ExpectedWebView ON
```

编译并启动示例。

```powershell
$prefix = (Resolve-Path ../aurora-ui-0.8.0-win64).Path
foreach ($app in 'minimal','monitor','settings') {
    cmake -S "templates/$app" -B "out/$app" -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/msvc-toolchain.cmake" "-DCMAKE_PREFIX_PATH=$prefix" -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE) {throw "configure $app"}
    cmake --build "out/$app" --parallel 6
    if ($LASTEXITCODE) {throw "build $app"}
}
./out/minimal/hello.exe --self-test
Push-Location out/monitor
try { ./monitor.exe --self-test } finally { Pop-Location }
Push-Location out/settings
try { ./settings.exe --self-test } finally { Pop-Location }
```

交互运行时去掉 `--self-test`。监控程序每秒模拟一次采样，设置程序支持输入 0 至 100 的阈值和 Ctrl+Z 撤销。两者均从当前目录读取 `form.aurora.ui`。编辑模板表单后重新构建。把 `controls` 与两个应用目录保持为同级。`device.controls.ixx` 中的注册信息同时服务真实控件和构建后导出的 `schema/gauge.aurora.schema`。

在 VS Code 选择“开发人员: 从位置安装扩展”并选择工具包中的 `vscode` 目录，或用 `code --extensionDevelopmentPath="$PWD/vscode" "$PWD"` 打开开发宿主。不要同时启用旧轻量版。在以工具包为根的受信工作区设置 `aurora.toolsDirectory` 为 `bin`，`aurora.schemaDirectory` 为 `out/monitor/schema`，两个工程共用这一份描述。更改描述文件后执行 `Aurora: Restart Language Server`。设计器显示元数据占位控件。工具不加载应用 DLL。

```powershell
./bin/resource_compiler.exe --validate templates/settings/form.aurora.ui --schema-dir out/monitor/schema
./bin/resource_compiler.exe templates/settings/form.aurora.ui out/settings/form.auroraui --schema-dir out/monitor/schema
./bin/designer_preview.exe --form templates/settings/form.aurora.ui --schema-dir out/monitor/schema --screenshot out/settings/check.png
```

| 现象 | 检查与恢复 |
|---|---|
| CMake 不支持 `import std` | 检查 CMake 4.2、MSVC 标准库模块、Windows SDK、Ninja 和工具链文件 |
| 缺少 `Aurora::ui` 或版本不相容 | 核对 `Aurora_DIR` 指向该 SDK 的 `lib/cmake/Aurora`，将 0.7 请求迁至 0.8.0，使用全新构建目录重编所有模块 |
| 未知控件、重复类型 | 先生成描述，确认只选择一个 schema 目录，清除重复描述后重启语言服务 |
| 浏览器不可用 | WebView2 SDK 开关决定是否带加载器，目标机仍需安装 WebView2 Runtime |
| 工具启动失败 | 核对工具目录下四个 exe 和随附的运行库，查阅 Aurora UI 输出窗口 |

安装脚本需要上述编译工具和可交互的 Windows 会话。使用可信的同批清单，先核对交付方提供的完整提交号与哈希。`scripts/aurora-pkg.ps1 install <ZIP> <新前缀> -Manifest <清单> -ExpectedCommit <提交>` 会在目标卷编译试运行。`list`、`rollback`、`recover`、`remove` 后面只需前缀。每次升级保留上一份不同的 SDK。旧 JSON 记录缺少源路径时加 `-LegacyZip <原始ZIP>`。如缺少原包和可信清单，请保留旧目录并选新前缀。恢复后检查提示中的诊断备份，确认无须保留再自行清理。
