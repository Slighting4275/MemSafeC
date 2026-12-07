#include <stddef.h>
#include <stdint.h>

static bool elf_table_fits(uint64_t offset, uint64_t count, uint64_t stride, uint64_t size) {
    return count == 0 || (offset >= 64 && offset <= size && count <= (size - offset) / stride);
}

bool inspect_elf64(const uint8_t[_Slice] header, uint64_t size, struct InspectReport *report) {
    if (header.len < 64 || header[4] != 2 || (header[5] != 1 && header[5] != 2) || header[6] != 1) return false;
    bool little = header[5] == 1;
    if (inspect_word(header, 20, 4, little) != 1 || inspect_word(header, 52, 2, little) != 64) return false;

    uint64_t phnum = inspect_word(header, 56, 2, little);
    uint64_t shnum = inspect_word(header, 60, 2, little);
    if (phnum != 0 && inspect_word(header, 54, 2, little) != 56) return false;
    if (shnum != 0 && inspect_word(header, 58, 2, little) != 64) return false;
    if (!elf_table_fits(inspect_word(header, 32, 8, little), phnum, 56, size) ||
        !elf_table_fits(inspect_word(header, 40, 8, little), shnum, 64, size)) return false;

    *report = (struct InspectReport){ .kind = IMAGE_ELF, .elf = {
        .machine = (uint16_t)inspect_word(header, 18, 2, little),
        .kind = (uint16_t)inspect_word(header, 16, 2, little),
        .program_headers = (uint16_t)phnum,
        .section_headers = (uint16_t)shnum,
        .entry = inspect_word(header, 24, 8, little),
    } };
    return true;
}
