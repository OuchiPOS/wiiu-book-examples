#include "receipt.h"
#include <ctype.h>
#include <stdbool.h>
#include <string.h>

int render_receipt(FILE *file, const char *message, char output[33])
{
    const char *layout[] = {"START", "DISPLAY", "PAGE_WIDTH", "32",
        "PAGE_LENGTH", "0", "IMAGE", "REPORT_HDR",
        "+@xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", "msg", "EXIT"};
    size_t step = 0;
    char token[64];
    int c;
    while ((c = fgetc(file)) != EOF) {
        if (isspace(c)) continue;
        if (c == '/') {
            if (fgetc(file) != '*') return -1;
            int last = 0;
            do {
                c = fgetc(file);
                if (c == EOF) return -1;
                if (last == '*' && c == '/') break;
                last = c;
            } while (true);
            continue;
        }
        size_t length = 0;
        do {
            if (length == sizeof(token)-1 || c == 0) return -1;
            token[length++] = (char)c;
            c = fgetc(file);
        } while (c != EOF && !isspace(c) && c != '/');
        if (c == '/') ungetc(c, file);
        token[length] = 0;
        if (step >= sizeof(layout)/sizeof(layout[0]) ||
            strcmp(token, layout[step++]) != 0) return -1;
    }
    size_t length = strlen(message);
    if (ferror(file) || step != sizeof(layout)/sizeof(layout[0]) ||
        length == 0 || length > 32) return -1;
    memcpy(output, message, length);
    output[length] = '\n';
    return (int)length + 1;
}

// Styled transactions use US followed by 'A' + a five-bit style mask.
// Each transition emits only the ESC/POS settings that actually change.
int read_transaction(FILE *file, char *out, size_t capacity)
{
    const char header[] = "RTS-STYLES-1\n";
    char prefix[sizeof(header)-1];
    int styled = fread(prefix, 1, sizeof(prefix), file) == sizeof(prefix)
                 && memcmp(prefix, header, sizeof(prefix)) == 0;
    if (!styled && fseek(file, 0, SEEK_SET)) return -1;
    unsigned current = 0;
    size_t n = 0;
    int c;
    while ((c = fgetc(file)) != EOF) {
        if (!styled || c != 0x1f) {
            if (n == capacity) return -1;
            out[n++] = (char)c;
            continue;
        }
        int next = fgetc(file) - 'A';
        if (next < 0 || next > 31) return -1;
        const unsigned char commands[][4] = {
            {1, 0x1b, 'E', next & 1},
            {2, 0x1b, '-', (next >> 1) & 1},
            {4, 0x1d, 'B', (next >> 2) & 1},
            {24, 0x1d, '!', ((next & 8) ? 16 : 0) | ((next >> 4) & 1)}
        };
        for (size_t i = 0; i < sizeof(commands)/sizeof(commands[0]); ++i) {
            if ((current ^ next) & commands[i][0]) {
                if (capacity - n < 3) return -1;
                memcpy(out+n, commands[i]+1, 3);
                n += 3;
            }
        }
        current = next;
    }
    return current || ferror(file) ? -1 : (int)n;
}
