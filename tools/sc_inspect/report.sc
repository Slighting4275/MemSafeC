#include <stddef.h>
#include <stdint.h>

enum ImageKind : uint8_t { IMAGE_INVALID, IMAGE_ELF, IMAGE_PE, IMAGE_MACHO };

struct ElfHeader {
    uint16_t machine;
    uint16_t kind;
    uint16_t program_headers;
    uint16_t section_headers;
    uint64_t entry;
};

struct PeHeader {
    uint16_t machine;
    uint16_t sections;
    uint16_t characteristics;
    uint32_t entry_rva;
    uint64_t image_base;
};

struct MachHeader {
    uint32_t cpu;
    uint32_t file_type;
    uint32_t commands;
    uint32_t flags;
};

[[sc::tagged_by(kind)]]
struct InspectReport {
    enum ImageKind kind;
    union {
        [[sc::when(IMAGE_INVALID)]] uint8_t invalid;
        [[sc::when(IMAGE_ELF)]] struct ElfHeader elf;
        [[sc::when(IMAGE_PE)]] struct PeHeader pe;
        [[sc::when(IMAGE_MACHO)]] struct MachHeader macho;
    };
};

/* Decode bytes explicitly so file byte order is independent of the host ABI. */
uint64_t inspect_word(const uint8_t[_Slice] bytes, size_t start, size_t width, bool little) {
    uint64_t result = 0;
    for (size_t i = 0; i < width; ++i) {
        size_t index = little ? start + width - i - 1 : start + i;
        result = (result << 8) | bytes[index];
    }
    return result;
}

uint64_t inspect_fnv1a(uint64_t digest, const uint8_t[_Slice] chunk) {
    for (size_t i = 0; i < chunk.len; ++i) {
        digest = (digest ^ chunk[i]) * 1099511628211ULL;
    }
    return digest;
}

void inspect_print(const struct InspectReport *report, uint64_t bytes, uint64_t digest) {
    switch (report->kind) {
        case IMAGE_ELF:
            sc_print("ELF64 machine="); sc_print_u64(report->elf.machine);
            sc_print(" type="); sc_print_u64(report->elf.kind);
            sc_print(" entry="); sc_print_hex64(report->elf.entry);
            sc_print(" phnum="); sc_print_u64(report->elf.program_headers);
            sc_print(" shnum="); sc_print_u64(report->elf.section_headers);
            break;
        case IMAGE_PE:
            sc_print("PE32+ machine="); sc_print_u64(report->pe.machine);
            sc_print(" sections="); sc_print_u64(report->pe.sections);
            sc_print(" entry-rva="); sc_print_hex64(report->pe.entry_rva);
            sc_print(" image-base="); sc_print_hex64(report->pe.image_base);
            sc_print(" characteristics="); sc_print_hex64(report->pe.characteristics);
            break;
        case IMAGE_MACHO:
            sc_print("Mach-O 64 cpu="); sc_print_u64(report->macho.cpu);
            sc_print(" filetype="); sc_print_u64(report->macho.file_type);
            sc_print(" commands="); sc_print_u64(report->macho.commands);
            sc_print(" flags="); sc_print_hex64(report->macho.flags);
            break;
        case IMAGE_INVALID:
            return;
    }
    sc_print("\nbytes="); sc_print_u64(bytes);
    sc_print("\nfnv1a64="); sc_print_hex64(digest);
    sc_print("\n");
}
