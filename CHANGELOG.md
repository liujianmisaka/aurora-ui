# Changelog

## 0.8.0 — 本地候选，未发布

- SDK 版本请求迁移到 0.8.0。保留 SameMinorVersion、C ABI v2、插件描述符 ABI 1。请在干净目录重编译 C++ 消费者。

### P29

- 修复异步 HTTP 结果已经可读、原等待线程仍被调度器阻塞的问题。`wait()` 返回不保证 `completed` 已入队。详见[取消时序](docs/60-API参考.md#p29-异步-http-与取消)。
- [设备管理器](docs/67-P20-数据与应用架构.md#p29-刷新设备负载)新增刷新和取消，支持离线演示与本机 HTTP。切换数据源、本地编辑、取消和后发请求都会使旧响应失效。每个详情刷新入口最多同时运行两项工作，只保留最新的一个待发请求。
- 增加 36 个独立场景，覆盖网络时序、页面绑定、容量和长测入口。公开函数签名与 C ABI 保持不变。见[P29 验收报告](docs/82-P29-验收报告.md)。

### P28

- 修复嵌套事件循环过早销毁按钮和编辑器的问题。无父控件时 `deleteLater()` 无效，`takeChild()` 会取消被取出控件的旧请求。树控件忽略已结束编辑会话的提交。
- 普通任务按入队顺序开始，模态框可收到同批的后续任务。修复手动处理消息丢失退出请求、内层对话框提前启用所属窗口，以及线程消息队列已满时任务滞留的问题。
- 新增 44 个独立的事件场景和 UI Automation 回归。`Widget` 私有布局改变，切换候选包需在空目录重编所有 C++ 消费者和插件。见[迁移说明](docs/55-API稳定性与兼容策略.md)和[P28 验收报告](docs/80-P28-验收报告.md)。

### P27

- 修复换源、显式重置及其同步回调中旧编辑或历史误写同键记录的问题。普通排序仍按键重放。旧模型适配器在 Edit 被拒且模型已通知变化时停止尝试 Display。
- 表格重置后清除 Shift 范围起点。旧 UI Automation 行、单元格引用失效后不能再读取或选中补位记录。`cellEdited` 沿用提交时坐标。
- 设备管理器按当前数据源和设备上下文绑定详情与命令，增加可按种子重放的动态操作自测。
- 与 P26 同为 0.8.0。模型与表格布局有变化，请在空目录重编 C++ 消费者与插件。见[迁移说明](docs/55-API稳定性与兼容策略.md)和[验收及待测环境](docs/78-P27-验收报告.md)。

### P26

- 冻结列与滚动区分别裁剪。排序、命中、编辑器与 UI Automation 采用一致的可见范围。滚出视口时隐藏编辑器，滚回后保留未提交内容。
- 修复激活回调切换模型、旧编辑器延迟提交及校验中重排记录引起的误写。请用新构建目录重编 `TableView` 及其子类，见[迁移说明](docs/55-API稳定性与兼容策略.md)。
- 默认表格绘制跳过未失效的行、列和标题。自定义委托仍可跨行绘制。文字位图缓存按复用情况从 448 项扩至 768 项，保留 32 MiB 像素上限。
- 增加基于 P25 SDK 的实际表格和自绘负载对照。见[指标、回归与待验收环境](docs/76-P26-验收报告.md)。

### P25

- 新的交付清单核对提交、工具链、WebView2 配置、ZIP 内容、SDK、依赖清单、工具和便携包。旧清单不混入新批次。
- 安装前验证 SDK 并试运行，支持 `list`、`rollback`、`recover` 和按文件归属卸载。升级需保留可信的原始 ZIP 或已验证安装记录。
- 独立开发工具包加入最小窗口、监控与设置模板。两个应用共享一份 `gauge` 注册及绑定。VS Code 统一语言服务、保存校验、编译、设计器和预览的控件目录。
- 修复不再派发的信号持续保留已断开回调的问题。断开后立即移除槽，正在执行的回调由快照保护。
- 新增设备管理器长测、四种滚动负载和[验收记录](docs/74-P25-验收报告.md)。

### P20 至 P24

- 增加稳定主键与增量通知、双向绑定、命令和撤销栈。[设备管理器](samples/apps/device_manager/main.cpp)演示跨视图编辑。
- 增加分组表格、多选、延迟树、属性校验与自定义编辑器。支持停靠布局保存与多文档会话。
- 编辑控件使用 Windows ICU 字素边界和 DirectWrite 混排，支持输入法预编辑与富文本段落历史。UI 消费者需链接 Windows SDK 的 `icu.lib`，CMake 目标已携带依赖。
- 编辑器、预览器和语言服务器共享控件与扩展定义。支持布局、命令绑定和运行时检查。
- 新增绘制指令、图层缓存、按需动画和上传统计。文字位图缓存增加条目上限。见[本机三框架比较](docs/71-P24-渲染与性能.md)。
- P20 至 P24 曾沿用 0.7.2 开发版本。C++ 模块和静态消费者需要重新编译，C ABI 保持 v2。未发布到远端。

## 0.7.2 — P19 模块化与可扩展性

- 保留 `import aurora;` 和 `import aurora.ui;`。新增无界面组件 `Aurora::models`，提供表格适配器、排序筛选和共享选择。只读模型拒绝写入时发出 `editRejected`，不再报告成功。
- 新增局部 `UiRegistry`、控件无障碍能力及类型化插件服务。密码框切换后，已获取的 UIA 接口也无法再读取明文。富文本修改样式保留内嵌图片。
- 分离窗口输入、焦点、布局、呈现和绘制缓存。可查询 GDI+、Direct2D、DXGI 的实际呈现路径及回退状态。
- 修正 Windows 语言服务器对标准流重复转换换行的问题，按 UTF-8 字节数校验消息。
- 移除统一私有分区，增加依赖与安装清单检查。静态库消费者需重建模块和程序。C ABI v2 和插件描述符 ABI 1 保持原约定。
- 参见 [P19 计划与迁移](docs/63-P19-模块化与可扩展性计划.md)。

## 0.7.1 — P18 稳定性与发布可靠性

- 修复应用退出后的异步投递、UIA 子树引用失效和属性回调重入。属性表支持自动化读写，Toast 可用键盘激活或拖出取消。
- 文档通过同目录临时文件保存，共享视图同步编辑，关闭页签和清理停靠区会释放对应子树。修复标签翻译键、筛选选择与分页越界。
- 修复换行替换、基本组合符和代理对导航、超大文本光栅裁切。编辑控件绕过静态文字光栅缓存。
- 静态包保留七模块入口和 C ABI v2。重新编译所有 C++ 消费者。WebView2 Loader 需要部署到 EXE 旁，SDK 不再泄漏到导出目标。
- 发布检查增加两种 ZIP 消费、版本和 SBOM 一致性、API 换行检验、截图差异、宽表七次中位数及文档样例。

## 0.7.0 — P16 技术补齐

### Added

- 静态文本光栅缓存（bounded LRU、DPI/主题失效、benchmark A/B 约 73–74% 提升）；
- `Toast` 瞬时通知卡（action、timeout、dismissed）；
- `PropertyGrid` 可编辑能力（bool/choice/内联文本、read-only、valueChanged）；
- `scripts/bench-gate.ps1` 性能阈值；
- `docs/58` P16 计划、`docs/59` 验收、`docs/60` API 参考；
- UIA 映射：PropertyGrid/Toast/Notification/DockContainer。

### Changed

- `DockContainer` / `Notification` / `TrayIcon` / Model 代理 / WebView2 / RichText find-replace 完成验证；
- 版本 `0.6.0` → `0.7.0`；
- 测试 296 用例 / 2,509 checks。

### Compatibility

- 静态库优先；shared DLL 仍 experimental；
- C ABI v2 不变；
- C++ module 仍为源码兼容。

## 0.6.0 — P17 库生产化

### Added

- 公共 API baseline（`cmake/api-baseline.txt`、`scripts/api-baseline.ps1`）；
- `find_package(Aurora CONFIG COMPONENTS ...)` 组件查询；
- `consumer_minimal` / `consumer_components` / `consumer_abi`；
- `scripts/library-gate.ps1` 与 `msvc-library` preset；
- `docs/54` P17 计划、`docs/55` API 策略、`docs/56` 支持矩阵、`docs/57` 验收；
- 安装包 LICENSE。

### Changed

- 版本从 `0.5.0` 进入 `0.6.0`；
- 库定位文档重写：README、docs/07、docs/09；
- 应用/实验示例移入 `samples/`；
- 历史 P0–P17 阶段文档归档到 `docs/archive/`；
- CI 改为 library-gate。

### Removed

- 根目录生成产物：`dist-*`、`gcm.cache`、`compile_commands.json`；
- 库构建/发布链路中的 portable app/MSIX/签名步骤。

### Compatibility

- 静态库优先；1.0 前不承诺 shared DLL C++ ABI；
- C ABI v2 保持不变；
- C++ module 为源码兼容，需要同工具链重建。


