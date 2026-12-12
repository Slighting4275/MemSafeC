ENTRY(_start)
PHDRS {
    image PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
    tests PT_LOAD FLAGS(5);
    stub_data PT_LOAD FLAGS(6);
}
SECTIONS {
    . = 0x400000;
    .m19_text : { *(.m19_text) } :image
    .m19_data : { *(.m19_data) } :data
    . = ALIGN(0x10000);
    .text : { *(.text*) *(.rodata*) } :tests
    . = ALIGN(0x10000);
    .m19_stub_data : { *(.m19_stub_data) } :stub_data
    /DISCARD/ : { *(.eh_frame*) *(.note*) }
}
