/* SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef KISS_FRAME_H
#define KISS_FRAME_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
enum { KISS_COLS = 60, KISS_ROWS = 22, KISS_CELLS = KISS_COLS * KISS_ROWS };
typedef struct {
    uint16_t staging[KISS_CELLS], visible[KISS_CELLS];
    int valid;
} kiss_frame;

/* DisplayPort writes retain their individual page attributes. Only DRAW
 * publishes staged cells; a clipped string never wraps into another row. */
static int kiss_frame_feed(kiss_frame *frame, const unsigned char *data, size_t len) {
    if (!len || len > 256) return 0;
    switch (data[0]) {
    case 1:
        memset(frame, 0, sizeof *frame);
        frame->valid = 1;
        return 1;
    case 2:
        memset(frame->staging, 0, sizeof frame->staging);
        break;
    case 3:
        if (len < 4 || data[1] >= KISS_ROWS || data[2] >= KISS_COLS) break;
        for (size_t i = 4, col = data[2]; i < len && col < KISS_COLS && data[i]; i++, col++)
            frame->staging[data[1] * KISS_COLS + col] = data[i] | ((data[3] & 3u) << 8);
        break;
    case 4:
        memcpy(frame->visible, frame->staging, sizeof frame->visible);
        frame->valid = 1;
        return 1;
    }
    return 0;
}
#endif
