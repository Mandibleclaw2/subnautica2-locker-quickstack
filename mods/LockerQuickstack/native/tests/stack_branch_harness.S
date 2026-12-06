.intel_syntax noprefix
.text

# Reproduce the nonvolatile registers and stack alignment at the two storage hooks.
.globl run_storage_branch
run_storage_branch:
    push rbp
    push rbx
    push rsi
    push rdi
    sub rsp, 32
    mov rax, rcx
    mov rbp, rdx
    mov rsi, r8
    mov rbx, r9
    call rax
    add rsp, 32
    pop rdi
    pop rsi
    pop rbx
    pop rbp
    ret
