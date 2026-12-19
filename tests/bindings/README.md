# OpenOrbis 绑定动态验收

先安装包含新版 `OpenOrbis.Bindings` 的独立工作负载和固定版 shadPS4。在仓库根目录用 PowerShell 7.3 以上运行，`$sdk` 指向安装目录。每次指定不存在的新输出目录。

```powershell
./tests/bindings/test-devices.ps1 -Sdk $sdk -Out ./artifacts/devices
./tests/bindings/test-services.ps1 -Sdk $sdk -Out ./artifacts/services
```

[原生对照](Devices/native.c)和[纯 C# 样例](Devices/Program.cs)分别启动，使用相互独立的模拟器用户目录。脚本先验证原生 ELF、导入和调用，再执行 `dotnet new openorbis` 和 `dotnet publish`，检查 PKG、解包、运行，核对 ILC 实际引用的绑定程序集、包和可执行文件哈希。C# 项目只启用不安全代码，无需自定义原生入口、导入声明或链接参数。两条命令都接受 `-ControlOnly` 以便仅重测原生路径。

设备样例用默认关闭的键鼠设置验证断开状态、错误句柄及错误数量，创建专用存档并核对 96 块容量，普通卸载后检查重复卸载报错。不会接管输入，也不会访问已有存档。模拟器自述为 `STUBBED` 或 `DUMMY` 的调用单独标记。备份卸载仅测试错误路径。设备事件、真实存档备份和真机行为均未据此确认。

[服务对照](Services/native.c)和[对应的 C# 代码](Services/Program.cs)执行 39 个导入，覆盖 11 个库。范围包括闰日跨月后的 32 位微秒数、回环地址和合成以太网地址的往返转换、空事件队列超时、HTTP 状态行解析与 URI 编解码、GNM 调度与索引命令编码、Audio3d 默认参数的写入边界、错误与存档对话框的初始化和终止、消息与输入法空闲查询。测试不会向网络发包、向 GPU 提交命令、录音或打开系统对话框。安全区在锁定模拟器中固定为 1，系统事件只验证了空队列错误码。

原生对照曾在 `sceRtcCompareTick` 上发现与常见三路比较函数不同的行为。锁定的 shadPS4 [源码](https://github.com/shadps4-emu/shadPS4/blob/11557f2eb60b3b00712c8887c30852de7615d6df/src/core/libraries/rtc/rtc.cpp)对前者大于后者返回 0，小于等于则返回 1。两条路径都核对两个方向，另直接检查 64 位 tick 差值。此行为仅适用于锁定模拟器。

脚本的 `evidence` 子目录保留精简输出、退出码、实际链接和执行分级。完整模拟器日志可能包含本机信息，留在本地测试目录。静态生成检查见[绑定生成器](../../eng/bindings)及[导入审计](../../eng/bindings-audit)。

## 汇总与复查

下面的命令将两套探针与对应安装包的导入审计合并，要求 Python 3.10 以上。`$pack` 为当前工作负载包内含 `OpenOrbis.Bindings.dll` 的 `bindings` 目录，`$sdkEvidence` 指向同版 `eng/collect-results.ps1` 输出。若只汇总这两个独立项目，可以省略 `--sdk-evidence` 参数。

```powershell
$root = (New-Item -ItemType Directory ./artifacts/binding-results).FullName
Copy-Item "$pack/report.json","$pack/coverage.csv","$pack/coverage.md","$pack/imports.csv" -Destination $root
Copy-Item -Recurse ./artifacts/devices/evidence "$root/devices"
Copy-Item -Recurse ./artifacts/services/evidence "$root/services"
python -B tests/bindings/summarize.py --root $root --sdk-evidence $sdkEvidence
python -B tests/bindings/summarize.py --root $root --sdk-evidence $sdkEvidence --check
```

脚本读取显式核对的成功路径与导入名称，核对实际程序集、原生 ELF、执行镜像、模拟器版本和日志中的成功标记。`binding-status.csv` 逐项区分仅链接、模拟器调用、模拟器占位及仅测试错误路径。`probe-summary.json` 按库名及符号去重。任何一次探针调用均不能证明该接口全部参数、分支或真机行为正确。

拿到工作负载包后，还可在汇总命令中追加 `--sdk-package $nupkg` 核对包内程序集、模块映射、覆盖表与审计。指定 `--sdk-evidence` 时还会与对应套件记录的整包 SHA-256 比对。

对已提交证据运行 `python -B tests/bindings/test-summary.py` 可以复查汇总和九个反例。脚本在内存中模拟包、程序集、原生 ELF、退出码、日志和调用表发生变动，不覆盖原始文件。
