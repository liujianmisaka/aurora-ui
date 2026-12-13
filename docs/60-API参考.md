# 60 · API 参考（库消费入口）

> 面向使用 `find_package(Aurora)` 的消费者。稳定性分级与兼容承诺见
> [docs/55](55-API稳定性与兼容策略.md)，支持矩阵见 [docs/56](56-P17-支持矩阵.md)。

## 1. 模块

| 模块 | 导入 | 稳定性 |
|---|---|---|
| facade | `import aurora;` | Stable |
| core | `import aurora.core;` | Stable |
| models | `import aurora.models;` | Stable |
| ui | `import aurora.ui;` | Stable |
| network | `import aurora.network;` | Preview |
| data | `import aurora.data;` | Preview |
| media | `import aurora.media;` | Preview |
| com | `import aurora.com;` | Preview |
| webview | `import aurora.webview;` | Preview |
| C ABI | `import aurora.abi;` | Stable |

## 2. 核心类型（core）

- `Point` / `Size` / `Rect` / `Insets`：DIP 几何；
- `Color` / `FontWeight`；
- `TextAlignment` / `TextDirection`；
- `Result<T>` / `Status` / `Error` / `ErrorCode`；
- `Signal<...>` / `Connection` / `ScopedConnection`；
- `Timer` / `Animation` / `Easing`；
- `Translator` / `tr()`；
- `TrayIcon`（通知区图标，信号 `clicked` / `doubleClicked` / `rightClicked`）。

## 3. 应用与窗口（ui）

`Font` 属于 `aurora.ui:paint`，`ColorRole` 属于 `aurora.ui:theme`。应用导入 `aurora.ui` 或聚合入口 `aurora` 即可使用。

```cpp
import aurora;

int main() {
    aurora::Application app("MyApp");
    aurora::Window window({.title = "MyApp", .size = {900.0f, 640.0f}});
    auto& label = window.content().emplaceChild<aurora::Label>("Hello");
    label.setGeometry({20, 20, 200, 32});
    window.show();
    return app.run();
}
```

该示例与 [升级消费测试](../tests/consumer_upgrade/main.cpp) 同步。自动化构建额外投递可见性断言，随后关闭窗口，验证消息循环退出。

常用：

- `Application`：单实例、消息循环、`post`、`processEvents`、主题；
- `Window`：顶层窗口、DPI、`renderToImage`、`saveScreenshot`、`print`、UIA；
- `Widget`：树、几何、可见性、焦点、事件、`update`、`deleteLater`；
- `Painter`：GDI+ 绘制、文本、图片、Path、渐变；
- `Theme` / `StyleSheet`：亮/暗/高对比度；
- `WindowOptions`：`direct2d_text`、`d2d_present`、`dxgi_present`、`d2d_widgets`。

## 4. 布局与控件（ui）

布局：

- `BoxLayout` / `GridLayout` / `FlowLayout`；
- `Widget::setLayout<T>`、`layoutStretch`、`layoutAlignment`、边距。

基础控件：

- `Panel`、`Label`、`Button`、`CheckBox`、`RadioButton`；
- `ProgressBar`、`Slider`、`GroupBox`、`Separator`、`Spacer`、`StatusBar`；
- `ToolBar`、`MenuBar`、`Ribbon`、`TabView`。

文本与滚动：

- `TextBox`、`TextArea`、`RichTextLabel`、`RichTextEditor`；
- `ScrollBar`、`ScrollView`、`ListBox`、`ComboBox`。

模型与树表：

- `ItemModel`、`SortFilterProxyModel`、`ItemSelectionModel`、`asItemModel`、`asTableModel`；
- `TableModel`、`FilteredTableModel`、`PagedTableModel`、`TableView`；
- `TreeNode`、`TreeView`。

对话框与日期：

- `Dialog`、`MessageDialog`、`FileDialog`、`PrintPreviewDialog`；
- `DatePicker`、`DateRangePicker`。

P16 新增/增强：

- `PropertyGrid`：可编辑属性表，支持 bool/choice/内联文本编辑；
- `Notification`：内置通知条；
- `Toast`：瞬时通知卡，支持 action/timeout；
- `DockContainer`：四向停靠 + Fill + 分隔条拖动；
- `Wizard`、`WizardPage`。

## 5. 诊断与错误

- 可恢复错误返回 `Result<T>` / `Status`；
- 构造期致命错误抛 `std::runtime_error`；
- `Error::win32` / `win32ErrorMessage`；
- `Application::post` 可跨线程投递到 UI 线程；
- 异步 HTTP 在创建请求时捕获调度目标。结果可读、通知入队与回调开始分开判断。取消不会撤回已开始的回调。见[异步 HTTP 与取消](#p29-异步-http-与取消)。

## 6. 生命周期约定

- Widget 树由父 `unique_ptr` 拥有；
- `Window` / `Widget` / `Application` / `Timer` 不可拷贝；
- `Signal::connect` 返回 `Connection`；RAII 用 `ScopedConnection`；
- 在信号回调内销毁自身使用 `deleteLater()`；
- 动画对象必须比 Widget 活得久（或由 Widget 持有）；
- 主题/DPI 变化会在 paint 时重新解析角色色。

## 7. 可选模块

### network

`HttpClient`（同步/异步）、`HttpRequestHandle`、`WebSocket`、代理/超时/重定向。

### data

`SqliteDatabase`：打开/执行/查询/事务；错误通过 `Result` 返回。

### media

`AudioPlayer`、`VideoPlayer`：打开失败通过 `lastError()` 暴露；设备/编解码缺失不应崩溃。

### com

`ComApartment`、`OleAutomation`；COM/OLE 边界。

### webview

`WebView` 控件的 SDK 在库构建时可选。浏览器应用需在 EXE 旁放置包内 Loader，并安装 Runtime。缺失依赖时 `isAvailable()` 为 false，创建控制器成功后 `isReady()` 才为 true。详见 [安装说明](07-ABI与发布.md)。

## 8. C ABI

```cpp
import aurora.abi;
if (!aurora::abi::aurora_abi_compatible(2)) { /* reject */ }
```

稳定边界：版本、兼容性、shared 标记、插件 ABI。不依赖 C++ module 实现。

## 9. 消费者示例

- `tests/consumer_minimal`：facade；
- `tests/consumer_components`：core + ui；
- `tests/consumer_abi` 验证 C ABI，`consumer_upgrade` 验证版本协商、窗口和截图，`consumer_webview` 验证控制器和缺少依赖时的行为。

## 10. 变更检查

修改公共 module 后：

```powershell
.\scripts\api-baseline.ps1 -Update
```

并人工评审 `cmake/api-baseline.txt` diff。

## P19 扩展接口

| 需求 | 入口 | 最小示例或回归 |
|---|---|---|
| 无窗口处理表格 | `Aurora::models`、`ItemSelectionModel` | [模型消费](../tests/consumer_models/main.cpp) |
| 注册 UI 节点及属性 | `UiRegistry::registerType`、`UiDesigner` | [控件消费](../tests/consumer_extensions/main.cpp) |
| 向 UIA 提供操作 | `Widget::accessibility()`、`AccessibleInfo`、`AccessibleRange` | [真实 UIA 客户端](../tests/test_uia.cpp) |
| 查询呈现结果与回退 | `Window::setPresentationBackend`、`presentationInfo`、`resetPresentationResources` | [窗口测试](../tests/test_window.cpp) |
| 限定服务生命周期 | `Plugin::services()`、`ServiceRegistry::registerService<T>`、`resolve<T>` | [插件测试](../tests/test_settings.cpp) |

[设计、用法和兼容边界](63-P19-模块化与可扩展性计划.md)列出了回调的有效期、通知顺序和失败行为。

## P20 至 P24 开发接口

| 需求 | 入口 | 使用说明 |
|---|---|---|
| 按记录进行编辑和撤销 | `ItemModel::rowKey`、`UiRegistry::buildLive`、`UiBindingContext`、`CommandRouter`、`UndoStack` | [数据与应用](67-P20-数据与应用架构.md) |
| 分组、属性校验、工作区 | `GroupedItemModel`、`PropertyGrid::setEditorFactory`、`DockContainer::restoreLayout`、`DocumentWorkspace` | [桌面控件](68-P21-桌面控件与工作区.md) |
| 字素与混排 | `graphemeBoundaries`、`TextLayout`、`RichTextEditor::setParagraphs` | [文本偏移与单位](69-P22-文本与国际化.md) |
| 接入设计工具 | `desktopRegistry` 需 `import aurora;`，`UiRegistry::exportSchema`、`discoverSchemas`、`UiDesigner::bindEvent`、`inspectWidgetTree` 在 UI 层 | [工具和目录](70-P23-设计器与开发工具.md) |
| 缓存重复绘制 | `DisplayList::replay`、`PaintLayer::draw`、`Window::presentationInfo`、`Application::animationTimerActive` | [渲染与测量](71-P24-渲染与性能.md) |

## P25 应用侧控件包

[独立模块](../templates/controls/device.controls.ixx)通过 `Aurora::core` 和 `Aurora::ui` 链接。调用 `UiRegistry::registerType` 声明工厂和数值属性，用 `registerBinding` 注册数据写入与校验，再用 `exportSchema` 导出同源属性描述。[监控](../templates/monitor/main.cpp)和[设置](../templates/settings/main.cpp)分别配置 CMake，运行时共用这一套注册代码。工具只读取元数据。详见[构建、调试与迁移](../templates/README.md)。

## P26 表格滚动与编辑

- `TableView::cellBounds(row, column)` 接受模型列索引。`rowRect` 与 `cellBounds` 返回有效项在表格内的逻辑位置。滚动出视口或被固定列遮挡时矩形仍可非空。无效行列返回空矩形。
- 滚动、改宽和调整列顺序会重新定位编辑器。完全离屏时先隐藏，返回后仍可继续输入。切换模型、刷新结构或收到当前编辑单元格的数据变化通知会结束该次编辑且不写入草稿。应用应及时发出模型通知。自定义编辑器使用创建时收到的提交或取消回调，编辑结束后旧回调失效。
- 默认绘制只读取脏区内需要显示的内容。自定义 `ItemDelegate` 或 `CellPainter` 仍可能收到相邻行的绘制请求，以保留跨行绘制效果。冻结区与可滚动区各自裁剪。参见[表格回归用例](../tests/test_table_viewport.cpp)。

## P27 数据变化后的表格与记录

- `TableView::cellEdited(row, column, value)` 报告写入前的视图行号和模型列号，均从 0 开始。`setData` 可同步触发排序或过滤。例如第 2 行写入后移至第 1 行或被隐藏，信号中的行号仍是 2。需要刷新详情时，应在编辑前保存数据集上下文与 `rowKey`，确认仍是原数据集后用 `rowForKey` 查询。返回 −1 时解除当前详情绑定。不要按信号行号再次写入或取详情。
- 同一数据集内的排序允许按键重定位多选起点。`notifyReset()` 会清空当前项和选区，共享选择的各表下次 Shift 点击仅选中目标行。重置前的编辑草稿不能继续提交。
- UI Automation 的行和单元格在模型替换、重置、结构变化或全量刷新后应重新查询。仅滚动或移动显示列时，原引用继续指向原记录和模型列。离屏与元素失效分别处理。焦点回调若切换了数据源，旧元素不能继续选中新行。
- `editItem` 的重放条件和旧版模型的限制见[记录身份与变更](67-P20-数据与应用架构.md)。可运行[模型与编辑用例](../tests/test_identity.cpp)和[自动化用例](../tests/test_uia.cpp)核对。

## P28 事件处理与模态窗口

| 行为 | P27 观察 | P28 约定与迁移 |
|---|---|---|
| `deleteLater()` | 内层消息循环可能在原回调返回前删除控件 | 有父控件时请求延迟删除，重复请求合并。当前受保护的最外层分发或信号返回后，等待后续消息处理再销毁。不要在调用后继续跨事件保存裸指针 |
| 所有权转移 | 旧请求可能删除重新挂载的对象，也可能阻止再次请求 | 无父时调用无效。`takeChild` 取消被取出控件的待删除请求。若要在新父对象下删除，挂载之后重新请求。即使挂回原父对象也遵循此规则 |
| `Application::post` | A 打开模态框时，同批任务 B 可能一直等到 A 返回 | 普通任务按入队顺序开始，嵌套循环可以执行后续任务。A 尚未返回时 B 可以开始执行。若 B 必须等到对话框关闭，请在 `exec` 返回之后再投递 B |
| 退出和模态 | 手动处理消息可能取走外层循环需要的退出请求，内层模态框可能过早启用共同的所属窗口 | 在 UI 线程调用 `quit(code)`。退出请求传给所有活动循环，`run()` 返回原退出码并发一次 `aboutToQuit`。单独使用 `processEvents()` 时由 `exitCode()` 读出结果。模态框只恢复自己禁用的窗口 |

```cpp
auto owned = oldPanel.takeChild(child);
if (owned) {
    auto& attached = newPanel.addChild(std::move(owned));
    if (removeAfterMove) attached.deleteLater();
}
```

`post` 需要存活的应用。后台线程仅投递普通任务，接收者在 UI 线程核对弱引用与记录身份。`Signal` 仍按单线程使用。控件延迟删除与普通任务的可执行时刻不同，不能靠先投递删除来推断后续回调中的对象是否存在。正在执行回调时，避免直接释放目标或其祖先。

## P29 异步 HTTP 与取消

`HttpClient::sendAsync` 返回一个 `std::shared_ptr<HttpRequestHandle>`。[工作线程](../src/network/http_async.cpp)保存一次结果，并唤醒所有等待者，再尝试投递通知。`isFinished()` 表示结果已保存，`result()` 在保存前返回空值。`wait()` 等待同一个结果，可能在通知入队之前返回。收到响应不保证 HTTP 成功，已有 `HttpResponse` 时仍需检查 `ok()`。

| 调用 `cancel()` 的时点 | `wait()` 与 `result()` | `completed` |
|---|---|---|
| 工作线程在发送前或发送返回后观察到取消 | 保存 `InvalidArgument` 错误，消息为 `request cancelled` | 抑制 |
| 工作线程最后一次结果检查已通过，通知尚未开始，含通知已入队 | 保留该次发送的结果，成功结果可与 `isCancelled() == true` 并存 | 若投递任务的最后一次检查读到取消标记则抑制 |
| 投递任务已通过发射前的取消检查，含在槽内取消 | 已保存的结果保持不变 | 本次发射继续，重复取消不会重发 |

取消标志可以重复设置。工作线程检查取消与通知任务检查取消是两个独立时点。并发时由各次检查读到的值决定行为。`cancel()` 不会中断进行中的 WinHTTP 调用，也不能撤销服务器已处理的请求。不要把早期取消错误与其他 `InvalidArgument` 一概等同。

**有 UI 时**，在 `Application` 存活且已安装默认调度器时发起请求，在 UI 线程进入下一次消息处理前连接 `completed`，由页面持有 `ScopedConnection`。请求捕获的是创建时的调度目标。模态期间回调也能运行。原应用关闭时任务可以被丢弃，不能依靠回调清理已经关闭的页面。不要阻塞 UI 等待网络。`postToUiThread` 返回成功也无法证明目标已经执行了任务。

**无调度器时**，后台线程可以在 `sendAsync` 返回前就直接发出信号。`Signal` 仍限单线程使用。调用方使用结果接口，避免在另一线程连接或断开这个信号。以下写法用于允许阻塞的无界面线程。

```cpp
import std;
import aurora.network;

int readStatus(aurora::HttpRequest request) {
    auto handle = aurora::HttpClient::sendAsync(std::move(request));
    auto response = handle->wait();
    return response ? response->status_code : -1;
}
```

可运行[独立网络消费者](../tests/consumer_network/main.cpp)、[时序与取消回归](../tests/refresh/main.cpp)和[设备刷新示例](67-P20-数据与应用架构.md#p29-刷新设备负载)。

## P31 自定义控件与表单编辑

应用在 `registerType` 之后调用 `registry.setNumberRange("gauge", "percent", {0, 100})`，向类型的自定义 Number 属性注册一次闭区间。缺失属性、非数值属性、重复范围、非有限或反向端点返回错误。`UiNumberRange::validate(key, value)` 可独立验证实际值。`validateAttribute` 接受绑定表达式，实际值在构建和绑定更新时验证。已建立的绑定保留连接时的约束。

`registry.exportSchema("gauge", 2)` 包含范围。`discoverSchemas` 批量读取 v1 和 v2，遇到错误不提交本批注册。运行时仍用真实工厂，见[独立控件模块](../templates/controls/device.controls.ixx)。

`designer.reparent(path, parent)` 接受从根开始的零基下标路径，将节点追加到 Panel 或 GroupBox，返回移除旧位置后的新路径。同父节点操作不改变顺序，需排序时使用 `reorderNode`。移动根、移入自身或子孙、目标类型不符和路径失效均失败。一次成功移动记录一次撤销。见[回归用例](../tests/test_design_tools.cpp)。

## P30 多页面取消与退出

[设备示例的两个读取入口](67-P20-数据与应用架构.md#p30-设备告警与共享请求)在原有结果接口上协调容量。已启动任务取消后仍占用名额，取得 `result()` 才回收。结果可读、投递线程退出、通知执行与最后一个句柄释放是四个独立观察点。页面关闭会撤销提交资格。应用关闭时原调度器可能丢弃通知，后台操作可继续结束。应用没有等待网络的义务。

`ReadQueue`、`ReadChannel` 和 `AlertPane` 属于示例，不随 `Aurora::network` 提供。单独链接网络模块仍可使用上节的无界面写法。
