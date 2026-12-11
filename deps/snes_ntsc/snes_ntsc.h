/* snes_ntsc 1.0.0 (forked from 0.2.2, http://www.slack.net/~ant/)
 *
 * Copyright (C) 2006-2007 Shay Green
 * Copyright (C) 2026 Rupert Carmichael
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or (at
 * your option) any later version.
 *
 * This library is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU Lesser
 * General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

// SNES NTSC video filter

#ifndef SNES_NTSC_H
#define SNES_NTSC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Input lines are 512 pixels of native SNES BGR555 in the low 15 bits, with
// lowres pixels doubled. Output lines are 602 pixels of XRGB8888.
#define SNES_NTSC_IN_WIDTH 512
#define SNES_NTSC_OUT_WIDTH 602

#define SNES_NTSC_ENTRY_SIZE 128
#define SNES_NTSC_PALETTE_SIZE 0x2000

// Image parameters, ranging from -1.0 to 1.0. Actual internal values shown in
// parentheses.
typedef struct _snes_ntsc_setup_t {
    // Basic parameters
    double hue;         // -1 = -180 degrees     +1 = +180 degrees
    double saturation;  // -1 = grayscale (0.0)  +1 = oversaturated (2.0)
    double contrast;    // -1 = dark (0.5)       +1 = light (1.5)
    double brightness;  // -1 = dark (0.5)       +1 = light (1.5)
    double sharpness;   // edge contrast enhancement/blurring

    // Advanced parameters
    double gamma;       // -1 = dark (1.5)       +1 = light (0.5)
    double resolution;  // image resolution
    double artifacts;   // artifacts caused by color changes
    double fringing;    // color artifacts caused by brightness changes
    double bleed;       // color bleed (color resolution reduction)
    int merge_fields;   // if 1, merges even and odd fields to reduce flicker

    // Optional colour adjustment applied before encoding: 32768 XRGB8888
    // colours indexed by BGR555, or NULL. Only needed during snes_ntsc_init.
    const uint32_t *palette;
} snes_ntsc_setup_t;

// Video format presets
extern const snes_ntsc_setup_t snes_ntsc_composite; // bleeding + artifacts
extern const snes_ntsc_setup_t snes_ntsc_svideo;    // color bleeding only
extern const snes_ntsc_setup_t snes_ntsc_rgb;       // crisp image
extern const snes_ntsc_setup_t snes_ntsc_monochrome;// desaturated + artifacts

typedef struct _snes_ntsc_t {
    uint32_t table[SNES_NTSC_PALETTE_SIZE][SNES_NTSC_ENTRY_SIZE];
} snes_ntsc_t;

// Generate the kernel tables. Can be called again to change parameters.
void snes_ntsc_init(snes_ntsc_t*, const snes_ntsc_setup_t*);

// Filter rows of input pixels. Each line is filtered as lowres if every pixel
// pair is equal, otherwise as hires. Pitches are in pixels. burst_phase should
// toggle between 0 and 1 on each frame, or always be 0 if merge_fields is set.
void snes_ntsc_blit(const snes_ntsc_t*, const uint32_t*, long, int, int,
    uint32_t*, long);

#ifdef __cplusplus
}
#endif

#endif
