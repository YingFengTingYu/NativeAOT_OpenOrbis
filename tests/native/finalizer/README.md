# 退出时的 pthread 与 TLS 竞态

`race.c` 仅调用 OpenOrbis C 运行库和 libkernel，模拟 .NET 终结器线程的启动顺序。它创建 2 MiB 栈的分离线程，改名后读取、写入并检查 C11 线程局部变量，随后阻塞等待。主线程不会释放工作线程使用的数据。未引入 NativeAOT、手柄或引擎代码。

## 本机复现

使用 PowerShell 7.3 以上版本，激活带 OpenOrbis、LLVM、shadPS4 的 SDK，将 `$runner` 指向检出仓库内带互斥锁的运行器。在探针目录中执行以下命令。

```powershell
. "$Sdk/activate.ps1"
$runner = '../../../eng/run-shadps4.ps1'
./test.ps1 -Runner $runner -Cases handshake -DelayUs 0
./test.ps1 -Runner $runner -Cases early,handshake -DelayUs 0
./test.ps1 -Runner $runner -Cases waitRename,prewarm,handshake,early,renameOnly -DelayUs 2000 -Rounds 2
```

每次测试使用新目录，每轮独立启动同一版本的模拟器。包含竞态的命令在复现故障时会报错。脚本继续收集本批其余案例，最后只要有一次未通过，就以非零状态结束。`artifacts/<时间>/summary.csv` 汇总结果，逐轮的 `result.json`、`guest.log`、`order.log` 和 `user/log/shad_log.txt` 保留原始判定与顺序。若要提取文本证据，运行 `./collect-evidence.ps1 -RunRoot ./artifacts/<时间> -Evidence ./new-evidence` 并使用新的输出目录。

## 模拟器已跑，真机未验证

本机 shadPS4 v.0.21.0 Windows SDL 的[无延迟对照](evidence/no-delay/summary.csv)中，主线程立即返回，访客退出码为 0，[改名在退出之后](evidence/no-delay/early/run-1/order.log)，宿主返回 `0xC0000005`。主线程[等到 TLS 检查完成](evidence/no-delay/handshake/run-1/order.log)后，访客仍为 0，宿主返回预期的 `0x80000003`。竞态受调度影响，单次复现不保证固定顺序。

再把工作线程的启动窗口放大 2 ms，[五组各两次](evidence/summary.csv)的访客退出码均为 0，宿主结果如下。

| 案例 | 主线程退出时机和工作线程操作 | 两轮宿主退出码 | 结果 |
| --- | --- | --- | --- |
| [early](evidence/early/run-1/result.json) | 主线程直接返回，工作线程延迟后改名并首次访问 TLS | `0xC0000005` | 失败 |
| [waitRename](evidence/waitRename/run-1/result.json) | 只等到改名完成，工作线程在改名后延迟再访问 TLS | `0xC0000005` | 失败 |
| [handshake](evidence/handshake/run-1/result.json) | 等到改名和 TLS 检查全部成功再返回 | `0x80000003` | 通过 |
| [renameOnly](evidence/renameOnly/run-1/result.json) | 同 early，取消工作线程显式 TLS 访问 | `0x80000003` | 通过 |
| [prewarm](evidence/prewarm/run-1/result.json) | 同 early，主线程提前执行同一处 TLS 取址指令 | `0x80000003` | 通过 |

只有 handshake 确认了子线程已完成 TLS 读写。其他案例用于观察退出时序，宿主正常结束也无法证明后台操作完成。

## 解释与边界

锁定版本的 [exit](https://github.com/shadps4-emu/shadPS4/blob/11557f2eb60b3b00712c8887c30852de7615d6df/src/core/libraries/kernel/process.cpp#L325-L328) 记录访客退出码。[assert_fail_impl](https://github.com/shadps4-emu/shadPS4/blob/11557f2eb60b3b00712c8887c30852de7615d6df/src/common/assert.cpp#L9-L21) 先移除 [Windows 异常处理器](https://github.com/shadps4-emu/shadPS4/blob/11557f2eb60b3b00712c8887c30852de7615d6df/src/core/signals.cpp#L348-L357)，进入 [Shutdown](https://github.com/shadps4-emu/shadPS4/blob/11557f2eb60b3b00712c8887c30852de7615d6df/src/emulator.cpp#L89-L118)，最后执行 `int3`。本版运行器要求宿主断点码 `0x80000003`，并独立检查访客状态、标识和其他致命错误。

[反汇编](evidence/prewarm/tls.log)显示主、子线程调用同一函数，取址指令为 `movq %fs:0x0, %rax`。shadPS4 在 Windows 上会[改写此类取址指令](https://github.com/shadps4-emu/shadPS4/blob/11557f2eb60b3b00712c8887c30852de7615d6df/src/core/cpu_patches.cpp#L143-L192)，[访问异常处理器](https://github.com/shadps4-emu/shadPS4/blob/11557f2eb60b3b00712c8887c30852de7615d6df/src/core/cpu_patches.cpp#L2651-L2701)可以在首次执行时触发改写。结果符合处理器已移除而后台线程首次执行 TLS 指令的竞态。未采集崩溃指令指针，无法单凭本探针定位托管镜像的具体故障指令。运行时应等待终结器线程完成附加与 TLS 初始化，避免依赖调度时序。
