# NativeAOT_OpenOrbis

Windows x64 预览版 `11.0.1-preview.2`。面向 PS4 自制软件的社区工作负载，使用公开 OpenOrbis 工具链。仅在 shadPS4 验证，真机未验证。

## 安装

使用 PowerShell 7.3 以上的 `pwsh`，预装 x64 .NET SDK **11.0.101**（自带 11.0.1 运行时）。选择一个空目录。安装器会复制需要的 .NET 组件，在独立目录注册工作负载，下载并校验 OpenOrbis v0.5.4、LLVM-MinGW 18.1.8。加上 `-WithEmulator` 可同时安装指定的 shadPS4 Windows SDL 版本。可以用 `-ToolchainCache` 指定下载目录。

```powershell
# 在本压缩包的解压目录运行
$root = "$env:LOCALAPPDATA/NativeAOT_OpenOrbis/11.0.1-preview.2"
./install.ps1 -Root $root -WithEmulator
. "$root/activate.ps1"
dotnet new openorbis -n HelloPS4
dotnet publish ./HelloPS4 -c Release -o ./out
& "$root/run-shadps4.ps1" ./out/HelloPS4.pkg -Expect 'Hello from HelloPS4!'
```

新会话只需重新点入 `activate.ps1`。默认不会修改系统的 dotnet。使用 `-SourceDotnet` 可指定包含 dotnet.exe 的根目录。若 PowerShell 将下载的脚本标记为来自 Internet，请先对照发布页核实 ZIP 的 SHA-256，再在文件属性中解除该 ZIP 的阻止并重新解压。

## 发布与运行

普通 `dotnet publish` 在 `bin/Release/net11.0-openorbis/publish` 下生成一个 `<程序集名>.pkg`。使用 `dotnet publish -p:OpenOrbisFormat=Eboot` 时，发布目录包含 `eboot.bin` 和应用资源。把整个目录一起复制。两种模式都执行 NativeAOT、链接、SELF 转换和 ELF / Jaguar 检查。

PKG 使用 OpenOrbis 的公开自制软件工具，不包含商业 SDK 文件。固定的 shadPS4 SDL 版只启动可执行程序。对自己构建的包使用 `run-shadps4.ps1`，脚本会校验包、解出应用和图标等元数据，再启动刚解出的 `eboot.bin`。用 `-Output` 指定一个空目录，解包结果在该目录的 `package/uroot` 下。只运行可信项目。

默认标题取自 `ApplicationTitle` 或程序集名。开发用 ID 由程序集名派生，不能保证全局唯一。发布给别人之前请选定稳定的自制软件 ID。在项目的 `PropertyGroup` 中可设置以下属性。

| 属性 | 示例值 | 用途 |
| --- | --- | --- |
| `OpenOrbisTitle` | `我的应用` | 默认标题，最多 127 个 UTF-8 字节 |
| `OpenOrbisTitleId` | `DEMO21001` | 四个大写字母和五个数字 |
| `OpenOrbisContentId` | `IV0000-DEMO21001_00-OPENORBISDEMO001` | 可选，须与 Title ID 一致 |
| `OpenOrbisVersion` | `01.00` | 默认版本，格式为两位数字、点、两位数字 |
| `OpenOrbisIcon` | `art/icon0.png` | 512 × 512 的 PNG。不指定时使用内置双环图标 |

在 `ItemGroup` 中可以添加本地化标题和文件。包内路径仅支持可打印 ASCII，中文源文件名可通过 `Link` 或 `TargetPath` 映射。保留 `sce_sys` 和 `eboot.bin` 给 SDK。

```xml
<ItemGroup>
  <OpenOrbisLocalizedTitle Include="zh" Text="我的应用" />
  <OpenOrbisLocalizedTitle Include="en" Text="My App" />
  <None Update="文本.txt" Link="data/message.txt" CopyToPublishDirectory="PreserveNewest" />
</ItemGroup>
```

包内文件由 MSBuild 的发布清单决定。发布器对 PKG 做完整性检查，并解包比对程序和资源的 SHA-256。中间目录下的 `openorbis/package.json` 记录 ID、标题、文件列表和哈希。

## 写代码

模板使用 `Microsoft.NET.Sdk`、`net11.0-openorbis` 和普通 C# 入口。不要附加 RID、`PublishAot` 或 `--self-contained`。运行时支持非并发工作站 GC、静态 P/Invoke、反向调用和不变区域性。网络、动态库加载、安全随机数、`Guid.NewGuid()`、全部硬件故障转托管异常等能力尚不完整，详见仓库的支持表。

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
