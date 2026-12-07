#include <stddef.h>
#include <stdint.h>

bool inspect_macho64(const uint8_t[_Slice] header, uint64_t size, struct InspectReport *report) {
    if (header.len < 32 || size < 32) return false;
    uint64_t magic = inspect_word(header, 0, 4, true);
    if (magic != 0xfeedfacfU && magic != 0xcffaedfeU) return false;
    bool little = magic == 0xfeedfacfU;
    uint64_t commands = inspect_word(header, 16, 4, little);
    uint64_t command_bytes = inspect_word(header, 20, 4, little);
    if (command_bytes > size - 32 || commands > command_bytes / 8) return false;

    *report = (struct InspectReport){ .kind = IMAGE_MACHO, .macho = {
        .cpu = (uint32_t)inspect_word(header, 4, 4, little),
        .file_type = (uint32_t)inspect_word(header, 12, 4, little),
        .commands = (uint32_t)commands,
        .flags = (uint32_t)inspect_word(header, 24, 4, little),
    } };
    return true;
}
