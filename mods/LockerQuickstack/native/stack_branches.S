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
