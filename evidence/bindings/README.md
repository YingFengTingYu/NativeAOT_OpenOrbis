# OpenOrbis.Bindings 验收

[逐项执行结果](binding-status.csv)按库与符号去重，覆盖 572 个导入。34 个库通过链接核对，19 个库在专用样例中实际调用。75 个调用中，62 个核对了常规结果，11 个有占位标记或返回固定值，2 个仅走了错误路径。其余 497 个只做了静态核对。[汇总](probe-summary.json)记录各 ABI 的分项数量及程序集、头文件清单、工作负载包和 shadPS4 的哈希。全部结果为模拟器或静态检查，未在 PS4 真机验证。

| 表中标记 | 如何理解 |
|---|---|
| `link-only` | 已编译，通过导出、托管元数据和 PS4 x64 ELF 重定位检查。本文列出的专用样例尚未调用。 |
| `called` | 对应样例在模拟器成功路径中调用并核对返回值或输出。 |
| `called-emulator-placeholder` | 已调用。模拟器标为占位，或仅提供固定结果。实际设备行为仍需核验。 |
| `called-error-path-only` | 只验证了错误分支，包括卸载后请求备份卸载、无消息时读取系统事件。 |

## 调用范围

- [基础样例](../preview.3/sdk/BindingsProbe)及[生成样例](../preview.3/sdk/GeneratedProbe)覆盖手柄、音频输出、用户、系统状态、视频输出、时钟和 GNM 初始化。
- [设备样例](devices)比较原生和 C# 的键鼠状态、存档创建和挂载容量。用户服务中的三个调用与基础样例重叠。
- [服务样例](services)比较两条路径的日期与微秒、地址与 URI 转换、空事件队列、HTTP 响应解析、GNM 命令字、Audio3d 默认参数、对话框状态和系统事件。该样例只检查命令编码，未提交到 GPU。

两个独立样例分别提供原生 `elf.json` 与 `result.json`，托管侧保留 `assembly.json`、`bindings.json`、`audit.log`、`package.json` 和 `result.json`。四次运行均记录了 guest 退出码 0。Windows 下模拟器进程返回的 `0x80000003` 单独保留。判定还要求无超时、无意外严重错误且 guest 日志包含所有检查点。

## 核对链路

[覆盖清单](coverage.csv)共 14,504 条记录，包括未映射原因。397 个导入使用公开 OpenOrbis v0.5.4 ABI，另 175 个使用 [shadPS4 专用声明](../../eng/bindings/shadps4)并保留原头文件的拒绝原因。其中 152 个缺少参数原型，23 个与模拟器 ABI 冲突。这批补充绑定放在 `OpenOrbis.ShadPS4`，仅适用于本次锁定的模拟器。

[自动生成布局](generated-abi.csv)按 ABI 与库分列。[静态审计报告](coverage.md)本身不执行函数，因此其执行计数始终为零。[生成器与来源核对](../../eng/bindings/README.md)、[导入审计](../../eng/bindings-audit/README.md)和[两组独立样例](../../tests/bindings/README.md)分别说明复现步骤。使用 Python 3.10 以上可直接在仓库根目录核验已提交记录。

```powershell
python -B tests/bindings/test-summary.py
```
