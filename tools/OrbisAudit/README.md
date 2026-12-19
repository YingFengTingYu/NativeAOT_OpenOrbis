# OrbisAudit

在仓库根目录用 PowerShell 7.3 以上和 .NET 11 SDK 运行。链接时保留未剥离的 ELF 和 lld 的 `-Map=...` 文件。首次构建会按 `packages.lock.json` 还原 [Iced 1.21.0](https://github.com/icedland/iced/releases/tag/v1.21.0)。

```powershell
./eng/setup.ps1
./eng/build-probe.ps1
$dir = './artifacts/control'
dotnet run --project ./tools/OrbisAudit -c Release -- "$dir/control.elf" "$dir/control.oelf" "$dir/eboot.bin" --map "$dir/control.map"
./tools/OrbisAudit/Test-OrbisAudit.ps1
```

完整检查返回 0 才通过。检查失败返回 1，参数个数错误返回 2。`--map` 使用当前进程的 `OO_PS4_TOOLCHAIN` 或 `--toolchain` 指定的根目录。只想在链接前排查 ILC 输出时可用 `dotnet run --project ./tools/OrbisAudit -c Release -- --object app.o`。该模式只检查对象文件的指令和所需特性标记。

## 检查范围

- 分别检查原始 ELF 和 OELF 的 `PT_TLS`。固定版 `create-fself` 把对齐改为 32 字节，shadPS4 会按这个值向上取整分配空间。链接脚本合并 `.tdata.*` 和 `.tbss.*`，分别保留初始化与零填充区，按 32 字节对齐整个模板。模拟器为子线程分配的起始地址只保证 16 字节对齐，因此单个 TLS 变量最多要求 16 字节对齐。检查器也拒绝模板越界、初始化数据位置变化及转换后模板被修改。原生对照中仅有零填充的较小对齐也可通过。

- 从原始 ELF 的所有非空 `SHF_ALLOC` 节核对 OELF 映射。按 16 KiB 页对齐 `PT_LOAD` 和 `PT_SCE_RELRO` 的 `p_memsz`，检查执行、写入权限及文件支持区间。`.got.plt` 和原有 GNU RELRO 允许转入 SCE RELRO。除工具会改写的 `.data.sce_process_param` 外，核对有文件内容的节与原始数据是否一致。`.tbss` 单独查 `PT_TLS`，普通 `SHT_NOBITS` 必须完全落在映射的零填充区。输出 `pageTail` 记录依赖最后一页尾部补齐的节数。若工具漏计 `.bss` 前的对齐间隙并丢失最后一页，检查会报告映射终点和节的完整范围。
- 原始 x86-64 ELF 要求 PIE 格式、无 `PT_INTERP`，只允许 Orbis 命名的依赖。启用工具链路径后同时验证存在对应的导入库。附带 lld map 时检查常见 CRT 和静态 C/C++ 库输入的来源目录。未提供 map 会明确报告缺少静态库来源记录。map 应与 ELF 同次构建并在原路径下检查，无法仅靠符号识别改名或手工合并的归档。
- [OpenOrbis OELF](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/docs/MD/OELF%20Specification/PS4%20ELF%20Specification.md) 的 `PT_INTERP` 是 `/libexec/ld-elf.so.1`。动态表使用 `PT_SCE_DYNLIBDATA + DT_SCE_STRTAB`，普通 `readelf -d` 可能错误地沿用旧的 `.dynstr`。检查器比较原始 `.so` 与转换后的 `.prx` 依赖，并检查模块、导入库和执行段。对 [create-fself](https://github.com/OpenOrbis/create-fself) 输出的明文开发 SELF，逐字节比较内嵌文件头、程序头、加载段、RELRO 和 SCE 动态数据段。OELF 可以没有节表。
- 使用原始 ELF 的可执行节定位指令，排除链接脚本的 32 字节解释器字段及有明确大小的 `STT_OBJECT`。从入口、节起点和 `STT_FUNC` 解码，跟踪节内直接分支和条件分支两侧，再线性检查剩余范围。发现不允许的指令会显示 `FORBIDDEN`。线性检查独有的可疑指令显示 `REVIEW`。两种情况和无效解码均返回失败。带保护条件的代码也会检查，避免模拟器放行真机不支持的指令。间接分支、内联数据和执行时生成或修改的代码仍需人工核对。此分析不判断指令是否实际执行。
- 指令白名单参照 [AMD Family 16h](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/datasheets/53509_E-Series_Product_Data_Sheet.pdf#page=4)。允许 AVX、F16C、BMI1，拒绝 AVX2、FMA、BMI2 等。AVX 仍需系统启用 XMM/YMM 状态。检查器记录 CPUID、XGETBV 的位置及 FS/GS 访问，`TLS-REVIEW` 是模拟器兼容性提示。存在 [ILC 特性掩码](https://github.com/dotnet/runtime/blob/81b3306e17ccc2f3f29c7ffa492fa03a46fca299/src/native/minipal/cpufeatures.h) 时只允许基线之外的 AVX 和 AES 位。运行时实际分派还受 [minipal 探测](https://github.com/dotnet/runtime/blob/81b3306e17ccc2f3f29c7ffa492fa03a46fca299/src/coreclr/nativeaot/Runtime/startup.cpp#L169-L194) 影响，需结合原生 CPUID 探针和托管验收。真机未验证。

测试脚本构造独立的正反例，其中包含故意引入的 Linux 依赖、损坏的 SELF 和不兼容指令。这些文件仅供静态检查，脚本不会将它们加载到模拟器。
