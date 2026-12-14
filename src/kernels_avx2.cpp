// AVX2 tier: 16 pixels per block where the window is the same for all of them; meson.build passes the compiler flags.
#include <immintrin.h>

#include "smooth_impl.hpp"
#include "kernel_sse2.hpp"
#include "kernels.hpp"

namespace smoothuv {
namespace {

// The 16 lanes of the SSE2 arithmetic.
void avx2_block16(const uint8_t *srcp, uint8_t *dstp, const int stride,
                  const int diff, const int width, const int height,
                  const int threshold, const uint16_t *divinp) {
    const __m256i thres = _mm256_set1_epi16(threshold);
    __m256i sum = _mm256_setzero_si256();
    __m256i count = _mm256_setzero_si256();
    const __m256i center = _mm256_cvtepu8_epi16(_mm_loadu_si128((const __m128i *)srcp));

    srcp = srcp - diff;

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const __m256i nb = _mm256_cvtepu8_epi16(_mm_loadu_si128((const __m128i *)(srcp + x)));
            const __m256i abs_diff = _mm256_or_si256(_mm256_subs_epu16(center, nb), _mm256_subs_epu16(nb, center));
            const __m256i mask = _mm256_cmpgt_epi16(thres, abs_diff);
            sum = _mm256_adds_epu16(sum, _mm256_and_si256(nb, mask));
            count = _mm256_sub_epi16(count, mask);
        }
        srcp += stride;
    }

    sum = _mm256_adds_epu16(sum, _mm256_srli_epi16(count, 1));

    alignas(32) uint16_t counts[16];
    alignas(32) uint16_t divisors[16];
    _mm256_store_si256((__m256i *)counts, count);
    for (int i = 0; i < 16; i++)
        divisors[i] = divinp[counts[i]];

    sum = _mm256_mulhi_epu16(sum, _mm256_load_si256((const __m256i *)divisors));
    // packus works per 128 bit half: lanes 0-7 land in qword 0, lanes 8-15 in qword 2
    const __m256i packed = _mm256_permute4x64_epi64(_mm256_packus_epi16(sum, sum), 0x08);
    _mm_storeu_si128((__m128i *)dstp, _mm256_castsi256_si128(packed));
}

struct KernelAvx2 {
    static constexpr bool wide = true;
    static void block8(const uint8_t *srcp, uint8_t *dstp, int stride, int diff, int width, int height,
                       int threshold, const uint16_t *divinp) {
        sse2_block8(srcp, dstp, stride, diff, width, height, threshold, divinp);
    }
    static void block16(const uint8_t *srcp, uint8_t *dstp, int stride, int diff, int width, int height,
                        int threshold, const uint16_t *divinp) {
        avx2_block16(srcp, dstp, stride, diff, width, height, threshold, divinp);
    }
};

}

void smoothPlaneAvx2(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                     const uint16_t *divin, bool interlaced) {
    smoothPlane<KernelAvx2>(radius, src, dst, stride, w, h, threshold, divin, interlaced);
}

}
