# 11.0.1-preview.4 验收

Windows x64，.NET SDK 11.0.101，OpenOrbis v0.5.4，LLVM-MinGW 18.1.8，ICU 78.1，shadPS4 v.0.21.0。工具链及 runtime 的固定提交见 [versions.json](../../eng/versions.json)，模拟器见[版本锁](../../eng/shadps4.lock.json)。仅验证自制程序，PS4 真机未验证。

## 工作负载与发布

| 环境 | 结果 |
| --- | --- |
| [独立 CLI](sdk) | 19 个模板应用逐一用 `dotnet publish` 生成 PKG。逐项保留客体日志、导入、ELF、SELF、Jaguar 指令审计及运行结果 |
| [独立文件版注册](file-installed/installed.json) | 在包含空格的 .NET 根目录上完成 19 项。与独立 CLI 的[原始 ELF 对照](file-installed/comparison.json)仅有应用 MVID 不同 |
| [系统版注册](system-installed/installed.json) | 从 preview.3 升级后，在未激活独立 SDK 的普通终端完成 19 项。[逐项 ELF 对照](system-installed/comparison.json)也只发现 MVID 差异 |
| [发布 ZIP](zip) | 验证默认 PKG 和手动选择的 eboot.bin，在中文和带空格的路径中运行，检查参数和计时 |
| [安装器生命周期](lifecycle.json) | 文件版测试包含损坏包拒绝、从上版升级、重复安装、卸载、重新安装和升级及卸载被锁定文件打断时的恢复 |

[基线汇总](summary.json)和[另两组的运行记录](installed-runs.json)共 57 次托管应用运行，客体均退出 0。固定版模拟器在退出时报告宿主断点 `0x80000003`。脚本同时检查客体退出码、预期日志、超时、意外严重错误和实际加载的文件哈希。三组都通过了 [GC、线程、TLS、异常、泛型及双向调用](sdk/Smoke/guest.log)。另见 [18 项错误参数拒绝](rejections.json)、[同目录切换发布格式](switch)及[安装包摘要](packages.json)。

## 原生对照和新增文件服务

- [15 个原生程序](native)有两个预期失败，分别是原始链接脚本未执行构造器（51）及 unlink 后文件仍可见（40）。[原生 CPU 探针](native/control/guest.log)报告模拟器还暴露 AVX2、BMI2 和 FMA。发布时逐项执行[目标指令和 ELF 审计](sdk/Smoke/audit.log)，不以宿主机支持的指令作为目标基线。
- [另六个文件服务程序](../../tests/file-services)使用本次发布 ZIP。原生系统调用负例退出 41，模拟器给出四种占位调用。三个打开句柄与区间锁参考模型进行 1,024 次比对，包含 360 次冲突。原生与 C# 的存档查询均从 96 个空闲块降为 95 个。锁限于同一进程内经运行时打开的普通文件，管道不可用。
- [C 与 C# ABI 检查](abi.log)共 387 项。[绑定表](../bindings/binding-status.csv)区分 62 个已调用且核对结果的符号、11 个占位或固定值、2 个仅测试错误路径和 497 个仅链接的符号。详见[导入汇总](../bindings/probe-summary.json)。

## 复现

按[源码构建步骤](../../README.md)运行 `eng/build.ps1 -Test` 和 `eng/release.ps1`。独立目录安装和系统安装分别用 `eng/test-sdk.ps1 -Sdk` 和 `eng/test-sdk.ps1 -Installed`。后者在普通终端传入固定版本的模拟器及 llvm-objdump 路径。用 [compare-workloads.ps1](../../eng/compare-workloads.ps1) 比对每对 ELF。精简结果由 [collect-results.ps1](../../eng/collect-results.ps1) 和 [collect-installations.ps1](../../eng/collect-installations.ps1) 校验后导出。
