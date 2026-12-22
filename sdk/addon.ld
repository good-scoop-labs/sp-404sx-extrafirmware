/* An add-on, linked at 0: sdk/addon_pack.py makes the relocation list from it (docs/ADDONS.md) */
OUTPUT_FORMAT("elf32-shbig-linux")
ENTRY(addon_main)
SECTIONS {
  . = 0;
  .mod : {
    *(.text) *(.text.*) . = ALIGN(4); xad_text_end = .;
    *(.rodata) *(.rodata.*) *(.data) *(.data.*) . = ALIGN(4); xad_image_end = .;
    *(.bss) *(.bss.*) *(COMMON) . = ALIGN(4); xad_mem_end = .;
  }
  .xadinfo 0 (INFO) : { KEEP(*(.xadinfo)) }
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
