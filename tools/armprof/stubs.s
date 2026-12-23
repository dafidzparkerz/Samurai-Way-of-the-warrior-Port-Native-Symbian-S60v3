@ the float and division helpers that Symbian takes from dfpaeabi.dll / drtaeabi.dll: prof.py hooks each address and does the work
    .text
    .align 4
    .global __aeabi_fmul
__aeabi_fmul:
    bx lr
    .global __aeabi_fadd
__aeabi_fadd:
    bx lr
    .global __aeabi_fsub
__aeabi_fsub:
    bx lr
    .global __aeabi_fdiv
__aeabi_fdiv:
    bx lr
    .global __aeabi_fcmpgt
__aeabi_fcmpgt:
    bx lr
    .global __aeabi_fcmplt
__aeabi_fcmplt:
    bx lr
    .global __aeabi_fcmple
__aeabi_fcmple:
    bx lr
    .global __aeabi_fcmpge
__aeabi_fcmpge:
    bx lr
    .global __aeabi_fcmpeq
__aeabi_fcmpeq:
    bx lr
    .global __aeabi_i2f
__aeabi_i2f:
    bx lr
    .global __aeabi_f2iz
__aeabi_f2iz:
    bx lr
    .global __aeabi_f2uiz
__aeabi_f2uiz:
    bx lr
    .global __aeabi_uidivmod
__aeabi_uidivmod:
    bx lr
    .global __aeabi_idivmod
__aeabi_idivmod:
    bx lr
    .global __aeabi_dadd
__aeabi_dadd:
    bx lr
    .global __aeabi_dsub
__aeabi_dsub:
    bx lr
    .global __aeabi_dmul
__aeabi_dmul:
    bx lr
    .global __aeabi_i2d
__aeabi_i2d:
    bx lr
    .global __aeabi_f2d
__aeabi_f2d:
    bx lr
    .global __aeabi_d2uiz
__aeabi_d2uiz:
    bx lr
    .global __aeabi_dcmplt
__aeabi_dcmplt:
    bx lr
    .global __aeabi_dcmpgt
__aeabi_dcmpgt:
    bx lr
