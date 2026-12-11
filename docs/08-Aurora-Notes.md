# Aurora Notes 便签看板

`samples/apps/sticky_notes` 是用 Aurora UI 实现的一个小型、本地优先便签看板。

## 运行

```powershell
cmake --preset msvc
cmake --build --preset msvc
.\build\msvc\bin\sticky_notes.exe
```

离屏截图（不需要可见窗口）：

```powershell
.\build\msvc\bin\sticky_notes.exe --screenshot build\sticky-shots
# -> build\sticky-shots\sticky-notes.png
```

## 功能

- 三列看板：**Backlog / Doing / Done**
- 点击卡片选中，右侧编辑标题与内容，`Save` 写回
- `+ New note` 新建便签
- 鼠标按住卡片、在另一列释放即可移动；也可用编辑面板的 `←` / `→`
- 每列独立滚轮滚动
- 自动保存到：
  `%APPDATA%\AuroraNotes\board.dat`
- 文件是转义后的行式文本格式，不依赖第三方 JSON 库

## 实现结构

- `Note`：`id`、`column`、`title`、`body`、`accent`
- `KanbanBoard : aurora::Widget`
  - 自绘三列、卡片、选中边框和空列提示
  - 自绘布局使卡片增删不依赖动态子控件，避免在事件回调里销毁控件
  - `mousePressEvent` 选中/开始拖放，`mouseReleaseEvent` 根据目标列移动
  - `wheelEvent` 调整当前列滚动偏移
- `StickyNotesApp`
  - 构建 header + board + editor 的 `BoxLayout`
  - 持有窗口、笔记数据和编辑控件
  - 负责加载/保存、增删改、同步 UI
- 持久化：字段以 `\t` 分隔，文本内 `\t`/`\n`/`\r`/`\\` 转义

## 限制与后续

- 内容编辑使用单个 `TextBox`，当前版本只支持单行正文；多行正文编辑器是下一步。
- 列固定为三列；后续可做成可配置列/新增列。
- 暂无搜索、标签、截止日期、多看板、拖拽预览动画。
- UIA 只使用 Aurora 现有 provider；便签卡片本身还没有独立的 UIA 元素。

