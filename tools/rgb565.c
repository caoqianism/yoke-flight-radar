#include <stdio.h>
#include <stdint.h>

int main(void) {
    uint8_t row[320 * 2], rgb[320 * 3];
    while (fread(row, 1, sizeof(row), stdin) == sizeof(row)) {
        for (int i = 0; i < 320; ++i) {
            unsigned v = (row[2*i] << 8) | row[2*i+1];
            rgb[3*i] = (v >> 8) & 248;
            rgb[3*i + 1] = (v >> 3) & 252;
            rgb[3*i + 2] = (v & 31) << 3;
        }
        if (fwrite(rgb, 1, sizeof(rgb), stdout) != sizeof(rgb)) return 1;
    }
    return ferror(stdin);
}
