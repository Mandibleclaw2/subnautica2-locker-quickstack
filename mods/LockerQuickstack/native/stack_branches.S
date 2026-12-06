.intel_syntax noprefix
.text

# Storage insertion keeps ownership of the GUID, Fast Array update and notifications.
.globl lkq_merge_begin
lkq_merge_begin:
    mov rcx, rbp
    mov rdx, rsi
    mov r8, rbx
    sub rsp, 32
    call lkq_should_search
    add rsp, 32
    test al, al
    jnz 1f
    jmp QWORD PTR [rip + lkq_new_entry]
1:  jmp QWORD PTR [rip + lkq_make_guid]

.globl lkq_merge_select
lkq_merge_select:
    mov rcx, rbp
    mov rdx, rsi
    mov r8, rbx
    sub rsp, 32
    call lkq_find_merge
    add rsp, 32
    mov rdi, rax
    test rdi, rdi
    jnz 1f
    jmp QWORD PTR [rip + lkq_new_entry]
1:  jmp QWORD PTR [rip + lkq_increment_entry]

# Each call site supplies the item that the vanilla capacity comparison omitted.
.globl lkq_move_full
lkq_move_full:
    lea r8, [rbp - 0x29]
    jmp lkq_entry_full

.globl lkq_add_type_full
lkq_add_type_full:
    lea r8, [rsp + 0x38]
    jmp lkq_entry_full

.globl lkq_component_entry_full
lkq_component_entry_full:
    mov rdx, rbp
    jmp lkq_component_full

.macro one_unit name, item
.globl \name
\name:
    mov rdx, \item
    mov r8d, 1
    jmp lkq_component_count_for_add
.endm

one_unit lkq_count_one_rsi, rsi
one_unit lkq_count_one_rbp, rbp

.globl lkq_count_requested_rbp
lkq_count_requested_rbp:
    mov rdx, rbp
    mov r8d, ebx
    jmp lkq_component_count_for_add

.globl lkq_count_requested_rsi
lkq_count_requested_rsi:
    mov rdx, rsi
    mov r8d, ebp
    jmp lkq_component_count_for_add
