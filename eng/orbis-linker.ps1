# The template must be from the pinned OpenOrbis sysroot.
function Write-OrbisLinkerScript([string]$Toolchain, [string]$Path) {
    $script = Get-Content -LiteralPath "$Toolchain/link.x" -Raw
    foreach ($token in '*(.bss .bss.*)', '*(.init_array);', '.data : {', '*(.data)') {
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
    Set-Content -LiteralPath $Path -Value $script -Encoding utf8NoBOM
}
