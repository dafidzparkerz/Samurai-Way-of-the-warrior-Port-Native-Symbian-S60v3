ENTRY(_start)
SECTIONS {
    . = 0x10000;
    .text : { *(.text*) *(.glue_7*) *(.rodata*) *(.gnu.linkonce.t.*) *(.gnu.linkonce.r.*) }
    . = ALIGN(4);
    .init_array : { __init_array_start = .; *(.init_array*) *(.ctors*) __init_array_end = .; }
    .data : { *(.data*) *(.gnu.linkonce.d.*) }
    .bss : { *(.bss*) *(COMMON) }
    . = ALIGN(16);
    __heap_start = .;
    __heap_end = 0x6000000;
    __stack_top = 0x6100000;
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.eh_frame*) }
}
