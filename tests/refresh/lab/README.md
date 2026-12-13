# 多页面请求测量

本目录是独立的 Windows 测量工程，不参与 SDK 安装。需要项目所用的 MSVC、Ninja、CMake 以及可导入 `psutil` 的 Python。`client` 只链接 `Aurora::network`。`pages` 使用设备管理器的窗口、表格和刷新入口。请在仓库根目录执行，下例使用已解压的本地 SDK。

```powershell
$prefix = (Resolve-Path 'build/p30/sdk30/aurora-ui-0.8.0-win64/lib/cmake/Aurora').Path
$lab = 'tests/refresh/lab'
$work = "build/lab-$([guid]::NewGuid().ToString('N').Substring(0,8))"
cmake -S $lab -B "$work/bin" -G Ninja "-DAurora_DIR=$prefix" "-DCMAKE_TOOLCHAIN_FILE=$pwd/cmake/msvc-toolchain.cmake" -DCMAKE_BUILD_TYPE=Release
cmake --build "$work/bin" --parallel 4
python -B "$lab/observe.py" "$work/bin" "$work/main" manual manual-dual sync async single dual
python -B "$lab/observe.py" "$work/bin" "$work/isolation" fixed fixed-threaded rotate rotate-threaded
python -B "$lab/summarize.py" "$work/main" "$work/isolation" -o "$work/rounds.csv"
```

每个模式独占一个客户端进程和一个 Python 父进程。列出多个模式会并行运行，分别记录 `progress.log` 与 `resources.csv`。每个输出子目录应为空。服务只监听 `127.0.0.1`。每秒连续做三次操作，然后等到下一秒，每次至多一项在途。这组测量用于跟踪回收，不代表并发压力或饱和吞吐量。

| 模式 | 请求与页面 |
|---|---|
| `manual` | 每秒刷新详情三次，取消第二次。无网络。 |
| `manual-dual` | 详情、打开告警、第 2 页。除首次初始化外取消详情请求。每秒关闭告警并解除设备绑定。 |
| `sync` / `async` | 固定调用线程发送同步请求，或异步发送后在无界面线程等待。均接收两个字节的 `72`。 |
| `single` | 真实 HTTP 与详情绑定、渲染、解绑。 |
| `dual` | 详情、打开告警、刷新告警。两次告警均返回 `1`、换行及 `id72,high,Overload`。每秒渲染、关闭告警、解除设备绑定。 |
| `fixed` / `rotate` | 同 `single`，每次从管道获取服务端口。前者复用监听套接字，后者每次重新绑定临时端口。操作系统可能再次分配相同数字。 |
| 带 `-threaded` 的端口实验 | 保持端口策略，单独改变服务端线程策略，每个请求新建处理线程。端口发给客户端后，跨空闲期一直保留到有连接为止。 |

默认预热 120 秒，随后做五轮 120 秒工作与 120 秒空闲。运行期每秒、空闲期每 30 秒采样。最后两次空闲采样都必须达到预期的请求数、完成数、回调数，句柄弱引用和残留页面订阅归零。`summarize.py` 对每轮最后两点求均值。若最后三轮连续上涨，且第五轮较第二轮增加超过 1 MiB 私有提交量、8 个句柄或 2 个线程，输出 `review` 并以非零状态退出。单独检查客户端与服务端。出现标记时保留原始数据，换序复测，再分析原因。

```powershell
python -B "$lab/observe.py" "$work/bin" "$work/quick" rotate rotate-threaded --unit 12 --cycles 2
python -B "$lab/observe.py" "$work/bin" "$work/peaks" manual manual-dual sync async single dual --cycles 1 --events
```

短测使用不同的时间表，不送入五轮统计。`--events` 会另外写入 `events.csv`，在同步发送前、异步句柄返回后或受控结果创建时采样，操作结束再采样。枚举线程有开销，请单独执行这组实验，避免与常规时延合并。事件采样得到的是观测峰值，不能推出整个进程的绝对峰值。启动与完成不提供工作线程退出时刻。另见[受控投递测试](../faults.inc)、[竞争与长测](../dual.inc)和[验收报告](../../../docs/85-P30-验收报告.md)。

## 重放历史测量

本轮观察到时延采样数组随操作数扩容。当前版本在预热前按完整时间表一次预留空间。要重放报告中的原始测量，可使用 `3377297` 的 `profile.cpp` 配合 `b090402` 的 `observe.py`。需带启动、完成采样的对照使用 `b090402` 的整个测量目录。原包示例、独立队列、分配跟踪程序及各自的输出位置见本机 `build/p30-final/README.md`。
