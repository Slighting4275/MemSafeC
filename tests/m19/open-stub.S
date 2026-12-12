.text
.globl stub_open
stub_open:
#if defined(__aarch64__)
    mov x9, sp
    tst x9, #15
    b.ne .Lbad
    ldr x2, [sp]
    b open_args
.Lbad:
    b stub_failure
.globl stub_failure
stub_failure:
    mov x0, #99
    mov x8, #93
    svc #0
#elif defined(__x86_64__)
    test %al, %al
    jne .Lbad
    lea 8(%rsp), %rax
    test $15, %rax
    jne .Lbad
    jmp open_args
.Lbad:
    jmp stub_failure
.globl stub_failure
stub_failure:
    mov $99, %edi
    mov $60, %eax
    syscall
#endif
