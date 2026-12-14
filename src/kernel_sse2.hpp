// SSE2 block of 8 pixels, used by the SSE2 tier and for the edge blocks of the AVX2 tier.
#pragma once

#include <emmintrin.h>
#include <cstdint>

namespace smoothuv {
namespace {

inline void sse2_block8(const uint8_t *srcp, uint8_t *dstp, const int stride,
                        const int diff, const int width, const int height,
                        const int threshold, const uint16_t *divinp) {
    const __m128i zeroes = _mm_setzero_si128();
    const __m128i thres = _mm_set1_epi16(threshold);

    __m128i sum = zeroes;
    __m128i count = zeroes;

    const __m128i center_pixel = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)srcp), zeroes);

    srcp = srcp - diff;

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            __m128i neighbour_pixel = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)(srcp + x)), zeroes);

            __m128i abs_diff = _mm_or_si128(_mm_subs_epu16(center_pixel, neighbour_pixel),
                                            _mm_subs_epu16(neighbour_pixel, center_pixel));

            // Absolute difference less than thres
            __m128i mask = _mm_cmpgt_epi16(thres, abs_diff);

            // Sum up the pixels that meet the criteria
            sum = _mm_adds_epu16(sum, _mm_and_si128(neighbour_pixel, mask));

            // Keep track of how many pixels are in the sum
            count = _mm_sub_epi16(count, mask);
        }

        srcp += stride;
    }

    sum = _mm_adds_epu16(sum, _mm_srli_epi16(count, 1));

    alignas(16) uint16_t counts[8];
    alignas(16) uint16_t divisors[8];
    _mm_store_si128((__m128i *)counts, count);

    for (int i = 0; i < 8; i++)
        divisors[i] = divinp[counts[i]];

    const __m128i divres = _mm_load_si128((const __m128i *)divisors);

    // Now multiply (divres/65536)
    sum = _mm_mulhi_epu16(sum, divres);
    sum = _mm_packus_epi16(sum, sum);
    _mm_storel_epi64((__m128i *)dstp, sum);
}

}
}
