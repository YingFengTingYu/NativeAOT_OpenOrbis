# 11.0.1-preview.3 验收记录

Windows x64，.NET SDK 11.0.101，工作负载 `openorbis 11.0.1/11.0.100`，OpenOrbis v0.5.4，LLVM-MinGW 18.1.8，ICU 78.1，shadPS4 Windows SDL v.0.21.0。[编译输入](../../eng/versions.json)与[模拟器版本](../../eng/shadps4.lock.json)都使用固定摘要。以下均为自制应用，PS4 真机未验证。

## 同一模板，三种安装方式

| 安装方式 | 运行与核对 |
|---|---|
| [独立 CLI](sdk) | 19 个应用均由 `dotnet new openorbis` 创建，发布为 PKG。逐应用保存导入清单、静态 ISA 与 ELF 审计、客体日志及退出状态。 |
| [文件版 workload](file-installed/installed.json) | 使用普通终端和包含空格的 .NET 根目录，19 个应用均通过。[逐个对照 ELF](file-installed/comparison.json)。 |
| [系统版 workload](system-installed/installed.json) | 实际升级 Program Files 内的工作负载，不加载独立版激活脚本。19 个应用均通过。[逐个对照 ELF](system-installed/comparison.json)。 |

[原生与独立 CLI 汇总](summary.json)和[另 38 次发布](installed-runs.json)覆盖 57 次托管 PKG 发布与模拟器运行。每次只发布一个包，核对 28 项完整性检查、PKG 和提取出的程序 SHA-256，启动提取的程序，客体均退出 0。原始 ELF 在三套目录间仅应用程序集 MVID 不同。未验证主机安装 PKG，未要求打包时间戳相同。

- [升级、卸载、错误摘要和锁文件回滚](lifecycle.json)使用公开 preview.2 和本版安装器。先拒绝损坏的 ZIP，再故意锁住模板中断升级和卸载，均恢复了原 SDK。另有[发布 ZIP](zip)的中文路径、带空格的参数和独立 eboot 运行记录。
- [发布格式切换](switch)验证同一输出目录从 PKG 切换到 Eboot 再切回 PKG。使用中英文标题、图标和文件内容。[配置反例](rejections.json)共 18 项，[静态审计对照](audit-fixtures.log)共 23 项。
- [原生对照](native)共 15 项，其中 13 项退出 0。原始链接脚本未处理构造器，预期退出 51，经修正后退出 0。模拟器的文件删除会报告成功但保留文件，预期退出 40。[四组删除对照](../storage/unlink)都复现了此问题。
- [运行器](runner)包含隔离导入存档与键鼠设置，以及两个刻意失败的对照，分别检查启动回调错误和超时。固定模拟器正常结束客体时的宿主断点为 `0x80000003`，还需客体日志、退出码与检查标记全部匹配。
- [387 项 ABI 比较](abi.log)使用独立的 [C 与 C# 程序](abi)。[基础绑定表](binding-status.csv)只计入本套件的两个绑定样例。包含设备、存档、网络服务的四组完整结果请看[合并覆盖表](../bindings/binding-status.csv)及[核对说明](../bindings)。
- [本地独立版](local/logs)安装后另测模板、ICU、网络和随机数。[README 的随机源示例](readme/launch)也已运行。托管 [WebSocket 测试](https://github.com/YingFengTingYu/FlipsideReloaded/tree/main/tests/Flipside.PS4.Replay)使用本机可信中继和显式启用的宿主随机源。未验证公网、TLS 或设备随机源。

## 复现

[公开下载复验](download)在发布后完成。从 [v11.0.1-preview.3](https://github.com/YingFengTingYu/NativeAOT_OpenOrbis/releases/tag/v11.0.1-preview.3) 重新下载四个附件，与本地发布输入逐个计算 SHA-256 并比对。对下载的脚本和 ZIP 重跑文件版安装、回滚、卸载、重装、普通 `dotnet publish` 与 PKG 解包运行。客体退出 0，发布标签仍指向构建和验收时使用的 [a9f7919](https://github.com/YingFengTingYu/NativeAOT_OpenOrbis/commit/a9f7919efa615b4dc765254842da93401406f308)。

按[源码构建流程](../../README.md#从源码复现)生成 `$out`，执行 `eng/collect-results.ps1` 和 `eng/release.ps1`。另在未激活独立 CLI 的 PowerShell 7 中使用下列命令。仅在临时文件版工作负载内做回滚测试。可从 [preview.2 发布页](https://github.com/YingFengTingYu/NativeAOT_OpenOrbis/releases/tag/v11.0.1-preview.2)取得原版安装器及 ZIP。下列示例假设两者放到 `$prev`，`$cache` 仍是构建使用的工具链缓存。

```powershell
$tests = "$out/tests"
$zip = (Get-ChildItem "$out/release/*.zip").FullName
pwsh -NoProfile -File ./eng/test-release.ps1 -Zip $zip -Out "$tests/release" -ToolchainCache $cache
pwsh -NoProfile -File ./eng/test-workload-install.ps1 -Out "$tests/lifecycle" -ToolchainCache $cache `
    -Installer "$out/release/install-openorbis.ps1" -Archive $zip `
    -PreviousInstaller "$prev/install-openorbis.ps1" `
    -PreviousArchive "$prev/NativeAOT_OpenOrbis-11.0.1-preview.2-win-x64.zip"
```

在安装了本版的系统 .NET 和上述临时文件版 .NET 中各运行一次下列命令。每次新开终端，设置 `$out` 和 `$cache`，`$mode` 分别取 `system-installed` 和 `file-installed`。通过参数提供测试工具，无需为用户的发布进程设置 OpenOrbis 环境变量。

```powershell
$tests = "$out/tests"
if ($mode -eq 'file-installed') {
    $env:DOTNET_ROOT = $env:DOTNET_ROOT_X64 = "$tests/lifecycle/Program Files/dotnet"
    $env:DOTNET_CLI_HOME = "$tests/lifecycle/home"
    $env:Path = "$env:DOTNET_ROOT;$env:Path"
}
$llvm = (Get-Content ./eng/versions.json -Raw | ConvertFrom-Json).llvm.path
./eng/test-sdk.ps1 -Installed -Out "$tests/$mode" -Objdump "$cache/$llvm/llvm-objdump.exe" `
    -Emulator "$cache/shadps4/shadPS4.exe"
```

两套运行完成后，执行 `./eng/collect-installations.ps1 -Artifacts $out -Destination "$out/evidence"`。此步骤比对实际文件与日志，不接受缺项或运行失败的样例。各模块的专项测试见[设备和服务](../../tests/bindings)、[存储](../../tests/storage)及 [WindEngine 平台层](https://github.com/YingFengTingYu/WindEngine/tree/main/tests/PS4Host)。
