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

#include <assert.h>
#include <math.h>
#include <stdint.h>

#include "snes_ntsc.h"

const snes_ntsc_setup_t snes_ntsc_monochrome = { 0,-1, 0, 0,.2,  0,.2,-.2,-.2,-1,  1, 0 };
const snes_ntsc_setup_t snes_ntsc_composite  = { 0, 0, 0, 0, 0,  0, 0,  0,  0, 0,  1, 0 };
const snes_ntsc_setup_t snes_ntsc_svideo     = { 0, 0, 0, 0,.2,  0,.2, -1, -1, 0,  1, 0 };
const snes_ntsc_setup_t snes_ntsc_rgb        = { 0, 0, 0, 0,.2,  0,.7, -1, -1,-1,  1, 0 };

#define PI 3.14159265358979323846f

#define LUMA_CUTOFF 0.20
#define ALIGNMENT_COUNT 3
#define BURST_COUNT 3
#define RESCALE_IN 8
#define RESCALE_OUT 7
#define ARTIFACTS_MID 1.0f
#define ARTIFACTS_MAX (ARTIFACTS_MID * 1.5f)
#define FRINGING_MID 1.0f
#define FRINGING_MAX (FRINGING_MID * 2)
#define STD_DECODER_HUE 0
#define EXT_DECODER_HUE (STD_DECODER_HUE + 15)
#define RGB_BITS 7 // half normal range to allow for doubled hires pixels
#define GAMMA_SIZE 32

#define RGB_UNIT (1 << RGB_BITS)
#define RGB_OFFSET (RGB_UNIT * 2 + 0.5f)

#define BURST_SIZE (SNES_NTSC_ENTRY_SIZE / BURST_COUNT)
#define KERNEL_HALF 16
#define KERNEL_SIZE (KERNEL_HALF * 2 + 1)
#define RGB_KERNEL_SIZE (BURST_SIZE / ALIGNMENT_COUNT)

// Packed RGB: 10 bits per channel at bits 21, 11 and 1
#define RGB_BUILDER ((1u << 21) | (1u << 11) | (1u << 1))
#define RGB_BIAS (RGB_UNIT * 2 * RGB_BUILDER)
#define CLAMP_MASK (RGB_BUILDER * 3 / 2)
#define CLAMP_ADD (RGB_BUILDER * 0x101)

typedef struct _init_t {
    float to_rgb[BURST_COUNT * 6];
    float to_float[GAMMA_SIZE];
    float to_float8[256]; // for 8-bit palette colours
    float contrast;
    float brightness;
    float artifacts;
    float fringing;
    float kernel[RESCALE_OUT * KERNEL_SIZE * 2];
} init_t;

typedef struct _pixel_info_t {
    int offset;
    float negate;
    float kernel[4];
} pixel_info_t;

#define PIXEL_OFFSET_(ntsc, scaled) \
    (KERNEL_SIZE / 2 + ntsc + (scaled != 0) + \
    (RESCALE_OUT - scaled) % RESCALE_OUT + (KERNEL_SIZE * 2 * scaled))

#define PIXEL_OFFSET(ntsc, scaled) \
    PIXEL_OFFSET_(((ntsc) - (scaled) / RESCALE_OUT * RESCALE_IN), \
        (((scaled) + RESCALE_OUT * 10) % RESCALE_OUT)), \
    (1.0f - (((ntsc) + 100) & 2))

// 3 input pixels -> 8 composite samples
static const pixel_info_t snes_ntsc_pixels[ALIGNMENT_COUNT] = {
    { PIXEL_OFFSET(-4, -9), { 1, 1, .6667f, 0 } },
    { PIXEL_OFFSET(-2, -7), { .3333f, 1, 1, .3333f } },
    { PIXEL_OFFSET( 0, -5), { 0, .6667f, 1, 1 } },
};

static const float default_decoder[6] =
    { 0.956f, 0.621f, -0.272f, -0.647f, -1.105f, 1.702f };

#define ROTATE_IQ(i, q, sin_b, cos_b) { \
    float t; \
    t = i * cos_b - q * sin_b; \
    q = i * sin_b + q * cos_b; \
    i = t; \
}

static void init_filters(init_t *impl, const snes_ntsc_setup_t *setup) {
    float kernels[KERNEL_SIZE * 2];

    // generate luma (y) filter using sinc kernel
    {
        // sinc with rolloff (dsf)
        const float rolloff = 1 + (float)setup->sharpness * (float)0.032;
        const float maxh = 32;
        const float pow_a_n = (float)pow(rolloff, maxh);
        float sum;
        int i;
        // quadratic mapping to reduce negative (blurring) range
        float to_angle = (float)setup->resolution + 1;
        to_angle = PI / maxh * (float)LUMA_CUTOFF * (to_angle * to_angle + 1);

        kernels[KERNEL_SIZE * 3 / 2] = maxh; // default center value
        for (i = 0; i < KERNEL_HALF * 2 + 1; ++i) {
            int x = i - KERNEL_HALF;
            float angle = x * to_angle;
            // instability occurs at center point with rolloff very close to 1.0
            if (x || pow_a_n > (float)1.056 || pow_a_n < (float)0.981) {
                float rolloff_cos_a = rolloff * (float)cos(angle);
                float num = 1 - rolloff_cos_a -
                    pow_a_n * (float)cos(maxh * angle) +
                    pow_a_n * rolloff * (float)cos((maxh - 1) * angle);
                float den = 1 - rolloff_cos_a - rolloff_cos_a + rolloff * rolloff;
                float dsf = num / den;
                kernels[KERNEL_SIZE * 3 / 2 - KERNEL_HALF + i] = dsf - (float)0.5;
            }
        }

        // apply blackman window and find sum
        sum = 0;
        for (i = 0; i < KERNEL_HALF * 2 + 1; ++i) {
            float x = PI * 2 / (KERNEL_HALF * 2) * i;
            float blackman = 0.42f - 0.5f * (float)cos(x) +
                0.08f * (float)cos(x * 2);
            sum += (kernels[KERNEL_SIZE * 3 / 2 - KERNEL_HALF + i] *= blackman);
        }

        // normalize kernel
        sum = 1.0f / sum;
        for (i = 0; i < KERNEL_HALF * 2 + 1; ++i) {
            int x = KERNEL_SIZE * 3 / 2 - KERNEL_HALF + i;
            kernels[x] *= sum;
            assert(kernels[x] == kernels[x]); // catch numerical instability
        }
    }

    // generate chroma (iq) filter using gaussian kernel
    {
        const float cutoff_factor = -0.03125f;
        float cutoff = (float)setup->bleed;
        int i;

        if (cutoff < 0) {
            // keep extreme value accessible only near upper end of scale (1.0)
            cutoff *= cutoff;
            cutoff *= cutoff;
            cutoff *= cutoff;
            cutoff *= -30.0f / 0.65f;
        }
        cutoff = cutoff_factor - 0.65f * cutoff_factor * cutoff;

        for (i = -KERNEL_HALF; i <= KERNEL_HALF; ++i)
            kernels[KERNEL_SIZE / 2 + i] = (float)exp(i * i * cutoff);

        // normalize even and odd phases separately
        for (i = 0; i < 2; ++i) {
            float sum = 0;
            int x;
            for (x = i; x < KERNEL_SIZE; x += 2)
                sum += kernels[x];

            sum = 1.0f / sum;
            for (x = i; x < KERNEL_SIZE; x += 2) {
                kernels[x] *= sum;
                assert(kernels[x] == kernels[x]);
            }
        }
    }

    // generate linear rescale kernels
    {
        float weight = 1.0f;
        float *out = impl->kernel;
        int n = RESCALE_OUT;
        do {
            float remain = 0;
            int i;
            weight -= 1.0f / RESCALE_IN;
            for (i = 0; i < KERNEL_SIZE * 2; ++i) {
                float cur = kernels[i];
                float m = cur * weight;
                *out++ = m + remain;
                remain = cur - m;
            }
        } while (--n);
    }
}

static void init(init_t *impl, const snes_ntsc_setup_t *setup) {
    impl->brightness = (float)setup->brightness * (0.5f * RGB_UNIT) + RGB_OFFSET;
    impl->contrast = (float)setup->contrast * (0.5f * RGB_UNIT) + RGB_UNIT;

    impl->artifacts = (float)setup->artifacts;
    if (impl->artifacts > 0)
        impl->artifacts *= ARTIFACTS_MAX - ARTIFACTS_MID;
    impl->artifacts = impl->artifacts * ARTIFACTS_MID + ARTIFACTS_MID;

    impl->fringing = (float)setup->fringing;
    if (impl->fringing > 0)
        impl->fringing *= FRINGING_MAX - FRINGING_MID;
    impl->fringing = impl->fringing * FRINGING_MID + FRINGING_MID;

    init_filters(impl, setup);

    // generate gamma table
    {
        const float to_float = 1.0f / (GAMMA_SIZE - 1);
        const float gamma = 1.1333f - (float)setup->gamma * 0.5f;
        // match common PC's 2.2 gamma to TV's 2.65 gamma
        int i;
        for (i = 0; i < GAMMA_SIZE; ++i)
            impl->to_float[i] = (float)pow(i * to_float, gamma) *
                impl->contrast + impl->brightness;
        for (i = 0; i < 256; ++i)
            impl->to_float8[i] = (float)pow(i * (1.0f / 255), gamma) *
                impl->contrast + impl->brightness;
    }

    // setup decoder matrices
    {
        float hue = (float)setup->hue * PI + PI / 180 * EXT_DECODER_HUE;
        float sat = (float)setup->saturation + 1;
        hue += PI / 180 * (STD_DECODER_HUE - EXT_DECODER_HUE);

        float s = (float)sin(hue) * sat;
        float c = (float)cos(hue) * sat;
        float *out = impl->to_rgb;
        int n = BURST_COUNT;

        do {
            const float *in = default_decoder;
            int m = 3;
            do {
                float i = *in++;
                float q = *in++;
                *out++ = i * c - q * s;
                *out++ = i * s + q * c;
            } while (--m);
            ROTATE_IQ(s, c, 0.866025f, -0.5f); // +120 degrees
        } while (--n);
    }
}

// Generate pixel at all burst phases and column alignments
static void gen_kernel(init_t *impl, float y, float i, float q, uint32_t *out) {
    // generate for each scanline burst phase
    const float *to_rgb = impl->to_rgb;
    int burst_remain = BURST_COUNT;
    y -= RGB_OFFSET;
    do {
        /* Encode yiq into *two* composite signals (to allow control over
           artifacting). Convolve these with kernels which: filter respective
           components, apply sharpening, and rescale horizontally. Convert
           resulting yiq to rgb and pack into integer. Based on algorithm by
           NewRisingSun.
        */
        const pixel_info_t *pixel = snes_ntsc_pixels;
        int alignment_remain = ALIGNMENT_COUNT;
        do {
            // negate is -1 when composite starts at odd multiple of 2
            const float yy = y * impl->fringing * pixel->negate;
            const float ic0 = (i + yy) * pixel->kernel[0];
            const float qc1 = (q + yy) * pixel->kernel[1];
            const float ic2 = (i - yy) * pixel->kernel[2];
            const float qc3 = (q - yy) * pixel->kernel[3];

            const float factor = impl->artifacts * pixel->negate;
            const float ii = i * factor;
            const float yc0 = (y + ii) * pixel->kernel[0];
            const float yc2 = (y - ii) * pixel->kernel[2];

            const float qq = q * factor;
            const float yc1 = (y + qq) * pixel->kernel[1];
            const float yc3 = (y - qq) * pixel->kernel[3];

            const float *k = &impl->kernel[pixel->offset];
            int n;
            ++pixel;
            for (n = RGB_KERNEL_SIZE; n; --n) {
                float ki = k[0] * ic0 + k[2] * ic2;
                float kq = k[1] * qc1 + k[3] * qc3;
                float ky = k[KERNEL_SIZE + 0] * yc0 + k[KERNEL_SIZE + 1] * yc1 +
                    k[KERNEL_SIZE + 2] * yc2 + k[KERNEL_SIZE + 3] * yc3 +
                    RGB_OFFSET;
                if (k < &impl->kernel[KERNEL_SIZE * 2 * (RESCALE_OUT - 1)])
                    k += KERNEL_SIZE * 2 - 1;
                else
                    k -= KERNEL_SIZE * 2 * (RESCALE_OUT - 1) + 2;

                int r = (int)(ky + to_rgb[0] * ki + to_rgb[1] * kq);
                int g = (int)(ky + to_rgb[2] * ki + to_rgb[3] * kq);
                int b = (int)(ky + to_rgb[4] * ki + to_rgb[5] * kq);
                *out++ = ((uint32_t)r << 21 | (uint32_t)g << 11 |
                    (uint32_t)b << 1) - RGB_BIAS;
            }
        } while (--alignment_remain);

        to_rgb += 6;

        ROTATE_IQ(i, q, -0.866025f, -0.5f); // -120 degrees
    } while (--burst_remain);
}

static void merge_kernel_fields(uint32_t *io) {
    for (int n = BURST_SIZE; n; --n) {
        uint32_t p0 = io[BURST_SIZE * 0] + RGB_BIAS;
        uint32_t p1 = io[BURST_SIZE * 1] + RGB_BIAS;
        uint32_t p2 = io[BURST_SIZE * 2] + RGB_BIAS;
        // merge colors without losing precision
        io[BURST_SIZE * 0] =
            ((p0 + p1 - ((p0 ^ p1) & RGB_BUILDER)) >> 1) - RGB_BIAS;
        io[BURST_SIZE * 1] =
            ((p1 + p2 - ((p1 ^ p2) & RGB_BUILDER)) >> 1) - RGB_BIAS;
        io[BURST_SIZE * 2] =
            ((p2 + p0 - ((p2 ^ p0) & RGB_BUILDER)) >> 1) - RGB_BIAS;
        ++io;
    }
}

static void correct_errors(uint32_t color, uint32_t *out) {
    for (int n = BURST_COUNT; n; --n) {
        for (unsigned i = 0; i < RGB_KERNEL_SIZE / 2; ++i) {
            uint32_t error = color -
                out[i] - out[(i + 12) % 14 + 14] - out[(i + 10) % 14 + 28] -
                out[i + 7] - out[i + 5 + 14] - out[i + 3 + 28];
            uint32_t fourth = (error + 2 * RGB_BUILDER) >> 2;
            fourth &= (RGB_BIAS >> 1) - RGB_BUILDER;
            fourth -= RGB_BIAS >> 2;
            out[i + 3 + 28] += fourth;
            out[i + 5 + 14] += fourth;
            out[i + 7] += fourth;
            out[i] += error - (fourth * 3);
        }
        out += ALIGNMENT_COUNT * RGB_KERNEL_SIZE;
    }
}

void snes_ntsc_init(snes_ntsc_t *ntsc, const snes_ntsc_setup_t *setup) {
    init_t impl;
    if (!setup)
        setup = &snes_ntsc_composite;
    init(&impl, setup);

    int merge_fields = setup->merge_fields;
    if (setup->artifacts <= -1 && setup->fringing <= -1)
        merge_fields = 1;

    for (int entry = 0; entry < SNES_NTSC_PALETTE_SIZE; ++entry) {
        /* Reduce number of significant bits of source color. Clearing the low
           bits of R and B were least noticeable. Modifying green was too
           noticeable.
        */
        int ir = entry >> 8 & 0x1E;
        int ig = entry >> 4 & 0x1F;
        int ib = entry << 1 & 0x1E;
        float rr = impl.to_float[ir];
        float gg = impl.to_float[ig];
        float bb = impl.to_float[ib];

        if (setup->palette) {
            uint32_t c = setup->palette[ib << 10 | ig << 5 | ir];
            rr = impl.to_float8[c >> 16 & 0xFF];
            gg = impl.to_float8[c >> 8 & 0xFF];
            bb = impl.to_float8[c & 0xFF];
        }

        float y = rr * 0.299f + gg * 0.587f + bb * 0.114f;
        float i = rr * 0.596f - gg * 0.275f - bb * 0.321f;
        float q = rr * 0.212f - gg * 0.523f + bb * 0.311f;

        int r = (int)(y + impl.to_rgb[0] * i + impl.to_rgb[1] * q);
        int g = (int)(y + impl.to_rgb[2] * i + impl.to_rgb[3] * q);
        int b = (int)(y + impl.to_rgb[4] * i + impl.to_rgb[5] * q);
        uint32_t rgb = (uint32_t)r << 21 | (uint32_t)g << 11 | (uint32_t)b << 1;

        uint32_t *out = ntsc->table[entry];
        gen_kernel(&impl, y, i, q, out);
        if (merge_fields)
            merge_kernel_fields(out);
        correct_errors(rgb, out);
    }
}

// Blitter

// Kernel for a BGR555 colour at the burst phase selected by kt
static inline const uint32_t* kernel(const uint32_t *kt, uint32_t n) {
    return kt + ((n << 9 & 0x3C00) | (n & 0x03E0) | (n >> 10 & 0x001E)) *
        (SNES_NTSC_ENTRY_SIZE / 2);
}

static inline uint32_t clamp(uint32_t io, int shift) {
    uint32_t sub = io >> (9 - shift) & CLAMP_MASK;
    uint32_t c = CLAMP_ADD - sub;
    io |= c;
    c -= sub;
    return io & c;
}

// Output pixel x of a lowres chunk: 3 input pixels -> 7 output pixels
static inline uint32_t lowres_out(const uint32_t *const *k,
    const uint32_t *const *kx, int x) {
    uint32_t raw = clamp(
        k[0][x] + k[1][(x + 12) % 7 + 14] + k[2][(x + 10) % 7 + 28] +
        kx[0][(x + 7) % 14] + kx[1][(x + 5) % 7 + 21] + kx[2][(x + 3) % 7 + 35],
        1);
    return (raw >> 4 & 0xFF0000) | (raw >> 2 & 0xFF00) | (raw & 0xFF);
}

// Output pixel x of a hires chunk: 6 input pixels -> 7 output pixels
static inline uint32_t hires_out(const uint32_t *const *k,
    const uint32_t *const *kx, int x) {
    uint32_t raw = clamp(
        k[0][x] + k[2][(x + 5) % 7 + 14] + k[4][(x + 3) % 7 + 28] +
        kx[0][(x + 7) % 7 + 7] + kx[2][(x + 5) % 7 + 21] +
        kx[4][(x + 3) % 7 + 35] +
        k[1][(x + 6) % 7] + k[3][(x + 4) % 7 + 14] + k[5][(x + 2) % 7 + 28] +
        kx[1][(x + 6) % 7 + 7] + kx[3][(x + 4) % 7 + 21] +
        kx[5][(x + 2) % 7 + 35],
        0);
    return (raw >> 5 & 0xFF0000) | (raw >> 3 & 0xFF00) | (raw >> 1 & 0xFF);
}

// Reads every other pixel of a doubled 512 pixel line
static void blit_lowres(const uint32_t *kt, const uint32_t *in, uint32_t *out) {
    const uint32_t *black = kernel(kt, 0);
    const uint32_t *k[3] = { black, black, kernel(kt, in[0]) };
    const uint32_t *kx[3] = { black, black, black };

    in += 2;
    for (int n = (SNES_NTSC_IN_WIDTH / 2 - 1) / 3; n; --n) {
        kx[0] = k[0]; k[0] = kernel(kt, in[0]);
        out[0] = lowres_out(k, kx, 0);
        out[1] = lowres_out(k, kx, 1);
        kx[1] = k[1]; k[1] = kernel(kt, in[2]);
        out[2] = lowres_out(k, kx, 2);
        out[3] = lowres_out(k, kx, 3);
        kx[2] = k[2]; k[2] = kernel(kt, in[4]);
        out[4] = lowres_out(k, kx, 4);
        out[5] = lowres_out(k, kx, 5);
        out[6] = lowres_out(k, kx, 6);
        in += 6;
        out += 7;
    }

    // finish final pixels
    kx[0] = k[0]; k[0] = black;
    out[0] = lowres_out(k, kx, 0);
    out[1] = lowres_out(k, kx, 1);
    kx[1] = k[1]; k[1] = black;
    out[2] = lowres_out(k, kx, 2);
    out[3] = lowres_out(k, kx, 3);
    kx[2] = k[2]; k[2] = black;
    out[4] = lowres_out(k, kx, 4);
    out[5] = lowres_out(k, kx, 5);
    out[6] = lowres_out(k, kx, 6);
}

static void blit_hires(const uint32_t *kt, const uint32_t *in, uint32_t *out) {
    const uint32_t *black = kernel(kt, 0);
    const uint32_t *k[6] = {
        black, black, black, black, kernel(kt, in[0]), kernel(kt, in[1])
    };
    const uint32_t *kx[6] = { black, black, black, black, black, black };

    in += 2;
    for (int n = (SNES_NTSC_IN_WIDTH - 2) / 6; n; --n) {
        kx[0] = k[0]; k[0] = kernel(kt, in[0]);
        out[0] = hires_out(k, kx, 0);
        kx[1] = k[1]; k[1] = kernel(kt, in[1]);
        out[1] = hires_out(k, kx, 1);
        kx[2] = k[2]; k[2] = kernel(kt, in[2]);
        out[2] = hires_out(k, kx, 2);
        kx[3] = k[3]; k[3] = kernel(kt, in[3]);
        out[3] = hires_out(k, kx, 3);
        kx[4] = k[4]; k[4] = kernel(kt, in[4]);
        out[4] = hires_out(k, kx, 4);
        kx[5] = k[5]; k[5] = kernel(kt, in[5]);
        out[5] = hires_out(k, kx, 5);
        out[6] = hires_out(k, kx, 6);
        in += 6;
        out += 7;
    }

    // finish final pixels
    kx[0] = k[0]; k[0] = black;
    out[0] = hires_out(k, kx, 0);
    kx[1] = k[1]; k[1] = black;
    out[1] = hires_out(k, kx, 1);
    kx[2] = k[2]; k[2] = black;
    out[2] = hires_out(k, kx, 2);
    kx[3] = k[3]; k[3] = black;
    out[3] = hires_out(k, kx, 3);
    kx[4] = k[4]; k[4] = black;
    out[4] = hires_out(k, kx, 4);
    kx[5] = k[5]; k[5] = black;
    out[5] = hires_out(k, kx, 5);
    out[6] = hires_out(k, kx, 6);
}

void snes_ntsc_blit(const snes_ntsc_t *ntsc, const uint32_t *in, long in_pitch,
    int burst_phase, int height, uint32_t *out, long out_pitch) {
    for (; height; --height) {
        const uint32_t *kt = ntsc->table[0] + burst_phase * BURST_SIZE;
        int hires = 0;
        for (int x = 0; x < SNES_NTSC_IN_WIDTH && !hires; x += 2)
            hires = in[x] != in[x + 1];

        if (hires)
            blit_hires(kt, in, out);
        else
            blit_lowres(kt, in, out);

        burst_phase = (burst_phase + 1) % BURST_COUNT;
        in += in_pitch;
        out += out_pitch;
    }
}
