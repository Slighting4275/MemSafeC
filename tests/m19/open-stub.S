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
    brk #0
#elif defined(__x86_64__)
    test %al, %al
    jne .Lbad
    lea 8(%rsp), %rax
    test $15, %rax
    jne .Lbad
    jmp open_args
.Lbad:
    ud2
#endif
