# NativeAOT_OpenOrbis

Windows x64 预览版 `11.0.1-preview.1`。面向 PS4 自制软件的社区工作负载，使用公开 OpenOrbis 工具链。仅在 shadPS4 验证，真机未验证。

## 安装

使用 PowerShell 7.3 以上的 `pwsh`，预装 x64 .NET SDK **11.0.101**（自带 11.0.1 运行时）。选择一个空目录。安装器会复制需要的 .NET 组件，在独立目录注册工作负载，下载并校验 OpenOrbis v0.5.4、LLVM-MinGW 18.1.8。加上 `-WithEmulator` 可同时安装指定的 shadPS4 Windows SDL 版本。可以用 `-ToolchainCache` 指定下载目录。

```powershell
# 在本压缩包的解压目录运行
$root = "$env:LOCALAPPDATA/NativeAOT_OpenOrbis/11.0.1-preview.1"
./install.ps1 -Root $root -WithEmulator
. "$root/activate.ps1"
dotnet new openorbis -n HelloPS4
dotnet publish ./HelloPS4 -c Release -o ./out
& "$root/run-shadps4.ps1" ./out/eboot.bin -Expect 'Hello from HelloPS4!'
```

新会话只需重新点入 `activate.ps1`。默认不会修改系统的 dotnet。使用 `-SourceDotnet` 可指定包含 dotnet.exe 的根目录。若 PowerShell 将下载的脚本标记为来自 Internet，请先对照发布页核实 ZIP 的 SHA-256，再在文件属性中解除该 ZIP 的阻止并重新解压。

## 写代码

模板使用 `Microsoft.NET.Sdk`、`net11.0-openorbis` 和普通 C# 入口。不要附加 RID、`PublishAot` 或 `--self-contained`。用 `dotnet publish` 完成 AOT、链接、SELF 转换和审计。运行时支持非并发工作站 GC、静态 P/Invoke、反向调用和不变区域性。网络、动态库加载、安全随机数、`Guid.NewGuid()`、全部硬件故障转托管异常等能力尚不完整，详见仓库的支持表。

可直接将以下 C# 放到模板的 Program.cs。SDK 自动提供独立的 `OpenOrbis.Bindings` 程序集并选择必要导入库，指针 API 需在项目开启 `AllowUnsafeBlocks`。

```csharp
using OpenOrbis;

var start = Kernel.sceKernelGetProcessTime();
if (Kernel.sceKernelUsleep(2000) != 0) return 1;
Console.WriteLine($"Elapsed {Kernel.sceKernelGetProcessTime() - start} us");
return 0;
```

在安装目录下 `dotnet/packs/NativeAOT.OpenOrbis.Sdk/<版本>/bindings/` 查阅 `coverage.md`、`coverage.csv`、`imports.csv` 与 `report.json`。这些是静态检查，实际模拟器测试另有日志。启动测试每次生成独立配置和日志目录，需有可用的 Vulkan 图形设备和约 9 GiB 以上的系统可提交内存。退出状态以运行器的 `result.json` 为准。

[源码、复现步骤与验收日志](https://github.com/YingFengTingYu/NativeAOT_OpenOrbis) · [第三方来源](NOTICE.md)
