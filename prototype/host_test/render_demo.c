// Renders the demo screens to raw 30,000-byte frames that tools/epd-preview.html
// opens directly. Usage: render_demo <output-directory>

#include <stdio.h>
#include <string.h>

#include "demo_screen.h"

static int write_frame(const char *dir, const char *name, const uint8_t *frame)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *out = fopen(path, "wb");
    if (out == NULL || fwrite(frame, 1, HICHI_GFX_FRAME_BYTES, out) != HICHI_GFX_FRAME_BYTES) {
        perror(path);
        if (out != NULL) {
            fclose(out);
        }
        return 1;
    }
    fclose(out);
    printf("wrote %s\n", path);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <output-directory>\n", argv[0]);
        return 2;
    }
    static uint8_t frame[HICHI_GFX_FRAME_BYTES];
    demo_screen_draw(frame);
    int failed = write_frame(argv[1], "demo_screen.bin", frame);
    memset(frame, 0, sizeof(frame));
    demo_test_pattern_draw(frame);
    failed |= write_frame(argv[1], "test_pattern.bin", frame);
    return failed;
}
