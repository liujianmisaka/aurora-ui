# Aurora Device Manager 1.0

本地设备目录示例。界面上的状态和负载均为模拟值。Test 只校验通信参数，不发送网络请求。

## 构建和交付

在解压后的工具包目录打开 PowerShell 7。使用同一批次的 SDK 和工具包，准备支持 C++23 模块的 MSVC x64、Windows SDK（含 C++/WinRT）、CMake 4.2 或更高版本和 Ninja。以下命令会在工具包旁创建工程，请选择新目录。

```powershell
$sdk = (Resolve-Path ../aurora-ui-0.8.0-win64).Path
$project = Join-Path (Split-Path $PWD -Parent) '设备管理应用'
./aurora.ps1 doctor -Sdk $sdk
./aurora.ps1 new -Template device-manager -Sdk $sdk -Project $project
./aurora.ps1 build -Project $project
./bin/designer_editor.exe --form "$project/forms/main.aurora.ui" --schema-dir "$project/out/Release/schema"
./aurora.ps1 run -Project $project -SelfTest
./aurora.ps1 run -Project $project
./aurora.ps1 publish -Project $project
```

项目自带 DeviceControls。也可以按工具包 README 打包一个可信的独立控件库，用 `./aurora.ps1 add-controls -Project $project -Package $zip` 切换，重建后生效。将 `dist/DeviceManager-win64.zip` 完整解压并启动 `DeviceManager.exe`。部署时保留 resources 和可分发运行库。无需 SDK 或工具包。

## 日常操作

- 选择树中的分组查看下属设备，选中具体设备会清空筛选并定位表格行。双击非阈值列或按 Ctrl+E 编辑设备。Name 和 Address 分别按列搜索，区分大小写。表格中 F2 编辑阈值，Enter 保存，Esc 取消。拖动列标题或 Ctrl+左右键移动阈值列，启用布局恢复后重启保留顺序与宽度。筛选隐藏当前设备后编辑和删除禁用。
- Ctrl+G 新建分组。选中分组后用 Group 菜单修改名称、选择父组或删除空组。Ctrl+N 新建设备。Apply 保存并继续编辑，Esc 丢弃上一次提交之后的改动。Delete 需要确认。
- Ctrl+B 打开批量设置。有明确选中行时仅预勾其中启用的设备，包括被筛选隐藏的选项。没有选中行时预勾可见且启用的设备。状态栏分别显示选中与隐藏数量。View 菜单中 Remove hidden selection 移除主表隐藏选择，对话框中 Remove hidden 只修改本次草稿。按空格展开搜索，输入分组名，回车定位。树中空格勾选或取消整组或单个设备。核对右侧名称、ID 和上方数量。输入 1 至 100 的整数，Preview 预览告警数，Save 或 Enter 保存本批覆盖值。勾选 Restore global default 后保存可恢复继承。Cancel 或 Esc 放弃，不改变全局默认值。
- 在 Simulated load 页查看模拟负载，按 F5 刷新。Ctrl+P 设置模拟周期和告警阈值。View 菜单可重置布局。
- 运行数据默认位于 `%LOCALAPPDATA%/AuroraDeviceManager`，可用 `AURORA_SETTINGS_DIR` 指向其他目录。devices.json 保存设备及分组，settings.json 保存设置，layout.json 保存布局。修改成功前保留现有数据。后续覆盖时生成单份 .bak，异常时先关闭程序并备份故障文件，再将已核验的 .bak 复制回原文件名。
- 将 `AURORA_SETTINGS_DIR` 设为新的目录，使用 `DeviceManager.exe --import <旧版 devices.txt>` 导入 P33/P34 设备记录。已有目录数据时拒绝覆盖。`--inspect` 输出名称。`--rules-test` 单独验证业务规则。`--self-test` 使用内存数据。`--save-test` 仅能在指定的空目录运行，会写入演练数据。

如果预览后设备被删除、修订或切换数据源，提交会被拦截。关闭批量窗口后重新选择并预览。目录文件被其他实例修改时，重新打开应用加载最新内容再操作。保存前比较文件内容，未提供多进程写锁。

## 定制

在 forms 下修改六份表单，保留业务控件名称和命令。表格的七个字段（含 threshold）由 models/directory.ixx 解释，允许按键调序，另支持追加 notes 字段。库的 endpointeditor.aurora.ui 在控件库的 forms 下。修改后重新构建。业务规则见 domain，读写见 storage，弹窗和主界面见 windows。编辑器的 .preview 文件只为设计提供示例字段。

## 在设计器管理工程

从工具包运行 `./bin/designer_editor.exe --project $project`。首次使用先点 Build 生成控件描述，再双击 Forms 下的表单。输入资源名（如 Notes）后点 Dialog + 或 Form +。Import 可引入已有表单或图片。Rename 后检查手写业务代码中的引用，Remove 仅移出清单，可用 Import 重新加入。

设计器维护 `aurora.resources`。构建时检查资源，部署到输出目录，应用按文件名加载，发布时自动带上。业务命令仍由开发者实现。`batch` 命令示范了如何加载图片、读取控件、类型校验、预览、保存与恢复默认。请仅在可信项目上运行构建与发布。
