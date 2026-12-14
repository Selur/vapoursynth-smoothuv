// Plane loop shared by every instruction set. The including file defines a kernel struct K with
// block8 (8 output pixels) and, when K::wide is true, block16 (16 output pixels with one window), then
// instantiates smoothPlane<K>. Internal linkage only: no code built for a wider tier may reach another one.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace smoothuv {
namespace {

inline int imin(int a, int b) { return b < a ? b : a; }
inline int imax(int a, int b) { return a < b ? b : a; }
inline unsigned umin(unsigned a, unsigned b) { return b < a ? b : a; }

// One output pixel: the same arithmetic as one 16 bit lane of the SIMD code.
inline uint8_t sum_pixel(const uint8_t *srcp, int center, const int stride,
                         const int x_first, const int x_count, const int height,
                         const int thres, const uint16_t *divinp) {
    unsigned sum = 0;
    unsigned count = 0;

    for (int y = 0; y < height; y++) {
        for (int x = x_first; x < x_first + x_count; x++) {
            int neighbour = srcp[x];
            int abs_diff = std::abs(center - neighbour);

            if (thres > abs_diff) {
                sum = umin(sum + neighbour, 65535u);
                count++;
            }
        }

        srcp += stride;
    }

    sum = umin(sum + ((count & 0xFFFF) >> 1), 65535u);

    unsigned value = (sum * divinp[count & 0xFF]) >> 16;
    int16_t packed = (int16_t)value;

    return (uint8_t)imin(imax((int)packed, 0), 255);
}

// Eight pixels lane by lane, the reference for the SIMD block kernels.
struct KernelC {
    static constexpr bool wide = false;
    static void block8(const uint8_t *srcp, uint8_t *dstp, int stride, int diff, int width, int height,
                       int threshold, const uint16_t *divinp) {
        for (int i = 0; i < 8; i++)
            dstp[i] = sum_pixel(srcp - diff + i, srcp[i], stride, 0, width, height, threshold, divinp);
    }
    static void block16(const uint8_t *, uint8_t *, int, int, int, int, int, const uint16_t *) {}
};

// Eight pixels starting at column x; a block reaching past the last column is done pixel by pixel.
template <class K>
inline void smooth_block(const uint8_t *srcp, uint8_t *dstp, int stride, int w,
                         int x, int radius, int offset, int yn,
                         int thres, const uint16_t *divin) {
    if (x + 8 > w) {
        for (int px = x; px < w; px++) {
            int first = imin(px, radius);
            int last = imin(px + radius, w - 1);
            dstp[px] = sum_pixel(srcp + px - offset, srcp[px], stride,
                                 -first, last - px + first + 1, yn, thres, divin);
        }
        return;
    }

    int x0 = (x < radius) ? x : radius;

    int xn = (x + 7 + radius < w - 1) ? x0 + radius + 1
                                      : x0 + w - x - 7;

    K::block8(srcp + x, dstp + x, stride, offset + x0, xn, yn, thres, divin);
}

// Columns x .. x + 15 as two blocks of 8; one 16 pixel kernel call where both blocks see the full window.
template <class K>
inline void smooth_pair(const uint8_t *srcp, uint8_t *dstp, int stride, int w,
                        int x, int radius, int offset, int yn,
                        int thres, const uint16_t *divin) {
    if (K::wide && x >= radius && x + 15 + radius < w - 1) {
        K::block16(srcp + x, dstp + x, stride, offset + radius, 2 * radius + 1, yn, thres, divin);
        return;
    }
    smooth_block<K>(srcp, dstp, stride, w, x, radius, offset, yn, thres, divin);
    if (x + 8 < w)
        smooth_block<K>(srcp, dstp, stride, w, x + 8, radius, offset, yn, thres, divin);
}

template <class K, bool interlaced>
void smoothN(int radius,
             const uint8_t* origsrc, uint8_t* origdst,
             int stride, int w, int h,
             const int threshold,
             const uint16_t* divin) {
    const uint8_t *srcp = origsrc;
    const uint8_t *srcp2 = origsrc + stride;
    uint8_t *dstp = origdst;
    uint8_t *dstp2 = origdst + stride;

    const int SqrtTsquared = (int)std::sqrt((threshold * threshold) / 3);

    // Below threshold 2 no pixel, not even the centre, passes the comparison: nothing to smooth.
    if (SqrtTsquared == 0) {
        for (int y = 0; y < h; y++)
            std::memcpy(origdst + static_cast<std::ptrdiff_t>(y) * stride, origsrc + static_cast<std::ptrdiff_t>(y) * stride, w);
        return;
    }

    int h2 = h;

    if (interlaced) {
        stride *= 2;
        h2 >>= 1;
    }

    for (int y = 0; y < h2; y++) {
        int y0 = (y < radius) ? y : radius;

        int yn = (y < h2 - radius) ? y0 + radius + 1
                                   : y0 + (h2 - y);

        if (interlaced)
            yn--;

        int offset = y0 * stride;

        for (int x = 0; x < w; x += 16) {
            smooth_pair<K>(srcp, dstp, stride, w, x, radius, offset, yn, SqrtTsquared, divin);

            if (interlaced)
                smooth_pair<K>(srcp2, dstp2, stride, w, x, radius, offset, yn, SqrtTsquared, divin);
        }

        dstp += stride;
        srcp += stride;
        dstp2 += stride;
        srcp2 += stride;
    }

    // Odd plane height (4:2:0 chroma of e.g. 486 lines): the last line belongs to the first field.
    if (interlaced && h % 2) {
        int yn = radius;

        int offset = radius * stride;

        for (int x = 0; x < w; x += 16)
            smooth_pair<K>(srcp, dstp, stride, w, x, radius, offset, yn, SqrtTsquared, divin);
    }
}

template <class K>
void smoothPlane(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                 const uint16_t *divin, bool interlaced) {
    (interlaced ? smoothN<K, true> : smoothN<K, false>)(radius, src, dst, stride, w, h, threshold, divin);
}

}
}
