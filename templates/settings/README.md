# 阈值设置工程

工具包中的 `aurora.ps1` 可从任意目录运行。传入 `-Project` 指向本目录。第一次先执行 `build`。`run` 会重新构建，`run -SelfTest` 使用隔离数据，`publish` 生成本地便携 ZIP。直接使用 CMake 时请参照工具包根目录的说明并构建默认目标。

## 用设计器添加容器

1. 用 `--form` 打开工程中的 `form.aurora.ui`，`--schema-dir` 指向 `out/Release/schema`。选树的 root，点 Add Panel，再在画布左上区域点一下。
2. 选新 Panel，将 name、x、y、width、height 设为 `thresholdPanel`、24、54、380、92。选 vertical 并点 Set layout。树中选 Panel 后可放置或粘贴子项。名称冲突时副本会加编号。
3. 选 reading，点 Move into...，再从右侧树中选 thresholdPanel。对 editor 重复这一步。一次 Undo 撤销一次移动，Redo 恢复。选 heading 修改 text。保存、重开检查顺序及绑定。编辑画布简化显示布局，实际尺寸以 Run View 和应用为准。
4. `form.aurora.ui.preview` 只提供预览样例，Gauge 用标签占位，命令只显示事件名。运行 `run` 查看真实仪表。输入 125 应提示越界，输入 80 后可通过 Undo 或 Ctrl+Z 回退。输入 85 并 Save，重新启动仍应为 85。Cancel 恢复最后保存值。

## 文件和诊断

- 源表单由设计器编辑。编译后读取 EXE 旁 `resources/form.aurora.ui`。切勿直接编辑构建产物。全量复制整个 ZIP，不能只复制 EXE。
- 运行配置默认在 `%LOCALAPPDATA%/AuroraDeviceSettings/settings.ini`。修改为自己的应用标识后再分发。测试可用 `AURORA_SETTINGS_DIR` 指定独立绝对目录。损坏时先备份，再恢复有效值或移走损坏文件。写入失败保留上一次成功保存的值。
- 输入框用 `@{percent}` 双向绑定，仪表用 `${percent}` 单向读取。字段初始化、命令实现和保存逻辑见 `main.cpp`，控件范围见 `device.controls.ixx`。缺少字段、控件名错误或命令未注册时检查控制台输出。
- 出现未知控件时确认已生成 `schema/gauge.aurora.schema`，VS Code 扩展使用同一配置目录并重启语言服务。范围描述需要支持 AuroraSchema 2 的工具。版本 1 描述只包含类型。
- 切换 SDK 请同时切换配套工具包和本机路径。遇到构建目录归属冲突时保留旧目录，换一个空目录重建。发布失败时从诊断中的首个缺失文件或错误属性开始检查。
