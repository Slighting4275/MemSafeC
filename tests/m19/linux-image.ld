ENTRY(_start)
PHDRS {
    image PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
    tests PT_LOAD FLAGS(5);
}
SECTIONS {
    . = 0x400000;
    .m19_text : { *(.m19_text) } :image
    .m19_data : { *(.m19_data) } :data
    . = ALIGN(0x10000);
    .text : { *(.text*) *(.rodata*) } :tests
    /DISCARD/ : { *(.eh_frame*) *(.note*) }
}
