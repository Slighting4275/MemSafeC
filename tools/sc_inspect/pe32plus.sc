#include <stddef.h>
#include <stdint.h>

/* Interpret decoded COFF flags through bitfields, independent of wire layout. */
struct PeFlags {
    bool executable : 1;
    bool machine32 : 1;
};

bool inspect_pe32plus(const uint8_t[_Slice] header, uint64_t offset, uint64_t size,
                      struct InspectReport *report) {
    if (header.len < 136 || offset < 64 || offset > size || size - offset < 136) return false;
    if (inspect_word(header, 0, 4, true) != 0x4550 || inspect_word(header, 24, 2, true) != 0x20b) return false;

    uint64_t sections = inspect_word(header, 6, 2, true);
    uint64_t optional_size = inspect_word(header, 20, 2, true);
    if (optional_size < 112 || optional_size > size - offset - 24 ||
        sections > (size - offset - 24 - optional_size) / 40 ||
        inspect_word(header, 132, 4, true) > (optional_size - 112) / 8) return false;

    uint16_t characteristics = (uint16_t)inspect_word(header, 22, 2, true);
    struct PeFlags flags = { .executable = (characteristics & 2) != 0,
                             .machine32 = (characteristics & 0x100) != 0 };
    if (!flags.executable || flags.machine32) return false;

    *report = (struct InspectReport){ .kind = IMAGE_PE, .pe = {
        .machine = (uint16_t)inspect_word(header, 4, 2, true),
        .sections = (uint16_t)sections,
        .characteristics = characteristics,
        .entry_rva = (uint32_t)inspect_word(header, 40, 4, true),
        .image_base = inspect_word(header, 48, 8, true),
    } };
    return true;
}
