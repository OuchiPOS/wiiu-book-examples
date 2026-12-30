/*
 * LLVM emits the ELF stack-note section for PowerPC objects. WUT's current
 * elf2rpl does not understand the orphan output section, so remove this
 * zero-length metadata section from the final Wii U ELF.
 */
SECTIONS
{
  /DISCARD/ :
  {
    *(.note.GNU-stack)
  }
}
