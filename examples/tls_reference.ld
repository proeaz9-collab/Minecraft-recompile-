/* Independent Linux/QEMU oracle: no CELL template or generated code. */
OUTPUT_FORMAT("elf64-powerpc")
ENTRY(ref_start)
PHDRS { text PT_LOAD FILEHDR PHDRS FLAGS(5); data PT_LOAD FLAGS(6); tls PT_TLS FLAGS(4); }
SECTIONS {
  . = 0x10000000 + SIZEOF_HEADERS;
  .text : { *(.text .text.*) } :text
  .eh_frame : { *(.eh_frame) } :text
  . = ALIGN(0x10000);
  .opd : { *(.opd) } :data
  .toc : { *(.toc) } :data
  .data : { *(.data) } :data
  .tdata : ALIGN(64) { ref_template = .; *(.tdata .tdata.*) } :data :tls
  .tbss : { *(.tbss .tbss.*) } :data :tls
  . = ALIGN(64) + SIZEOF(.tbss);
  .bss : { *(.bss .bss.*) } :data
}
