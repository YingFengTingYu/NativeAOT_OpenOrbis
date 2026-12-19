# The template must be from the pinned OpenOrbis sysroot.
function Write-OrbisLinkerScript([string]$Toolchain, [string]$Path) {
    $script = Get-Content -LiteralPath "$Toolchain/link.x" -Raw
    foreach ($token in '*(.bss .bss.*)', '*(.init_array);', '.data : {', '*(.data)',
                       '.tls : {', '*(.tdata);', '*(.tbss);') {
        if (!$script.Contains($token)) { throw "Unexpected OpenOrbis link.x, missing $token" }
    }
    # create-fself sums writable section sizes and loses an implicit alignment
    # hole before a 16 KiB BSS. Materialize that gap inside the file-backed
    # data section. Keep __modules distinct for the start/stop symbols.
    $script = $script.Replace('.data : {', '__modules : { KEEP(*(__modules)) } .data : {')
    $script = $script.Replace('*(.data)', '*(.data .data.*) . = ALIGN(0x4000);')
    # Keep the managed BSS writable and out of the on-disk image.
    $script = $script.Replace('*(.bss .bss.*)', '*(.bss .bss.*) *(.hydrated) __orbis_image_end = .; . = ALIGN(0x4000);')
    # Clang's PS4 target emits .ctors. OpenOrbis libc walks init_array.
    $script = $script.Replace('*(.init_array);', 'PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(.init_array .init_array.*)) KEEP(*(.ctors .ctors.*)) PROVIDE_HIDDEN(__init_array_end = .);')
    # Clang's -fdata-sections emits .tdata.* and .tbss.*. LLD resolves
    # x64 TPOFF against the end of the TLS block. create-fself emits 32-byte
    # PT_TLS alignment and shadPS4 rounds the allocation to that alignment.
    # Keep the initialized image distinct and make both offsets agree.
    # Place the template on a 32-byte boundary without making p_align > 16.
    # The auditor must be able to detect input variables requiring 32-byte
    # alignment, which shadPS4's non-primary thread malloc cannot guarantee.
    # Keep the location-counter assignment independent of .tdata. LLD
    # discards an empty .tdata when all thread locals are zero-initialized.
    $script = $script.Replace('.tls : {', '. = ALIGN(32); .tdata : ALIGN(16) {')
    $script = $script.Replace('*(.tdata);', '*(.tdata .tdata.*) } .tbss : ALIGN(16) {')
    $script = $script.Replace('*(.tbss);', '*(.tbss .tbss.*) . = ALIGN(32);')
    Set-Content -LiteralPath $Path -Value $script -Encoding utf8NoBOM
}
