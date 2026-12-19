# 11.0.1-preview.2 发布验收

Windows x64、.NET SDK 11.0.101、[固定工具链](../../eng/versions.json)和 [shadPS4 v.0.21.0 SDL](../../eng/shadps4.lock.json)。本版更改发布和打包路径，重新跑了原生对照和绑定检查。应用与原生对照均为**模拟器已跑，PS4 真机未验证**。

- [14 个应用的三套结果](summary.json)包括系统工作负载、文件版工作负载和独立 CLI 的 42 组包与实际执行文件哈希。每次只发布一个 PKG，检查 28 项完整性结果、提取程序与图标、核对 SHA-256、启动提取的程序。客体均退出 0，没有超时和意外严重错误。SDL 没有直接安装 PKG。
- [系统安装信息](installed.json)由未激活独立 CLI 的终端记录。[各应用](sdk)保留发布清单、ELF 审计、绑定、客体日志和退出记录。[系统版](system-summary.json)及[文件版](file-installed-summary.json)与独立 CLI 的原始 ELF 字节差异均限于应用程序集 MVID。没有要求不同构建的 PKG 时间戳或哈希相同。
- [切换发布格式](switch)在同一目录从 PKG 切到 Eboot 再切回 PKG。检查中文工程路径、中文标题、含空格和特殊字符的资源路径、显式版本号、图标、无关文件保留和排除。[别名](switch/alias)单独用 `-p:OpenOrbisFormat=eboot.bin` 发布。
- [18 项反例](rejections.json)在系统版和独立版均被拒绝。包括错误格式、ID 不一致、标题过长、越界与保留路径等。
- [独立 ZIP](zip)从空目录安装并运行 PKG 与 Eboot 两种输出。Eboot 样例核对含空格的参数和内核时钟。[安装器测试](lifecycle.json)还检查了损坏 ZIP、重复安装、卸载中断回滚和重新安装。[包哈希](packages.json)对应本次发布的两个 NuGet 包。

- [12 项原生对照](native)包括原链接脚本下构造器未运行（预期退出 51）和模拟器 unlink 后文件仍在（预期退出 40）。其余十项退出 0。原生与托管 GNM 命令流检查均得到 256 个字，首字为 `c0012800`。
- 比较 [C 探针](abi/native/guest.log)与 [C# 的 Abi.pkg](abi/managed/guest.log)，[387 项 ABI 检查](abi/result.log)完全一致。[静态审计夹具](audit-fixtures.log)和[导入检查器自测](import-selftest.json)只在宿主机运行。
- [公开下载验证](download)在独立目录只放 GitHub 下载的安装脚本。它自动取得并校验发布 ZIP，复用已校验的 OpenOrbis 和 LLVM 下载缓存。用 `dotnet new openorbis` 和 `dotnet publish` 得到的 `CleanApp.pkg` 通过 28 项检查，解包后在模拟器退出 0。

## 复现

使用 PowerShell 7.3 以上，从仓库根目录运行。先按[安装说明](../../README.md)安装系统工作负载，下载预发布页上的 ZIP 及同目录校验文件。下方假设下载文件位于 `./downloads`。初次执行需要网络。独立 CLI 启动脚本只在子进程中加载。

```powershell
$work = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString('N'))
$zip = './downloads/NativeAOT_OpenOrbis-11.0.1-preview.2-win-x64.zip'
pwsh -NoProfile -File ./eng/test-release.ps1 -Zip $zip -Out "$work/zip"
pwsh -NoProfile -File ./eng/test-workload-install.ps1 -Archive $zip -Out "$work/lifecycle"
$sdk = "$work/zip/sdk"
$config = Get-Content "$sdk/openorbis.json" -Raw | ConvertFrom-Json
$emulator = $config.emulator
$tool = Join-Path $config.llvm 'llvm-objdump.exe'
./eng/test-package.ps1 -Out "$work/switch" -Emulator $emulator
./eng/test-sdk.ps1 -Installed -Out "$work/system" -Emulator $emulator -Objdump $tool
./eng/test-rejections.ps1 -Installed -Out "$work/rejections"
pwsh -NoProfile -File ./eng/test-sdk.ps1 -Sdk $sdk -Out "$work/isolated" -Objdump $tool
./eng/compare-workloads.ps1 -Isolated "$work/isolated" -Installed "$work/system" -Out "$work/comparison.json"
```

另需 Python 3 与 LLVM 的 `llvm-objdump.exe` 以检查 GC 轮询和尾调用。示例从独立 SDK 配置读取工具位置。每次复现使用新的输出目录。运行完整原生和绑定对照时，使用包含 [Abi.pkg 测试](../../tests/bindings/test-abi.ps1)的仓库主线与 `./eng/build.ps1 -Test`。
