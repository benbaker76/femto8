/*
 * p8_lua_helper.h
 *
 *  Created on: Dec 26, 2023
 *      Author: bbaker
 */

#ifndef P8_LUA_HELPER_H
#define P8_LUA_HELPER_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include "p8_emu.h"
#include "p8_input.h"
#include "p8_symbols.h"
#include "pico_font.h"

static inline void clear_screen(int color);
static inline void draw_circ(int x, int y, int r, int col, int fillp);
static inline void draw_circ_mask(int x, int y, int r, int col, int fillp, int mask);
static inline void draw_circfill(int x, int y, int r, int col, int fillp);
static inline void draw_circfill_mask(int x, int y, int r, int col, int fillp, int mask);
static inline void draw_oval(int x0, int y0, int x1, int y1, int col, int fillp);
static inline void draw_ovalfill(int x0, int y0, int x1, int y1, int col, int fillp);
static inline void draw_sprite(int n, int left, int top, bool flip_x, bool flip_y);
static inline void draw_scaled_sprite(int sx, int sy, int sw, int sh, int dx, int dy, float scale_x, float scale_y, bool flip_x, bool flip_y);
static inline void draw_sprites(int n, int x, int y, int w, int h, bool flip_x, bool flip_y);
static inline void draw_hline(int x0, int x1, int y, int col, int fillp);
static inline void draw_vline(int x, int y0, int y1, int col, int fillp);
static inline void draw_line(int x0, int y0, int x1, int y1, int col, int fillp);
static inline void draw_char(int n, int left, int top, int col);
static inline void draw_rect(int x0, int y0, int x1, int y1, int col, int fillp);
static inline void draw_rectfill(int x0, int y0, int x1, int y1, int col, int fillp);
static inline uint8_t gfx_addr_get(int x, int y, uint8_t *memory, int size);
static inline int gfx_addr_remap(int location);
static inline uint8_t gfx_get(int x, int y, int location, int size);
static inline void gfx_set(int x, int y, int location, int size, int col);
static inline void camera_get(int *x, int *y);
static inline void camera_set(int x, int y);
static inline uint8_t pencolor_get(void);
static inline void pencolor_set(uint8_t col);
static inline uint8_t color_get(int type, int index);
static inline void color_set(int type, int index, int col);
static inline void clip_get(int *x0, int *y0, int *x1, int *y1);
static inline void clip_set(int x, int y, int w, int h);
static inline void cursor_get(int *x, int *y);
static inline void cursor_set(int x, int y, int col);
static inline void pixel_set(int x, int y, int c, int fillp, int draw_type);
static inline void draw_simple_text(const char *str, int x, int y, int col);
static inline bool is_button_set(int index, int button, bool prev_buttons);
static inline int map_cell_addr(int celx, int cely);
static inline void map_set(int celx, int cely, int snum);
static inline uint8_t map_get(int celx, int cely);
static inline void reset_color(void);
static inline int scroll(int y, int line_height);
static inline int scroll_newline(int y);
static inline void left_margin_set(int x);
static inline int left_margin_get(void);

// Precomputed state for drawing many pixels in "plain" mode: no fill pattern,
// no secondary palette and no read/write mask, so a pixel is just its draw
// palette colour written to the screen. plain_ctx_init() returns false when
// the current draw state needs the general pixel_set() path instead.
typedef struct {
    int cx, cy;           // camera
    int x0, y0, x1, y1;   // clip rectangle intersected with the screen (x1/y1 exclusive)
    uint8_t *screen;
} plain_ctx_t;

static inline bool plain_ctx_init(plain_ctx_t *p, int c, int draw_type)
{
    if ((c & 0x1000) || m_memory[MEMORY_RW_MASK] != 0xff)
        return false;
    uint8_t attr = m_memory[MEMORY_FILLP_ATTR];
    if (draw_type == DRAWTYPE_GRAPHIC) {
        if (m_memory[MEMORY_FILLP] | m_memory[MEMORY_FILLP + 1] | (attr & 4))
            return false;
    } else if (draw_type == DRAWTYPE_SPRITE) {
        if (attr & 2)
            return false;
    }
    camera_get(&p->cx, &p->cy);
    clip_get(&p->x0, &p->y0, &p->x1, &p->y1);
    if (p->x1 > P8_WIDTH) p->x1 = P8_WIDTH;
    if (p->y1 > P8_HEIGHT) p->y1 = P8_HEIGHT;
    p->screen = &m_memory[gfx_addr_remap(MEMORY_SCREEN)];
    return true;
}

// Write colour col (0-15) at screen coordinates x, y (camera not applied) if
// inside the clip rectangle.
static inline void plain_put(const plain_ctx_t *p, int x, int y, uint8_t col)
{
    if (x < p->x0 || x >= p->x1 || y < p->y0 || y >= p->y1)
        return;
    uint8_t *b = &p->screen[(x >> 1) + y * 64];
    *b = (x & 1) ? (col << 4) | (*b & 0x0f) : (*b & 0xf0) | col;
}

// Fill pixels x0..x1 (inclusive, 0 <= x0 <= x1 < P8_WIDTH) of one screen row
// with colour c (0-15), ignoring fill patterns and the read/write mask.
static inline void fill_span(uint8_t *row, int x0, int x1, uint8_t c)
{
    if (x0 & 1) {
        row[x0 >> 1] = (c << 4) | (row[x0 >> 1] & 0x0f);
        if (++x0 > x1)
            return;
    }
    if (!(x1 & 1)) {
        row[x1 >> 1] = (row[x1 >> 1] & 0xf0) | c;
        if (--x1 < x0)
            return;
    }
    memset(row + (x0 >> 1), c * 0x11, (x1 - x0 + 1) >> 1);
}

static inline void clear_screen(int color)
{
    color = color_get(PALTYPE_DRAW, color);

    if (m_memory[MEMORY_RW_MASK] == 0xff) {
        memset(&m_memory[gfx_addr_remap(MEMORY_SCREEN)], (color & 0xf) * 0x11, MEMORY_SCREEN_SIZE);
    } else {
        for (int y = 0; y < P8_HEIGHT; y++)
            for (int x = 0; x < P8_WIDTH; x++)
                gfx_set(x, y, MEMORY_SCREEN, MEMORY_SCREEN_SIZE, color);
    }

    clip_set(0, 0, P8_WIDTH, P8_HEIGHT);
    cursor_set(0, 0, -1);
}

static inline int dash_direction_x(int facing)
{
    return 0;
}

static inline int dash_direction_y(int facing)
{
    return 0;
}

// Returns true if the world-space bounding box [wx0,wy0]..[wx1,wy1] is entirely
// outside the effective clip region (clip rect intersected with screen bounds).
static inline bool is_bbox_offscreen(int wx0, int wy0, int wx1, int wy1)
{
    int cx, cy;
    camera_get(&cx, &cy);
    int ccx0, ccy0, ccx1, ccy1;
    clip_get(&ccx0, &ccy0, &ccx1, &ccy1);
    if (ccx0 < 0) ccx0 = 0;
    if (ccy0 < 0) ccy0 = 0;
    if (ccx1 > P8_WIDTH)  ccx1 = P8_WIDTH;
    if (ccy1 > P8_HEIGHT) ccy1 = P8_HEIGHT;
    int sx0 = wx0 - cx, sy0 = wy0 - cy;
    int sx1 = wx1 - cx, sy1 = wy1 - cy;
    return sx1 < ccx0 || sx0 >= ccx1 || sy1 < ccy0 || sy0 >= ccy1;
}

static inline void draw_oval_segment(int xc, int yc, int x, int y, int r, int xr, int yr, int col, int fillp, int mask)
{
    // Scale the circle point (x, y) to the oval. For circles xr == yr == r,
    // so skip the multiplies and divides.
    int xx = xr == r ? x : x * xr / r;
    int yy = yr == r ? y : y * yr / r;
    int yx = xr == r ? y : y * xr / r;
    int xy = yr == r ? x : x * yr / r;
    plain_ctx_t p;
    if (plain_ctx_init(&p, col, DRAWTYPE_GRAPHIC)) {
        uint8_t c = color_get(PALTYPE_DRAW, col) & 0xf;
        xc -= p.cx;
        yc -= p.cy;
        if (mask & 1) plain_put(&p, xc + xx, yc + yy, c);
        if (mask & 2) plain_put(&p, xc - xx, yc + yy, c);
        if (mask & 4) plain_put(&p, xc + xx, yc - yy, c);
        if (mask & 8) plain_put(&p, xc - xx, yc - yy, c);
        if (mask & 16) plain_put(&p, xc + yx, yc + xy, c);
        if (mask & 32) plain_put(&p, xc - yx, yc + xy, c);
        if (mask & 64) plain_put(&p, xc + yx, yc - xy, c);
        if (mask & 128) plain_put(&p, xc - yx, yc - xy, c);
        return;
    }
    if (mask & 1)
        pixel_set(xc + xx, yc + yy, col, fillp, DRAWTYPE_GRAPHIC);
    if (mask & 2)
        pixel_set(xc - xx, yc + yy, col, fillp, DRAWTYPE_GRAPHIC);
    if (mask & 4)
        pixel_set(xc + xx, yc - yy, col, fillp, DRAWTYPE_GRAPHIC);
    if (mask & 8)
        pixel_set(xc - xx, yc - yy, col, fillp, DRAWTYPE_GRAPHIC);
    if (mask & 16)
        pixel_set(xc + yx, yc + xy, col, fillp, DRAWTYPE_GRAPHIC);
    if (mask & 32)
        pixel_set(xc - yx, yc + xy, col, fillp, DRAWTYPE_GRAPHIC);
    if (mask & 64)
        pixel_set(xc + yx, yc - xy, col, fillp, DRAWTYPE_GRAPHIC);
    if (mask & 128)
        pixel_set(xc - yx, yc - xy, col, fillp, DRAWTYPE_GRAPHIC);
}

static inline void draw_oval_mask(int xc, int yc, int xr, int yr, int col, int fillp, int mask)
{
    int r = MAX(xr, yr);
    if (r <= 0)
        return;
    if (is_bbox_offscreen(xc - xr, yc - yr, xc + xr, yc + yr)) return;
    int x = 0, y = abs(r);
    int d = 3 - 2 * abs(r);

    draw_oval_segment(xc, yc, x, y, r, xr, yr, col, fillp, mask);

    while (y >= x)
    {
        x++;

        if (d > 0)
        {
            y--;
            d = d + 4 * (x - y) + 10;
        }
        else
            d = d + 4 * x + 6;

        draw_oval_segment(xc, yc, x, y, r, xr, yr, col, fillp, mask);
    }
}

static inline void draw_circ_mask(int xc, int yc, int r, int col, int fillp, int mask)
{
    draw_oval_mask(xc, yc, r, r, col, fillp, mask);
}

static inline void draw_circ(int xc, int yc, int r, int col, int fillp)
{
    draw_circ_mask(xc, yc, r, col, fillp, 0xff);
}

static inline void draw_line(int x0, int y0, int x1, int y1, int col, int fillp)
{
    if (is_bbox_offscreen(MIN(x0, x1), MIN(y0, y1), MAX(x0, x1), MAX(y0, y1))) return;
    if (y0 == y1) {
        draw_hline(MIN(x0, x1), y0, MAX(x0, x1), col, fillp);
        return;
    }
    if (x0 == x1) {
        draw_vline(x0, MIN(y0, y1), MAX(y0, y1), col, fillp);
        return;
    }
    int dx = abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    plain_ctx_t p;
    bool plain = plain_ctx_init(&p, col, DRAWTYPE_GRAPHIC);
    uint8_t c = color_get(PALTYPE_DRAW, col) & 0xf;

    while (true)
    {
        if (plain)
            plain_put(&p, x0 - p.cx, y0 - p.cy, c);
        else
            pixel_set(x0, y0, col, fillp, DRAWTYPE_GRAPHIC);

        if (x0 == x1 && y0 == y1)
            break;

        int e2 = 2 * err;

        if (e2 >= dy)
        {
            err += dy;

            x0 += sx;
        }

        if (e2 <= dx)
        {
            err += dx;
            y0 += sy;
        }
    }
}

static inline void draw_hline(int x0, int y, int x1, int col, int fillp)
{
    uint16_t fillp_reg = m_memory[MEMORY_FILLP] | (m_memory[MEMORY_FILLP + 1] << 8);
    bool fillp_graphics_secondary = (m_memory[MEMORY_FILLP_ATTR] & 4) != 0;
    if ((col & 0x1000) == 0 && fillp_reg == 0 && !fillp_graphics_secondary && m_memory[MEMORY_RW_MASK] == 0xff) {
        // Optimized version for common case: no fillp, no rw mask.
        int cx, cy;
        camera_get(&cx, &cy);
        x0 -= cx;
        y -= cy;
        x1 -= cx;
        int cx0, cy0, cx1, cy1;
        clip_get(&cx0, &cy0, &cx1, &cy1);

        if (y < cy0 || y >= cy1 || y < 0 || y >= P8_HEIGHT) return;

        // Clip rect right edge is exclusive
        if (x0 < cx0) x0 = cx0;
        if (x1 > cx1 - 1) x1 = cx1 - 1;
        if (x0 < 0) x0 = 0;
        if (x1 > P8_WIDTH - 1) x1 = P8_WIDTH - 1;

        if (x0 > x1) return;  // entirely off-screen after clipping

        uint8_t *row = &m_memory[gfx_addr_remap(MEMORY_SCREEN) + y * 64];
        fill_span(row, x0, x1, color_get(PALTYPE_DRAW, col) & 0xf);
        return;
    }

    for (int x=x0;x<=x1;x++)
        pixel_set(x, y, col, fillp, DRAWTYPE_GRAPHIC);
}

static inline void draw_vline(int x, int y0, int y1, int col, int fillp)
{
    plain_ctx_t p;
    if (plain_ctx_init(&p, col, DRAWTYPE_GRAPHIC)) {
        x -= p.cx;
        y0 -= p.cy;
        y1 -= p.cy;
        if (x < p.x0 || x >= p.x1) return;
        if (y0 < p.y0) y0 = p.y0;
        if (y1 > p.y1 - 1) y1 = p.y1 - 1;
        uint8_t c = color_get(PALTYPE_DRAW, col) & 0xf;
        uint8_t *b = &p.screen[(x >> 1) + y0 * 64];
        if (x & 1) {
            for (int y = y0; y <= y1; y++, b += 64)
                *b = (c << 4) | (*b & 0x0f);
        } else {
            for (int y = y0; y <= y1; y++, b += 64)
                *b = (*b & 0xf0) | c;
        }
        return;
    }
    for (int y=y0;y<=y1;y++)
        pixel_set(x, y, col, fillp, DRAWTYPE_GRAPHIC);
}

static inline void draw_ovalfill_segment(int xc, int yc, int x, int y, int r, int xr, int yr, int col, int fillp, int mask)
{
    // See draw_oval_segment().
    int xx = xr == r ? x : x * xr / r;
    int yy = yr == r ? y : y * yr / r;
    int yx = xr == r ? y : y * xr / r;
    int xy = yr == r ? x : x * yr / r;
    if (mask & 1)
        draw_hline(xc, yc + yy, xc + xx, col, fillp);
    if (mask & 2)
        draw_hline(xc - xx, yc + yy, xc, col, fillp);
    if (mask & 4)
        draw_hline(xc, yc - yy, xc + xx, col, fillp);
    if (mask & 8)
        draw_hline(xc - xx, yc - yy, xc, col, fillp);
    if (mask & 16)
        draw_hline(xc, yc + xy, xc + yx, col, fillp);
    if (mask & 32)
        draw_hline(xc - yx, yc + xy, xc, col, fillp);
    if (mask & 64)
        draw_hline(xc, yc - xy, xc + yx, col, fillp);
    if (mask & 128)
        draw_hline(xc - yx, yc - xy, xc, col, fillp);
}

static inline bool fillp_invert_enabled(int color)
{
    return (m_memory[MEMORY_COLOR_FILLP] & 0x2) == 0x2 && (color & 0x1800) == 0x1800;
}

static inline bool point_in_oval(int x, int y, int xc, int yc, int xr, int yr)
{
    if (xr < 0 || yr < 0)
        return false;
    else if (xr == 0 || yr == 0)
        return x - xc == 0 && y - yc == 0;

    int dx = x - xc;
    int dy = y - yc;
    int64_t lhs = (int64_t)dx * dx * yr * yr + (int64_t)dy * dy * xr * xr;
    int64_t rhs = (int64_t)xr * xr * yr * yr;
    return lhs <= rhs;
}

static inline void draw_ovalfill_mask(int xc, int yc, int xr, int yr, int col, int fillp, int mask)
{
    int r = MAX(xr, yr);
    if (r == 0 && !fillp_invert_enabled(col)) {
        pixel_set(xc, yc, col, fillp, DRAWTYPE_GRAPHIC);
        return;
    } else if (r < 0) {
        return;
    }
    if (!fillp_invert_enabled(col) && is_bbox_offscreen(xc - xr, yc - yr, xc + xr, yc + yr)) return;

    if (fillp_invert_enabled(col)) {
        int cx, cy;
        camera_get(&cx, &cy);
        int clip_x0, clip_y0, clip_x1, clip_y1;
        clip_get(&clip_x0, &clip_y0, &clip_x1, &clip_y1);

        for (int y = clip_y0+cy; y < clip_y1+cy; y++) {
            for (int x = clip_x0+cx; x < clip_x1+cx; x++) {
                if (!point_in_oval(x, y, xc, yc, xr, yr))
                    pixel_set(x, y, col, fillp, DRAWTYPE_GRAPHIC);
            }
        }
        return;
    }

    int x = 0, y = abs(r);
    int d = 3 - 2 * abs(r);

    draw_ovalfill_segment(xc, yc, x, y, r, xr, yr, col, fillp, mask);

    while (y >= x)
    {
        x++;

        if (d > 0)
        {
            y--;
            d = d + 4 * (x - y) + 10;
        }
        else
            d = d + 4 * x + 6;

        draw_ovalfill_segment(xc, yc, x, y, r, xr, yr, col, fillp, mask);
    }
}

static inline void draw_circfill_mask(int xc, int yc, int r, int col, int fillp, int mask)
{
    draw_ovalfill_mask(xc, yc, r, r, col, fillp, mask);
}

static inline void draw_circfill(int xc, int yc, int r, int col, int fillp)
{
    draw_circfill_mask(xc, yc, r, col, fillp, 0xff);
}

static inline void draw_rect(int x0, int y0, int x1, int y1, int col, int fillp)
{
    if (is_bbox_offscreen(x0, y0, x1, y1)) return;
    draw_hline(x0, y0, x1, col, fillp);
    draw_hline(x0, y1, x1, col, fillp);
    draw_vline(x0, y0, y1, col, fillp);
    draw_vline(x1, y0, y1, col, fillp);
}

static inline bool point_in_rect(int x, int y, int x0, int y0, int x1, int y1)
{
    return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

static inline void draw_rectfill(int x0, int y0, int x1, int y1, int col, int fillp)
{
    uint16_t fillp_reg = m_memory[MEMORY_FILLP] | (m_memory[MEMORY_FILLP + 1] << 8);
    bool fillp_graphics_secondary = (m_memory[MEMORY_FILLP_ATTR] & 4) != 0;
    bool invert = fillp_invert_enabled(col);
    if (!invert && (col & 0x1000) == 0 && fillp_reg == 0 && !fillp_graphics_secondary && m_memory[MEMORY_RW_MASK] == 0xff) {
        // Optimized version for common case: no fillp, no rw mask.
        int cx, cy;
        camera_get(&cx, &cy);
        x0 -= cx;
        y0 -= cy;
        x1 -= cx;
        y1 -= cy;
        int cx0, cy0, cx1, cy1;
        clip_get(&cx0, &cy0, &cx1, &cy1);

        // Clip rect right/bottom edges are exclusive
        if (x0 < cx0) x0 = cx0;
        if (y0 < cy0) y0 = cy0;
        if (x1 > cx1 - 1) x1 = cx1 - 1;
        if (y1 > cy1 - 1) y1 = cy1 - 1;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > P8_WIDTH - 1) x1 = P8_WIDTH - 1;
        if (y1 > P8_HEIGHT - 1) y1 = P8_HEIGHT - 1;

        if (x0 > x1 || y0 > y1) return;  // entirely off-screen after clipping

        uint8_t *row = &m_memory[gfx_addr_remap(MEMORY_SCREEN) + y0 * 64];
        uint8_t c = color_get(PALTYPE_DRAW, col) & 0xf;
        for (int y = y0; y <= y1; y++, row += 64)
            fill_span(row, x0, x1, c);
        return;
    }

    if (invert) {
        int cx, cy;
        camera_get(&cx, &cy);
        int clip_x0, clip_y0, clip_x1, clip_y1;
        clip_get(&clip_x0, &clip_y0, &clip_x1, &clip_y1);

        for (int y = clip_y0+cy; y < clip_y1+cy; y++) {
            for (int x = clip_x0+cx; x < clip_x1+cx; x++) {
                if (!point_in_rect(x, y, x0, y0, x1, y1))
                    pixel_set(x, y, col, fillp, DRAWTYPE_GRAPHIC);
            }
        }
        return;
    }

    for (int x=x0;x<=x1;x++)
        for(int y=y0;y<=y1;y++)
            pixel_set(x, y, col, fillp, DRAWTYPE_GRAPHIC);
}

static inline bool point_in_round_rect(int x, int y, int left, int top, int right, int bottom, int r)
{
    if (x < left || x > right || y < top || y > bottom)
        return false;

    if (r <= 0)
        return true;

    if (x >= left + r && x <= right - r)
        return true;
    if (y >= top + r && y <= bottom - r)
        return true;

    int cx = (x < left + r) ? (left + r) : (right - r);
    int cy = (y < top + r) ? (top + r) : (bottom - r);
    return point_in_oval(x, y, cx, cy, r, r);
}

static inline void draw_oval(int x0, int y0, int x1, int y1, int col, int fillp)
{
    int x = (x0 + x1) / 2;
    int y = (y0 + y1) / 2;
    int xr = (x1 - x0) / 2;
    int yr = (y1 - y0) / 2;
    draw_oval_mask(x, y, xr, yr, col, fillp, 0xff);
}

static inline void draw_ovalfill(int x0, int y0, int x1, int y1, int col, int fillp)
{
    int x = (x0 + x1) / 2;
    int y = (y0 + y1) / 2;
    int xr = (x1 - x0) / 2;
    int yr = (y1 - y0) / 2;
    draw_ovalfill_mask(x, y, xr, yr, col, fillp, 0xff);
}

static inline void pixel_set(int x, int y, int c, int fillp, int draw_type)
{
    int cx, cy;
    camera_get(&cx, &cy);
    x -= cx;
    y -= cy;
    int x0, y0, x1, y1;
    clip_get(&x0, &y0, &x1, &y1);

    if (x >= x0 && x < x1 && y >= y0 && y < y1)
    {
        bool fillp_sprites, fillp_graphics_secondary, transparency;
        if (c & 0x1000) {
            transparency = (c & 0x100) != 0;
            fillp_sprites = (c & 0x200) != 0;
            fillp_graphics_secondary = (c & 0x400) != 0;
        } else {
            fillp = m_memory[MEMORY_FILLP] | (m_memory[MEMORY_FILLP + 1] << 8);
            transparency = (m_memory[MEMORY_FILLP_ATTR] & 1) != 0;
            fillp_sprites = (m_memory[MEMORY_FILLP_ATTR] & 2) != 0;
            fillp_graphics_secondary = (m_memory[MEMORY_FILLP_ATTR] & 4) != 0;
        }
        unsigned bit = ((3-y) & 0x3) * 4 + ((3-x) & 0x3);
        bool on = (fillp & (1 << bit)) != 0;
        bool use_fillp = (draw_type == DRAWTYPE_GRAPHIC) || (draw_type == DRAWTYPE_SPRITE && fillp_sprites);
        bool use_secondary_palette = (draw_type == DRAWTYPE_SPRITE  && fillp_sprites) || (draw_type == DRAWTYPE_GRAPHIC && fillp_graphics_secondary);
        if (!use_fillp || (use_fillp && !transparency) || !on) {
            uint8_t col;
            if (c == -1)
                c = pencolor_get();
            if (use_secondary_palette) {
                uint8_t col_draw = color_get(PALTYPE_DRAW, (uint8_t)c);
                uint8_t col_secondary = color_get(PALTYPE_SECONDARY, col_draw);
                if (on)
                    col = (col_secondary >> 4) & 0xf;
                else
                    col = col_secondary & 0xf;
            } else {
                if (use_fillp) {
                    if (on)
                        c = (c >> 4) & 0xf;
                    else
                        c = c & 0xf;
                }
                col = color_get(PALTYPE_DRAW, c);
            }
            gfx_set(x, y, MEMORY_SCREEN, MEMORY_SCREEN_SIZE, col);
        }
    }
}

static inline void draw_scaled_sprite(int sx, int sy, int sw, int sh, int dx, int dy, float scale_x, float scale_y, bool flip_x, bool flip_y)
{
    int dw = roundf(sw * scale_x);
    int dh = roundf(sh * scale_y);

    if (dw <= 0 || dh <= 0)
        return;

    bool fillp_sprites = (m_memory[MEMORY_FILLP_ATTR] & 2) != 0;
    if (!fillp_sprites && m_memory[MEMORY_RW_MASK] == 0xff) {
        int cx, cy;
        camera_get(&cx, &cy);
        int fdx = dx - cx;
        int fdy = dy - cy;
        int x0, y0, x1, y1;
        clip_get(&x0, &y0, &x1, &y1);
        if (fdx >= x0 && fdy >= y0 && fdx + dw <= x1 && fdy + dh <= y1 &&
            fdx >= 0 && fdy >= 0 && fdx + dw <= P8_WIDTH && fdy + dh <= P8_HEIGHT) {
            // Optimized version for common case: no fillp, no rw mask, fully on screen
            int base_sprite_offset = gfx_addr_remap(MEMORY_SPRITES);
            int base_screen_offset = gfx_addr_remap(MEMORY_SCREEN);
            // The upscaling loop doesn't bounds-check source pixels, so only
            // use it when the whole source rectangle is inside the sprite sheet.
            if (dw > sw && dh > sh && sw > 0 && sh > 0 &&
                sx >= 0 && sy >= 0 && sx + sw <= P8_WIDTH && sy + sh <= P8_HEIGHT) {
                int sy0 = 0;
                for (int y = 0; y < dh;)
                {
                    int sx0 = 0;
                    for (int x = 0; x < dw;)
                    {
                        int src_x = sx + (flip_x ? (sw - 1 - sx0) : sx0);
                        int src_y = sy + (flip_y ? (sh - 1 - sy0) : sy0);
                        int sprite_offset = base_sprite_offset + (src_x >> 1) + src_y * 64;
                        uint8_t index = IS_EVEN(src_x) ? m_memory[sprite_offset] & 0xF : m_memory[sprite_offset] >> 4;
                        uint8_t color = color_get(PALTYPE_DRAW, index);

                        int sx1, sy1;
                        if ((color & 0xf0) == 0) {
                            int tx = x, ty = y;
                            do {
                                x = tx;
                                do {
                                    int screen_offset = base_screen_offset + ((fdx + x) >> 1) + (fdy + ty) * 64;
                                    m_memory[screen_offset] = IS_EVEN(fdx + x) ? (m_memory[screen_offset] & 0xF0) | (color & 0xF) : (color << 4) | (m_memory[screen_offset] & 0xF);
                                    sx1 = (++x * sw) / dw;
                                } while (sx0 == sx1 && x < dw);
                                sy1 = (++ty * sh) / dh;
                            } while (sy0 == sy1 && y < dh);
                        } else {
                            do {
                                sx1 = (++x * sw) / dw;
                            } while (sx0 == sx1 && y < dh);
                        }
                        sx0 = sx1;
                    }
                    int sy1;
                    do {
                        sy1 = (++y * sh) / dh;
                    } while (sy0 == sy1 && y < dh);
                    sy0 = sy1;
                }
            } else {
                for (int y = 0; y < dh; y++)
                {
                    for (int x = 0; x < dw; x++)
                    {
                        int src_x = sx + (flip_x ? (sw - 1 - (x * sw) / dw) : (x * sw) / dw);
                        int src_y = sy + (flip_y ? (sh - 1 - (y * sh) / dh) : (y * sh) / dh);
                        if (src_x < 0 || src_x >= P8_WIDTH || src_y < 0 || src_y >= P8_HEIGHT)
                            continue;
                        int sprite_offset = base_sprite_offset + (src_x >> 1) + src_y * 64;
                        uint8_t index = IS_EVEN(src_x) ? m_memory[sprite_offset] & 0xF : m_memory[sprite_offset] >> 4;
                        uint8_t color = color_get(PALTYPE_DRAW, index);

                        if ((color & 0xf0) == 0) {
                            int screen_offset = base_screen_offset + ((fdx + x) >> 1) + (fdy + y) * 64;
                            m_memory[screen_offset] = IS_EVEN(fdx + x) ? (m_memory[screen_offset] & 0xF0) | (color & 0xF) : (color << 4) | (m_memory[screen_offset] & 0xF);
                        }
                    }
                }
            } 
            return;
        }
    }

    for (int y = 0; y < dh; y++)
    {
        for (int x = 0; x < dw; x++)
        {
            int src_x = sx + (flip_x ? (sw - 1 - (x * sw) / dw) : (x * sw) / dw);
            int src_y = sy + (flip_y ? (sh - 1 - (y * sh) / dh) : (y * sh) / dh);
            uint8_t index = gfx_get(src_x, src_y, MEMORY_SPRITES, MEMORY_SPRITES_SIZE + MEMORY_SPRITES_MAP_SIZE);
            uint8_t color = color_get(PALTYPE_DRAW, (int)index);

            if ((color & 0xf0) == 0)
                pixel_set(dx + x, dy + y, index, 0, DRAWTYPE_SPRITE);
        }
    }
}

static inline void draw_sprite(int n, int left, int top, bool flip_x, bool flip_y)
{
    if (n < 0)
        return;
    int sx = (n & 0xF) * SPRITE_WIDTH;
    int sy = (n >> 4) * SPRITE_HEIGHT;
    if (sy >= P8_HEIGHT)
        return;

    plain_ctx_t p;
    if (plain_ctx_init(&p, 0, DRAWTYPE_SPRITE)) {
        // No sprite fill pattern or read/write mask: copy the visible part
        // of the sprite row by row.
        int dx = left - p.cx;
        int dy = top - p.cy;
        int tx0 = MAX(p.x0 - dx, 0), tx1 = MIN(p.x1 - dx, SPRITE_WIDTH);
        int ty0 = MAX(p.y0 - dy, 0), ty1 = MIN(p.y1 - dy, SPRITE_HEIGHT);
        const uint8_t *pal = &m_memory[MEMORY_PALETTES + PALTYPE_DRAW * 16];
        const uint8_t *sheet = &m_memory[gfx_addr_remap(MEMORY_SPRITES) + (sx >> 1)];
        if (tx0 == 0 && tx1 == SPRITE_WIDTH && !(dx & 1)) {
            // Whole rows visible at an even x: each source byte (two pixels)
            // maps onto one destination byte.
            for (int ty = ty0; ty < ty1; ty++)
            {
                const uint8_t *src = &sheet[(sy + (flip_y ? SPRITE_HEIGHT - 1 - ty : ty)) * 64];
                uint8_t *d = &p.screen[(dy + ty) * 64 + (dx >> 1)];
                for (int k = 0; k < SPRITE_WIDTH / 2; k++)
                {
                    uint8_t b = src[k];
                    // With flip_x, source byte k lands reversed at byte 3-k.
                    uint8_t left = pal[flip_x ? b >> 4 : b & 0xf];
                    uint8_t right = pal[flip_x ? b & 0xf : b >> 4];
                    uint8_t *o = flip_x ? &d[SPRITE_WIDTH / 2 - 1 - k] : &d[k];
                    if (((left | right) & 0xf0) == 0) {
                        *o = left | (right << 4);
                    } else {
                        if ((left & 0xf0) == 0)
                            *o = (*o & 0xf0) | left;
                        if ((right & 0xf0) == 0)
                            *o = (*o & 0x0f) | (right << 4);
                    }
                }
            }
            return;
        }
        for (int ty = ty0; ty < ty1; ty++)
        {
            // Unpack the source row (4 bytes, low nibble first) into palette
            // colours in destination order.
            const uint8_t *src = &sheet[(sy + (flip_y ? SPRITE_HEIGHT - 1 - ty : ty)) * 64];
            uint8_t row[SPRITE_WIDTH];
            if (flip_x) {
                for (int k = 0; k < SPRITE_WIDTH / 2; k++) {
                    row[SPRITE_WIDTH - 1 - 2 * k] = pal[src[k] & 0xf];
                    row[SPRITE_WIDTH - 2 - 2 * k] = pal[src[k] >> 4];
                }
            } else {
                for (int k = 0; k < SPRITE_WIDTH / 2; k++) {
                    row[2 * k] = pal[src[k] & 0xf];
                    row[2 * k + 1] = pal[src[k] >> 4];
                }
            }
            int px = dx + tx0;
            uint8_t *d = &p.screen[(dy + ty) * 64 + (px >> 1)];
            for (int tx = tx0; tx < tx1; tx++, px++)
            {
                uint8_t color = row[tx];
                if (px & 1) {
                    if ((color & 0xf0) == 0)
                        *d = (color << 4) | (*d & 0x0f);
                    d++;
                } else if ((color & 0xf0) == 0) {
                    *d = (*d & 0xf0) | color;
                }
            }
        }
        return;
    }

    for (int y = 0; y < SPRITE_HEIGHT; y++)
    {
        for (int x = 0; x < SPRITE_WIDTH; x++)
        {
            int fx = flip_x ? (SPRITE_WIDTH - x - 1) : x;
            int fy = flip_y ? (SPRITE_HEIGHT - y - 1) : y;
            uint8_t index = gfx_get(sx + x, sy + y, MEMORY_SPRITES, MEMORY_SPRITES_SIZE + MEMORY_SPRITES_MAP_SIZE);
            uint8_t color = color_get(PALTYPE_DRAW, index);

            if ((color & 0xf0) == 0)
                pixel_set(left + fx, top + fy, index, 0, DRAWTYPE_SPRITE);
        }
    }
}

static inline void draw_sprites(int n, int x, int y, int w, int h, bool flip_x, bool flip_y)
{
    for (int sy = 0; sy < h; sy++)
    {
        for (int sx = 0; sx < w; sx++)
        {
            int index = (n == -1 ? 0 : n) + sx + sy * 16;
            int left = x + (flip_x ? (w - 1 - sx) : sx) * 8;
            int top = y + (flip_y ? (h - 1 - sy) : sy) * 8;
            draw_sprite(index, left, top, flip_x, flip_y);
        }
    }
}

static inline void draw_char(int n, int left, int top, int col)
{
    int sx = n % 16 * 8;
    int sy = n / 16 * 8;

    plain_ctx_t p;
    if (sx >= 0 && sy >= 0 && sy + 8 <= P8_HEIGHT && plain_ctx_init(&p, col, DRAWTYPE_DEFAULT)) {
        // Read the glyph straight from the font image: a pixel is set where
        // the font has colour 7.
        uint8_t c = color_get(PALTYPE_DRAW, col) & 0xf;
        left -= p.cx;
        top -= p.cy;
        for (int y = 0; y < 8; y++)
        {
            int offset = (sx >> 1) + (sy + y) * 64;
            if (offset + 4 > (int)sizeof(font_map))
                break;
            const uint8_t *src = &font_map[offset];
            for (int x = 0; x < 8; x += 2, src++)
            {
                uint8_t b = *src;
                if ((b & 0x0f) == 7)
                    plain_put(&p, left + x, top + y, c);
                if ((b >> 4) == 7)
                    plain_put(&p, left + x + 1, top + y, c);
            }
        }
        return;
    }

    for (int y = 0; y < 8; y++)
    {
        for (int x = 0; x < 8; x++)
        {
            uint8_t index = gfx_addr_get(sx + x, sy + y, (uint8_t *)font_map, sizeof(font_map));
            if (index == 7)
                pixel_set(left + x, top + y, col, 0, DRAWTYPE_DEFAULT);
        }
    }
}

static inline int get_p8_symbol(const char *str, int str_len, uint8_t *symbol_length)
{
    int p8_symbols_len = sizeof(p8_symbols) / sizeof(p8_symbol_t);

    for (int i = 0; i < p8_symbols_len; i++)
    {
        const uint8_t *encoding = p8_symbols[i].encoding;
        *symbol_length = p8_symbols[i].length;

        if (*symbol_length > str_len)
            continue;

        if (memcmp(str, encoding, *symbol_length) == 0)
            return p8_symbols[i].index;
    }

    return -1;
}

// Simple text drawing - draws a single line with no P8SCII support
static inline void draw_simple_text(const char *str, int x, int y, int col)
{
    if (!str)
        return;

    int cursor_x = x;
    for (const char *c = str; *c != '\0'; c++) {
        draw_char((uint8_t)*c, cursor_x, y, col);
        if ((uint8_t)*c >= 0x80)
            cursor_x += GLYPH_WIDTH * 2;
        else
            cursor_x += GLYPH_WIDTH;
    }
}

static inline int gfx_addr_remap(int location)
{
    if (location == MEMORY_SPRITES)
        return MIN(m_memory[MEMORY_SPRITE_PHYS] << 8, 0xe000);
    else if (location == MEMORY_SCREEN)
        return MIN(m_memory[MEMORY_SCREEN_PHYS] << 8, 0xe000);
    else
        return location;
}

static inline uint8_t gfx_addr_get(int x, int y, uint8_t *memory, int size)
{
    if (x < 0 || y < 0 || x >= P8_WIDTH || y >= P8_HEIGHT)
        return 0;

    int offset = (x >> 1) + y * 64;
    if (offset >= size)
        return 0;

    return IS_EVEN(x) ? memory[offset] & 0xF : memory[offset] >> 4;
}

static inline uint8_t gfx_get(int x, int y, int location, int size)
{
    if (x < 0 || y < 0 || x >= P8_WIDTH || y >= P8_HEIGHT)
        return 0;

    location = gfx_addr_remap(location);
    int offset = location + (x >> 1) + y * 64;
    if (offset >= location + size || offset >= MEMORY_SIZE)
        return 0;

    return IS_EVEN(x) ? m_memory[offset] & 0xF : m_memory[offset] >> 4;
}

static inline void gfx_set(int x, int y, int location, int size, int col)
{
    if (x < 0 || y < 0 || x >= P8_WIDTH || y >= P8_HEIGHT)
        return;

    bool is_screen = (location == MEMORY_SCREEN);
    location = gfx_addr_remap(location);
    int offset = location + (x >> 1) + y * 64;
    if (offset >= location + size || offset >= MEMORY_SIZE)
        return;

    uint8_t rw_mask = m_memory[MEMORY_RW_MASK];
    if (is_screen && rw_mask != 0xff) {
        uint8_t write_mask = rw_mask & 0xf;
        uint8_t read_mask = (rw_mask >> 4) & 0xf;
        uint8_t dst = IS_EVEN(x) ? m_memory[offset] & 0xf : m_memory[offset] >> 4;
        uint8_t src = col & 0xf;
        uint8_t result = (dst & ~write_mask) | (src & write_mask & read_mask);
        m_memory[offset] = IS_EVEN(x) ? (m_memory[offset] & 0xF0) | result : (result << 4) | (m_memory[offset] & 0xF);
    } else {
        m_memory[offset] = IS_EVEN(x) ? (m_memory[offset] & 0xF0) | (col & 0xF) : (col << 4) | (m_memory[offset] & 0xF);
    }
}

static inline void camera_get(int *x, int *y)
{
    int16_t cx = (m_memory[MEMORY_CAMERA + 1] << 8) | m_memory[MEMORY_CAMERA];
    int16_t cy = (m_memory[MEMORY_CAMERA + 3] << 8) | m_memory[MEMORY_CAMERA + 2];
    *x = cx;
    *y = cy;
}

static inline void camera_set(int x, int y)
{
    m_memory[MEMORY_CAMERA] = x & 0xff;
    m_memory[MEMORY_CAMERA + 1] = x >> 8;
    m_memory[MEMORY_CAMERA + 2] = y & 0xff;
    m_memory[MEMORY_CAMERA + 3] = y >> 8;
}

static inline uint8_t pencolor_get()
{
    return m_memory[MEMORY_PENCOLOR];
}

static inline void pencolor_set(uint8_t col)
{
    m_memory[MEMORY_PENCOLOR] = col;
}

static inline uint8_t color_get(int type, int index)
{
    if (type == PALTYPE_SECONDARY)
        return m_memory[MEMORY_PALETTE_SECONDARY + (index & 0xf)];
    else
        return m_memory[MEMORY_PALETTES + type * 16 + (index & 0xf)];
}

static inline void color_set(int type, int index, int col)
{
    if (type == PALTYPE_SECONDARY)
        m_memory[MEMORY_PALETTE_SECONDARY + (index & 0xf)] = col;
    else
        m_memory[MEMORY_PALETTES + type * 16 + (index & 0xf)] = col;
}

static inline void clip_set(int x, int y, int w, int h)
{
    int x1 = x + w;
    int y1 = y + h;

    // Clamp to valid screen bounds [0, P8_WIDTH] x [0, P8_HEIGHT]
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > P8_WIDTH) x = P8_WIDTH;
    if (y > P8_HEIGHT) y = P8_HEIGHT;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x1 > P8_WIDTH) x1 = P8_WIDTH;
    if (y1 > P8_HEIGHT) y1 = P8_HEIGHT;

    m_memory[MEMORY_CLIPRECT] = (uint8_t)x;
    m_memory[MEMORY_CLIPRECT + 1] = (uint8_t)y;
    m_memory[MEMORY_CLIPRECT + 2] = (uint8_t)x1;
    m_memory[MEMORY_CLIPRECT + 3] = (uint8_t)y1;
}

static inline void clip_get(int *x0, int *y0, int *x1, int *y1)
{
    *x0 = m_memory[MEMORY_CLIPRECT];
    *y0 = m_memory[MEMORY_CLIPRECT + 1];
    *x1 = m_memory[MEMORY_CLIPRECT + 2];
    *y1 = m_memory[MEMORY_CLIPRECT + 3];
}

static inline void cursor_set(int x, int y, int col)
{
    m_memory[MEMORY_CURSOR] = x;
    m_memory[MEMORY_CURSOR + 1] = y;

    if (col != -1)
        pencolor_set(col);
}

static inline void cursor_get(int *x, int *y)
{
    *x = (int)m_memory[MEMORY_CURSOR];
    *y = (int)m_memory[MEMORY_CURSOR + 1];
}

// Address of the start of map row cely (for celx 0), or -1 if no cell in
// the row has an address. See map_cell_addr().
static inline int map_row_base(int cely)
{
    if (cely < 0)
        return -1;

    uint8_t map_start = m_memory[MEMORY_MAP_START];
    if ((map_start >= 0x10 && map_start < 0x20) ||
        (map_start >= 0x30 && map_start < 0x3f))
        return -1;
    if (map_start < 0x10 ||
        (map_start >= 0x40 && map_start < 0x80))
        map_start = 0x20;
    if (map_start < 0x80) {
        int start_offset = m_memory[MEMORY_MAP_START] & 0x0f;
        if (cely >= 32 && cely + start_offset >= 64)
            return -1;
    }
    if (cely >= 32 && map_start < 0x80) {
        map_start = 0x10;
        cely -= 32;
    }

    int map_width = m_memory[MEMORY_MAP_WIDTH];
    if (map_width == 0)
        map_width = 256;

    return (map_start << 8) + cely * map_width;
}

// Address of cell celx in a row starting at row_base (from map_row_base()),
// or 0 if it has none.
static inline int map_cell_addr_in_row(int row_base, int celx)
{
    if (row_base < 0 || celx < 0)
        return 0;

    int address = row_base + celx;

    if (address < 0x1000 || address >= 0x10000 ||
        (address >= 0x3000 && address < 0x8000))
        return 0;

    return address;
}

static inline int map_cell_addr(int celx, int cely)
{
    if (celx < 0 || cely < 0)
        return 0;
    return map_cell_addr_in_row(map_row_base(cely), celx);
}

static inline uint8_t map_get(int celx, int cely)
{
    int address = map_cell_addr(celx, cely);
    if (address == 0)
        return 0;
    return m_memory[address];
}

static inline void map_set(int celx, int cely, int snum)
{
    int address = map_cell_addr(celx, cely);
    if (address == 0)
        return;
    m_memory[address] = snum;
}

static inline void reset_color()
{
    for (int i = 0; i < 16; i++)
    {
        color_set(PALTYPE_DRAW, i, i == 0 ? i | 0x10 : i);
        color_set(PALTYPE_SCREEN, i, i);
    }
    color_set(PALTYPE_SECONDARY, 0, 0x00);
    color_set(PALTYPE_SECONDARY, 1, 0x01);
    color_set(PALTYPE_SECONDARY, 2, 0x12);
    color_set(PALTYPE_SECONDARY, 3, 0x13);
    color_set(PALTYPE_SECONDARY, 4, 0x24);
    color_set(PALTYPE_SECONDARY, 5, 0x15);
    color_set(PALTYPE_SECONDARY, 6, 0xd6);
    color_set(PALTYPE_SECONDARY, 7, 0x67);
    color_set(PALTYPE_SECONDARY, 8, 0x48);
    color_set(PALTYPE_SECONDARY, 9, 0x49);
    color_set(PALTYPE_SECONDARY, 10, 0x9a);
    color_set(PALTYPE_SECONDARY, 11, 0x3b);
    color_set(PALTYPE_SECONDARY, 12, 0xdc);
    color_set(PALTYPE_SECONDARY, 13, 0x5d);
    color_set(PALTYPE_SECONDARY, 14, 0x8e);
    color_set(PALTYPE_SECONDARY, 15, 0xef);
}

static inline bool is_button_set(int index, int button, bool btnp)
{
    uint16_t mask = (btnp?m_buttonsp:m_buttons)[index];
    return mask & (1 << button);
}

static inline int scroll(int y, int line_height)
{
    int bottom = P8_HEIGHT - line_height;
    int scrolly = MIN(MAX(y - bottom, 0), P8_HEIGHT);
    if (scrolly == 0)
        return y;
    uint8_t *screen_memory = m_memory + MIN(m_memory[MEMORY_SCREEN_PHYS] << 8, 0xe000);
    memmove(screen_memory, screen_memory + 64 * scrolly, 0x2000 - 64 * scrolly);
    memset(screen_memory + 0x2000 - 64 * scrolly, 0, 64 * scrolly);
    return y - scrolly;
}

static inline int scroll_newline(int y)
{
    int threshold = P8_HEIGHT - GLYPH_HEIGHT;
    if (y <= threshold)
        return y;
    int scrolly = MIN(MAX(y - threshold, GLYPH_HEIGHT), P8_HEIGHT);
    uint8_t *screen_memory = m_memory + MIN(m_memory[MEMORY_SCREEN_PHYS] << 8, 0xe000);
    memmove(screen_memory, screen_memory + 64 * scrolly, 0x2000 - 64 * scrolly);
    memset(screen_memory + 0x2000 - 64 * scrolly, 0, 64 * scrolly);
    return y - scrolly;
}

static inline int left_margin_get(void)
{
    return m_memory[MEMORY_LEFT_MARGIN];
}

static inline void left_margin_set(int x)
{
    m_memory[MEMORY_LEFT_MARGIN] = x;
}

#endif
