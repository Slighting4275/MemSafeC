#include "pack.h"

size_t pack_find_matches(const uint8_t[_Slice] input, uint16_t[_Slice] last, struct PackMatch[_Slice] matches) {
    for (size_t i = 0; i < last.len; ++i) last[i] = 0;
    size_t count = 0;
    size_t at = 0;
    while (input.len - at >= PACK_MIN_MATCH) {
        uint32_t word = (uint32_t)input[at] | ((uint32_t)input[at + 1] << 8) |
                        ((uint32_t)input[at + 2] << 16) | ((uint32_t)input[at + 3] << 24);
        size_t hash = (word * 2654435761U) >> 20;
        uint16_t previous = last[hash];
        last[hash] = (uint16_t)(at + 1);
        if (previous != 0) {
            size_t source = (size_t)previous - 1;
            size_t limit = input.len - at;
            if (limit > PACK_MAX_MATCH) limit = PACK_MAX_MATCH;
            size_t length = 0;
            while (length < limit && input[source + length] == input[at + length]) ++length;
            if (length >= PACK_MIN_MATCH) {
                matches[count] = (struct PackMatch){ (uint16_t)at, (uint16_t)(at - source), (uint16_t)length };
                ++count;
                at += length;
                continue;
            }
        }
        ++at;
    }
    return count;
}

static bool emit_literals(const uint8_t[_Slice] input, size_t first, size_t end,
                          uint8_t[_Slice] output, size_t *written) {
    size_t pos = *written;
    while (first < end) {
        size_t n = end - first;
        if (n > PACK_MAX_LITERAL) n = PACK_MAX_LITERAL;
        if (output.len - pos < n + 1) return false;
        output[pos] = (uint8_t)(n - 1);
        ++pos;
        for (size_t i = 0; i < n; ++i) output[pos + i] = input[first + i];
        pos += n;
        first += n;
    }
    *written = pos;
    return true;
}

size_t pack_emit_tokens(const uint8_t[_Slice] input, const struct PackMatch[_Slice] matches, uint8_t[_Slice] output) {
    if (matches.len == 0) return 0;
    size_t anchor = 0;
    size_t written = 0;
    for (size_t i = 0; i < matches.len; ++i) {
        size_t position = matches[i].position;
        size_t length = matches[i].length;
        uint16_t distance = matches[i].distance;
        if (!emit_literals(input, anchor, position, output, &written) || output.len - written < 3) return 0;
        output[written] = (uint8_t)(128 + length - PACK_MIN_MATCH);
        output[written + 1] = (uint8_t)distance;
        output[written + 2] = (uint8_t)(distance >> 8);
        written += 3;
        anchor = position + length;
    }
    if (!emit_literals(input, anchor, input.len, output, &written) || written >= input.len) return 0;
    return written;
}

static void copy_match(uint8_t[_Slice] output, size_t pos, size_t distance, size_t length) {
    size_t source = pos - distance;
    /* Forward copying lets newly written bytes join the match. */
    for (size_t i = 0; i < length; ++i) output[pos + i] = output[source + i];
}

bool pack_decode_tokens(const uint8_t[_Slice] input, uint8_t[_Slice] output) {
    size_t read = 0;
    size_t written = 0;
    while (read < input.len) {
        uint8_t token = input[read++];
        if (token < 128) {
            size_t length = (size_t)token + 1;
            if (length > input.len - read || length > output.len - written) return false;
            for (size_t i = 0; i < length; ++i) output[written + i] = input[read + i];
            read += length;
            written += length;
        } else {
            size_t length = (size_t)(token & 127U) + PACK_MIN_MATCH;
            if (input.len - read < 2 || length > output.len - written) return false;
            size_t distance = (size_t)input[read] | ((size_t)input[read + 1] << 8);
            if (distance == 0 || distance > written) return false;
            copy_match(output, written, distance, length);
            read += 2;
            written += length;
        }
    }
    return written == output.len;
}
