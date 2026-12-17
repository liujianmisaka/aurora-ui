# Aurora UI 0.8 开发工具包

准备 Windows x64、Visual Studio 的 MSVC C++ 工具和标准库模块、Windows SDK、Ninja、CMake 4.2 和 PowerShell 7。把开发工具包和同一批次的 SDK ZIP 分别解压。以下命令从开发工具包根目录执行，SDK 根目录与工具包根目录相邻。路径允许中文和空格。

从可信渠道取得完整的 40 位提交号，赋给 `$commit`。确认工具包本身的 SHA-256 后，令 `$batch` 指向原始交付目录。该目录应包括清单、SBOM、SDK、工具和两个便携 ZIP。先检查再解压 SDK。库批次单独使用 `library-manifest.json` 和 `library`。

```powershell
./scripts/check-release.ps1 -Manifest "$batch/release-manifest.json" -PackageDir $batch -ExpectedKind release -ExpectedCommit $commit -ExpectedWebView ON
```

## 从空目录创建桌面应用

在工具包根目录执行。窗口打开后可修改阈值，保存后退出，再执行最后一条命令。`publish` 仅生成本机文件。

```powershell
$prefix = (Resolve-Path ../aurora-ui-0.8.0-win64).Path
$project = Join-Path (Split-Path $PWD -Parent) '我的应用/Device Settings'
./aurora.ps1 doctor -Sdk $prefix
./aurora.ps1 new -Project $project -Template desktop -Sdk $prefix
./aurora.ps1 build -Project $project
./bin/designer_editor.exe --form "$project/form.aurora.ui" --schema-dir "$project/out/Release/schema"
./aurora.ps1 run -Project $project
./aurora.ps1 publish -Project $project
```

首次构建生成 `out/Release/schema`。请先构建，再用设计器或扩展打开表单。`new` 只写入空目录，创建的工程包含控件源码和中文操作说明。把 `dist/settings-win64.zip` 交给使用者，完整解压后启动 `settings.exe`。可用 `Get-FileHash` 核对同目录的 `.sha256`。压缩包不包含用户设置。

- 加 `-Config Debug` 调试应用时，脚本用 RelWithDebInfo、`/Zi /Od` 和发布 SDK 对应的 `/MD`，输出在 `out/Debug`。框架源码的 Debug 构建单独测试。发布只接受 Release。
- 本机 SDK 路径在 `.aurora.local.json`，可以用 `-Sdk` 单次覆盖。搬家后核对该文件与 `.vscode/settings.json`。工具包会核对核心、UI 库与资源接口的摘要，完整性仍以已核验的交付清单为准。缺少 dumpbin 或可分发运行库时可以构建，发布前须安装匹配的 MSVC x64 组件。
- 工程以 `aurora-app.json` 指定 CMake 可执行目标、资源、额外 DLL 和无交互自测参数。要求构建根目录输出同名 EXE。资源路径相对该目录，保留子目录，DLL 放在 EXE 旁。脚本扫描导入依赖，动态加载的文件需显式声明。其他工程可去掉设置页特有的保存重启参数，保留自己的 `smokeArgs`。构建、依赖或解压自测失败时保留上次成功的发布结果。请勿在 `dist` 生成目录存放个人文件。

## 手动构建已有示例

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

交互运行时去掉 `--self-test`。监控程序每秒模拟一次采样，设置程序支持输入 0 至 100 的阈值和 Ctrl+Z 撤销。两者均从 EXE 旁的 `resources/form.aurora.ui` 读取表单。编辑源码表单后重新构建。手动构建时把 `controls`、`support` 与两个应用目录保持为同级。`controls/registry.cpp` 中的注册信息同时服务真实控件和构建后导出的第三版描述。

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

## 设备目录与表单编辑

在工具包根目录使用与上文相同的 `$prefix`，另选空项目目录。

```powershell
$devices = Join-Path (Split-Path $PWD -Parent) '我的应用/设备目录'
./aurora.ps1 new -Template devices -Sdk $prefix -Project $devices
./aurora.ps1 build -Project $devices -Config Debug
./aurora.ps1 run -Project $devices -Config Debug -SelfTest
./aurora.ps1 publish -Project $devices
```

主界面和编辑框分别在 `main.aurora.ui`、`edit.aurora.ui`。用设计器选中列表、表格、菜单或工具栏，打开 Options、Columns、Menus 或 Actions。Run View 下点 Data 查看示例字段与命令。真实数据由应用处理，交互运行请去掉 `-SelfTest`。应用在 `%LOCALAPPDATA%/AuroraDevices/devices.txt` 保存数据，可用 `AURORA_SETTINGS_DIR` 更改位置。应用或删除记录会直接保存。便携包在 `dist/devices-win64.zip`。

## 开发和复用控件库

在工具包根目录，沿用上面的 `$prefix` 和已创建的 `$devices`。手动复制模板时保留与应用同级的 `controls` 和 `support`，用 `new` 则会自动复制到应用内。

```powershell
$library = Join-Path (Split-Path $PWD -Parent) '我的应用/设备控件'
./aurora.ps1 new -Template controls -Project $library -Sdk $prefix
./aurora.ps1 pack -Project $library
./aurora.ps1 run -Project $library -SelfTest
./bin/designer_editor.exe --form "$library/examples/pair.aurora.ui" --schema-dir "$library/out/Release/schema" --controls-source "$library/forms" --preview-host "$library/out/Release/control_preview.exe"
./aurora.ps1 add-controls -Project $devices -Package "$library/dist/DeviceControls-1.0.0.zip"
./aurora.ps1 publish -Project $devices
./aurora.ps1 remove-controls -Project $devices -Package DeviceControls
./aurora.ps1 build -Project $devices
```

`desktop`、`devices` 和 `monitor` 已接入 DeviceControls。添加同名新版本再构建即可升级，移除后重建会使用项目自带的源码。控件 ZIP 包含源码、描述、表单和 CMake 脚本。只使用可信来源并核验摘要。预览会执行同一用户权限下的程序，省略 `--preview-host` 可只使用静态描述。工具箱中的 Render 显示快照，Live preview 打开交互窗口。

## 完整设备管理应用

用 `./aurora.ps1 new -Template device-manager -Sdk $prefix -Project $project` 创建新工程。选择一个新的空目录。使用 `build`、`run` 和 `publish` 构建、操作及生成 DeviceManager-win64.zip。设备树、表格、分组、设置和模拟读数共用独立的 DeviceControls。参见工具包内的 `templates/device_manager/README.md` 或生成工程根目录的操作说明。模拟模式无需接入实际设备。

## 工程设计器

在工具包根目录运行 `./bin/designer_editor.exe`，点底部 Project。Folder 填新工程目录，SDK 选择解压后的 SDK 根目录（或用 SDK... 选择 lib/cmake/Aurora/AuroraConfig.cmake），选择模板后点 Create。Build 成功后双击表单。已有工程可用 Browse 选择 aurora-app.json 再点 Open。设计器从工具包启动 PowerShell 7，构建会执行工程脚本，请只构建可信工程。

应用模板（desktop、device-manager、devices、monitor）提供 aurora.resources。新表单和图片用 Project 添加。资源名使用英文字母开头，后接英文字母、数字、下划线或短横线。目录可以含中文和空格。构建时自动校验表单、复制资源到 resources，发布时同步收集。旧工程的固定资源仍由原有规则维护。设备管理器的六份业务表单全部由清单管理。

Ctrl 单击同一容器内的控件可批改公共属性，Arrange 提供等间距、同尺寸、吸附开关、焦点顺序和命令引用。Publish 需选择 Release，ZIP folder 打开交付目录。已有工程继续支持命令行构建。
