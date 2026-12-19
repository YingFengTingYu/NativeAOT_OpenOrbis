# The template must be from the pinned OpenOrbis sysroot.
function Write-OrbisLinkerScript([string]$Toolchain, [string]$Path) {
    $script = Get-Content "$Toolchain/link.x" -Raw
    foreach ($token in '*(.bss .bss.*)', '*(.init_array);') {
        if (!$script.Contains($token)) { throw "Unexpected OpenOrbis link.x, missing $token" }
    }
    # Keep the managed BSS writable and out of the on-disk image.
    $script = $script.Replace('*(.bss .bss.*)', '*(.bss .bss.*) *(.hydrated) __orbis_image_end = .;')
    # Clang's PS4 target emits .ctors. OpenOrbis libc walks init_array.
    $script = $script.Replace('*(.init_array);', 'PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(.init_array .init_array.*)) KEEP(*(.ctors .ctors.*)) PROVIDE_HIDDEN(__init_array_end = .);')
    Set-Content $Path -Value $script -Encoding utf8NoBOM
}
