// AOT-only delegate entry points. Each RX stub addresses its pair of RW
// pointer cells through RIP, never through newly generated executable code.
// The last pointer in each data page is owned by CoreLib's ThunksHeap.
.intel_syntax noprefix
.section .text.orbis_thunks,"ax",@progbits
.p2align 14
.global orbis_thunk_code
.hidden orbis_thunk_code
.hidden orbis_thunk_data
.type orbis_thunk_code,@function
orbis_thunk_code:
    .set page, 0
    .rept 8
        .set slot, 0
        .rept 1023
            lea r10, [rip + orbis_thunk_data + page * 16384 + slot * 16]
            jmp qword ptr [rip + orbis_thunk_data + page * 16384 + 16376]
            .p2align 4
            .set slot, slot + 1
        .endr
        .p2align 14
        .set page, page + 1
    .endr
.size orbis_thunk_code, .-orbis_thunk_code
.section .note.GNU-stack,"",@progbits
