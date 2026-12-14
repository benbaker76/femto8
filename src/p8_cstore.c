#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "p8_emu.h"
#include "p8_cstore.h"
#include "p8_symbols.h"

static int write_sfx(FILE *f, const uint8_t *src)
{
    if (!f || !src) {
        errno = EINVAL;
        return -1;
    }

    // Find last non-zero entry
    int sfx_entries = 0;
    for (int entry = 0; entry < 64; entry++) {
        const uint8_t *e = src + entry * 68;
        for (int i = 0; i < 68; i++) {
            if (e[i] != 0) {
                sfx_entries = entry + 1;
                break;
            }
        }
    }

    for (int entry = 0; entry < sfx_entries; entry++) {
        const uint8_t *e = src + entry * 68;
        uint8_t editor_mode = e[64];
        uint8_t speed       = e[65];
        uint8_t loop_start  = e[66];
        uint8_t loop_end    = e[67];
        if (fprintf(f, "%02x%02x%02x%02x", editor_mode, speed, loop_start, loop_end) < 0)
            return -1;
        for (int pair = 0; pair < 16; pair++) {
            uint16_t note1 = (uint16_t)e[pair*4]   | ((uint16_t)e[pair*4+1] << 8);
            uint16_t note2 = (uint16_t)e[pair*4+2] | ((uint16_t)e[pair*4+3] << 8);
            uint8_t n1_pitch    = note1 & 0x3F;
            uint8_t n1_waveform = ((note1 >> 6) & 0x7) + ((note1 & 0x8000) ? 8 : 0);
            uint8_t n1_volume   = (note1 >> 9) & 0x7;
            uint8_t n1_effect   = (note1 >> 12) & 0x7;
            uint8_t n2_pitch    = note2 & 0x3F;
            uint8_t n2_waveform = ((note2 >> 6) & 0x7) + ((note2 & 0x8000) ? 8 : 0);
            uint8_t n2_volume   = (note2 >> 9) & 0x7;
            uint8_t n2_effect   = (note2 >> 12) & 0x7;
            uint8_t byte_a = n1_pitch;
            uint8_t byte_b = (n1_waveform << 4) | n1_volume;
            uint8_t byte_c = (n1_effect   << 4) | (n2_pitch >> 4);
            uint8_t byte_d = ((n2_pitch & 0xF) << 4) | n2_waveform;
            uint8_t byte_e = (n2_volume << 4) | n2_effect;
            if (fprintf(f, "%02x%02x%02x%02x%02x", byte_a, byte_b, byte_c, byte_d, byte_e) < 0)
                return -1;
        }
        if (fprintf(f, "\n") < 0)
            return -1;
    }
    return 0;
}

static int write_music(FILE *f, const uint8_t *src)
{
    if (!f || !src) {
        errno = EINVAL;
        return -1;
    }

    // Find last entry that is not the 0x41 0x42 0x43 0x44 pattern
    int music_entries = 0;
    for (int i = 0; i < 64; i++) {
        uint8_t b0 = src[i*4];
        uint8_t b1 = src[i*4+1];
        uint8_t b2 = src[i*4+2];
        uint8_t b3 = src[i*4+3];

        // Check if this entry matches the 0x41 0x42 0x43 0x44 pattern
        if (b0 == 0x41 && b1 == 0x42 && b2 == 0x43 && b3 == 0x44) {
            // Check if all remaining entries are the same pattern
            bool all_pattern = true;
            for (int j = i; j < 64; j++) {
                if (src[j*4] != 0x41 || src[j*4+1] != 0x42 ||
                    src[j*4+2] != 0x43 || src[j*4+3] != 0x44) {
                    all_pattern = false;
                    break;
                }
            }
            if (all_pattern) {
                // Found start of trailing pattern, music_entries is already i
                break;
            }
        }
        music_entries = i + 1;
    }

    for (int i = 0; i < music_entries; i++) {
        uint8_t b0 = src[i*4];
        uint8_t b1 = src[i*4+1];
        uint8_t b2 = src[i*4+2];
        uint8_t b3 = src[i*4+3];

        uint8_t flags = ((b0 >> 7) & 1) | (((b1 >> 7) & 1) << 1)
                      | (((b2 >> 7) & 1) << 2) | (((b3 >> 7) & 1) << 3);
        if (fprintf(f, "%02x %02x%02x%02x%02x\n",
                    flags, b0 & 0x7F, b1 & 0x7F, b2 & 0x7F, b3 & 0x7F) < 0)
            return -1;
    }
    return 0;
}

int write_cart_p8(const char *path, const char *lua_script, const uint8_t *memory, const uint8_t *label)
{
    if (!path || !memory) {
        errno = EINVAL;
        return -1;
    }

    FILE *f = fopen(path, "w");
    if (!f) return -1;

    if (fprintf(f, "pico-8 cartridge // http://www.pico-8.com\nversion 43\n__lua__\n") < 0)
        goto error;

    if (lua_script && *lua_script) {
        const char *p = lua_script;
        for (; *p; p++) {
            uint8_t c = *p;
            if (c < 32 || c >= 127) {
                bool found = false;
                for (int i=0; i<sizeof(p8_symbols)/sizeof(p8_symbol_t); i++) {
                    if (c == p8_symbols[i].index) {
                        if (fwrite(p8_symbols[i].encoding, 1, p8_symbols[i].length, f) != p8_symbols[i].length)
                            goto error;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    if (fputc(*p, f) == EOF)
                        goto error;
                }
            } else {
                if (fputc(*p, f) == EOF)
                    goto error;
            }
        }
        if (p == lua_script || p[-1] != '\n') {
            if (fputc('\n', f) == EOF)
                goto error;
        }
    } else {
        if (fprintf(f, "\n") < 0)
            goto error;
    }

    // GFX: 0x0000-0x1FFF, 128 lines x 64 bytes, each byte NIBBLE_SWAP'd before output
    // Find last non-zero row
    int gfx_rows = 0;
    for (int row = 0; row < 128; row++) {
        for (int col = 0; col < 64; col++) {
            if (NIBBLE_SWAP(memory[row * 64 + col]) != 0) {
                gfx_rows = row + 1;
                break;
            }
        }
    }
    if (gfx_rows > 0) {
        if (fprintf(f, "__gfx__\n") < 0)
            goto error;
        for (int row = 0; row < gfx_rows; row++) {
            for (int col = 0; col < 64; col++) {
                if (fprintf(f, "%02x", (uint8_t)NIBBLE_SWAP(memory[row * 64 + col])) < 0)
                    goto error;
            }
            if (fprintf(f, "\n") < 0)
                goto error;
        }
    }

    // GFF: 0x3000-0x30FF, 2 lines x 128 bytes
    // Find last non-zero row
    int gff_rows = 0;
    for (int row = 0; row < 2; row++) {
        for (int col = 0; col < 128; col++) {
            if (memory[MEMORY_SPRITEFLAGS + row * 128 + col] != 0) {
                gff_rows = row + 1;
                break;
            }
        }
    }
    if (gff_rows > 0) {
        if (fprintf(f, "__gff__\n") < 0)
            goto error;
        for (int row = 0; row < gff_rows; row++) {
            for (int col = 0; col < 128; col++) {
                if (fprintf(f, "%02x", memory[MEMORY_SPRITEFLAGS + row * 128 + col]) < 0)
                    goto error;
            }
            if (fprintf(f, "\n") < 0)
                goto error;
        }
    }

    // MAP: 0x2000-0x2FFF, 32 lines x 128 bytes
    // Find last non-zero row
    int map_rows = 0;
    for (int row = 0; row < 32; row++) {
        for (int col = 0; col < 128; col++) {
            if (memory[MEMORY_MAP + row * 128 + col] != 0) {
                map_rows = row + 1;
                break;
            }
        }
    }
    if (map_rows > 0) {
        if (fprintf(f, "__map__\n") < 0)
            goto error;
        for (int row = 0; row < map_rows; row++) {
            for (int col = 0; col < 128; col++) {
                if (fprintf(f, "%02x", memory[MEMORY_MAP + row * 128 + col]) < 0)
                    goto error;
            }
            if (fprintf(f, "\n") < 0)
                goto error;
        }
    }

    // SFX: 64 entries x 68 bytes
    // Check if any entry has non-zero data
    bool sfx_has_data = false;
    for (int entry = 0; entry < 64; entry++) {
        const uint8_t *e = memory + MEMORY_SFX + entry * 68;
        for (int i = 0; i < 68; i++) {
            if (e[i] != 0) {
                sfx_has_data = true;
                break;
            }
        }
        if (sfx_has_data) break;
    }
    if (sfx_has_data) {
        if (fprintf(f, "__sfx__\n") < 0)
            goto error;
        if (write_sfx(f, memory + MEMORY_SFX) < 0)
            goto error;
    }

    // Music: 64 patterns x 4 bytes
    // Check if any entry is not the 0x41 0x42 0x43 0x44 pattern
    bool music_has_data = false;
    for (int i = 0; i < 64; i++) {
        uint8_t b0 = memory[MEMORY_MUSIC + i*4];
        uint8_t b1 = memory[MEMORY_MUSIC + i*4+1];
        uint8_t b2 = memory[MEMORY_MUSIC + i*4+2];
        uint8_t b3 = memory[MEMORY_MUSIC + i*4+3];

        // Check if this entry is not the pattern
        if (b0 != 0x41 || b1 != 0x42 || b2 != 0x43 || b3 != 0x44) {
            music_has_data = true;
            break;
        }
    }
    if (music_has_data) {
        if (fprintf(f, "__music__\n") < 0)
            goto error;
        if (write_music(f, memory + MEMORY_MUSIC) < 0)
            goto error;
    }

    if (label) {
        // Check if label is all zeros
        bool label_all_zeros = true;
        for (int i = 0; i < 128 * 128; i++) {
            if (label[i] != 0) {
                label_all_zeros = false;
                break;
            }
        }
        if (!label_all_zeros) {
            if (fprintf(f, "__label__\n") < 0)
                goto error;
            const char hex_chars[] = "0123456789abcdefghijklmnopqrstuv";
            for (int y = 0; y < 128; y++) {
                for (int x = 0; x < 128; x++) {
                    uint8_t color = label[y * 128 + x];
                    if (fprintf(f, "%c", hex_chars[color]) < 0)
                        goto error;
                }
                if (fprintf(f, "\n") < 0)
                    goto error;
            }
        }
    }

    if (fprintf(f, "\n") < 0)
        goto error;
    if (fclose(f) != 0)
        return -1;
    return 0;

error:
    {
        int saved_errno = errno;
        fclose(f);
        errno = saved_errno;
    }
    return -1;
}
