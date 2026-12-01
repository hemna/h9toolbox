#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t ticks;
#define STACK_TICK ticks
#include "stack_shift.c"

static unsigned polls, rectangles, saw_title;

unsigned h9_key(void)
{
    static const unsigned keys[] = {
        0, KEY_TURN, KEY_TURN, KEY_LEFT, KEY_LEFT, KEY_DROP, KEY_DROP,
        KEY_STAR, KEY_STAR, 0, 0, KEY_STAR, KEY_STAR, H9_KEY_BACK, H9_KEY_BACK,
    };
    assert(polls < sizeof keys / sizeof keys[0]);
    return keys[polls++];
}

void h9_delay(unsigned units)
{
    ticks += units;
}

void gfx_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    (void)color;
    assert(w && h && x + w <= H9_WIDTH && y + h <= H9_HEIGHT);
    rectangles++;
}

unsigned gfx_text(unsigned x, unsigned y, const char *text, unsigned max,
                  unsigned scale, uint16_t fg, uint16_t bg)
{
    (void)fg;
    (void)bg;
    unsigned count = 0;
    while (count < max && text[count]) count++;
    assert(x + count * 6 * scale <= H9_WIDTH && y + 8 * scale <= H9_HEIGHT);
    if (!strcmp(text, "TETRIS")) saw_title = count == 6;
    return x + count * 6 * scale;
}

int main(void)
{
    for (unsigned i = 0; i < PIECE_COUNT; i++) {
        uint16_t shape = pieces[i];
        for (unsigned j = 0; j < 4; j++) shape = rotate(shape);
        assert(shape == pieces[i]);
    }
    assert(!fits(pieces[0], -1, 0));
    assert(!fits(pieces[0], WIDTH - 1, 0));
    mask = pieces[0];
    active = 1;
    block_x = 2;
    block_y = 0;
    for (int y = HEIGHT - 2; y < HEIGHT; y++) {
        memset(board[y], 2, WIDTH);
        board[y][2] = 0;
    }
    board[HEIGHT - 3][1] = 3;
    assert(landing() == HEIGHT - 3);
    turn();
    assert(mask == 0x009);
    block_y = landing();
    assert(block_y == HEIGHT - 2);
    lock();
    charge = GOAL - 3;
    clear_rows();
    assert(charge == GOAL && board[HEIGHT - 1][1] == 3 && board[HEIGHT - 2][1] == 0);

    memset(board, 0, sizeof board);
    charge = 0;
    assert(module_main(NULL, 0) == 0);
    assert(saw_title && polls == 15 && rectangles > HEIGHT * WIDTH);
    int blocks = 0;
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) blocks += board[y][x] != 0;
    assert(blocks == 2 || blocks == 3 || blocks == 5);

    puts("tetris ok");
    return 0;
}
