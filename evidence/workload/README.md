# Windows 系统 workload 验收

测试环境为 Windows x64、.NET SDK 11.0.101、PowerShell 7、OpenOrbis v0.5.4、LLVM-MinGW 18.1.8、shadPS4 v.0.21.0 SDL。使用 `11.0.1-preview.1` ZIP 注册到标准 MSI 安装的 `dotnet`。未修改系统 PATH。真机未验证。

| 检查 | 结果 |
|---|---|
| [普通终端](installed.json) | 系统清单 `openorbis 11.0.1/11.0.100` 与 `libnx`、`vita` 一致。其他 10 个 workload 及版本均保留。普通终端可识别 C# 模板，无需激活独立 SDK |
| [三个社区目标](coexistence.json) | 在同一系统终端分别创建并发布三个模板。Vita 和 libnx 仅检查发布产物，OpenOrbis 还在 shadPS4 启动并退出 0 |
| [模拟器](summary.json) | 14 个项目分别运行 `dotnet new openorbis`、`dotnet publish`。客体均退出 0。每个子目录保留 `guest.log`、`result.json`、`bindings.json` 和 `audit.log` |
| [反例](rejections.json) | 10 项非法配置或未解析符号被拒绝，保留诊断和失败退出码 |
| [隔离安装生命周期](lifecycle.json) | 在含空格路径的独立 .NET 根目录测试损坏包、重复安装、锁住模板导致的卸载回滚、卸载、重装和发布。卸载回滚在隔离目录演练，系统保留已验证的版本 |

进程结束时，固定版本的模拟器在记录客体退出码后以宿主状态 `0x80000003` 结束。运行器要求客体退出码和所有预期标记匹配，无超时或未预期的 Critical。详见 [Smoke](Smoke/result.json) 和[托管输出](Smoke/guest.log)。

对照[独立 SDK](../preview.1/sdk)的同名样例，14 对原始 ELF 仅在应用程序集的 16 字节 MVID 字段有差异。两次编译的项目目录不同。比较脚本从两份输入 DLL 的元数据分别提取 ID，核对差异值和偏移量，并检查其余每个字节。保留原始 SHA-256，不要求跨目录发布的 SELF 散列相同。

使用同一脚本的 `-DotNetRoot` 模式在含空格的文件版 SDK 目录额外发布并运行 14 个样例。[逐项对照](file-root.json)也通过了 ELF 与应用程序集 MVID 核查。

## 复现

在仓库根目录，用新开的普通 PowerShell 7.3 以上终端执行以下命令。先按照[主说明](../../README.md)安装系统 workload。全套测试需要 Python 3.10 以上和 LLVM 18 的 `llvm-objdump` 以检查 GC 安全点和尾调用。仅验证 Hello 和 Smoke 时可以省略二者并传入 `-Probe HelloPS4,Smoke`。

```powershell
$base = 'C:/oo-test'
./eng/install-shadps4.ps1 -Directory "$base/emu"
$emu = "$base/emu/shadPS4.exe"
./eng/test-sdk.ps1 -Installed -Emulator $emu -Objdump 'C:/llvm/bin/llvm-objdump.exe' -Out "$base/system"
./eng/test-rejections.ps1 -Installed -Out "$base/rejections"
pwsh -NoProfile -File ./eng/test-workload-install.ps1 -Out "$base/lifecycle"
```

若还要比较独立安装版，在另一新终端指定已安装的独立 SDK 目录。每次测试使用新的输出目录。

```powershell
$base = 'C:/oo-test'
./eng/test-sdk.ps1 -Sdk "$env:LOCALAPPDATA/NativeAOT_OpenOrbis/11.0.1-preview.1" -Emulator "$base/emu/shadPS4.exe" -Out "$base/isolated"
./eng/compare-workloads.ps1 -Isolated "$base/isolated" -Installed "$base/system" -Out "$base/summary.json"
```
