// Tiers built with the baseline instruction set (C++, SSE2 on x86, NEON on AArch64) and the runtime choice.
#include "smooth_impl.hpp"
#include "kernels.hpp"

#if defined(SMOOTHUV_X86)
#include "kernel_sse2.hpp"
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#elif defined(SMOOTHUV_NEON)
#include <arm_neon.h>
#endif

namespace smoothuv {
namespace {

#if defined(SMOOTHUV_X86)
struct KernelSse2 {
    static constexpr bool wide = false;
    static void block8(const uint8_t *srcp, uint8_t *dstp, int stride, int diff, int width, int height,
                       int threshold, const uint16_t *divinp) {
        sse2_block8(srcp, dstp, stride, diff, width, height, threshold, divinp);
    }
    static void block16(const uint8_t *, uint8_t *, int, int, int, int, int, const uint16_t *) {}
};

bool cpuHasAvx2() {
    unsigned r[4];
#if defined(_MSC_VER)
    int t[4];
    __cpuidex(t, 0, 0);
    const unsigned maxLeaf = static_cast<unsigned>(t[0]);
    __cpuidex(t, 1, 0);
    for (int i = 0; i < 4; i++)
        r[i] = static_cast<unsigned>(t[i]);
#else
    __cpuid_count(0, 0, r[0], r[1], r[2], r[3]);
    const unsigned maxLeaf = r[0];
    __cpuid_count(1, 0, r[0], r[1], r[2], r[3]);
#endif
    const bool osxsave = (r[2] >> 27) & 1, avx = (r[2] >> 28) & 1;
    if (!osxsave || !avx || maxLeaf < 7)
        return false;
#if defined(_MSC_VER)
    // OS saves XMM and YMM state
    if ((_xgetbv(0) & 0x6) != 0x6)
        return false;
    __cpuidex(t, 7, 0);
    return (static_cast<unsigned>(t[1]) >> 5) & 1;
#else
    unsigned lo, hi;
    __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
    if ((lo & 0x6) != 0x6)
        return false;
    __cpuid_count(7, 0, r[0], r[1], r[2], r[3]);
    return (r[1] >> 5) & 1;
#endif
}
#elif defined(SMOOTHUV_NEON)
// The 8 lanes of the SSE2 arithmetic.
struct KernelNeon {
    static constexpr bool wide = false;
    static void block8(const uint8_t *srcp, uint8_t *dstp, int stride, int diff, int width, int height,
                       int threshold, const uint16_t *divinp) {
        const uint16x8_t thres = vdupq_n_u16(static_cast<uint16_t>(threshold));
        uint16x8_t sum = vdupq_n_u16(0);
        uint16x8_t count = vdupq_n_u16(0);
        const uint16x8_t center = vmovl_u8(vld1_u8(srcp));

        srcp = srcp - diff;

        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                const uint16x8_t nb = vmovl_u8(vld1_u8(srcp + x));
                const uint16x8_t mask = vcgtq_u16(thres, vabdq_u16(center, nb));
                sum = vqaddq_u16(sum, vandq_u16(nb, mask));
                count = vsubq_u16(count, mask);
            }
            srcp += stride;
        }

        sum = vqaddq_u16(sum, vshrq_n_u16(count, 1));

        uint16_t counts[8];
        uint16_t divisors[8];
        vst1q_u16(counts, count);
        for (int i = 0; i < 8; i++)
            divisors[i] = divinp[counts[i]];
        const uint16x8_t div = vld1q_u16(divisors);

        // high half of the 32 bit products, as _mm_mulhi_epu16
        const uint16x4_t lo = vshrn_n_u32(vmull_u16(vget_low_u16(sum), vget_low_u16(div)), 16);
        const uint16x4_t hi = vshrn_n_u32(vmull_u16(vget_high_u16(sum), vget_high_u16(div)), 16);
        // signed saturation to 0..255, as _mm_packus_epi16
        vst1_u8(dstp, vqmovun_s16(vreinterpretq_s16_u16(vcombine_u16(lo, hi))));
    }
    static void block16(const uint8_t *, uint8_t *, int, int, int, int, int, const uint16_t *) {}
};
#endif

}

void smoothPlaneC(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                  const uint16_t *divin, bool interlaced) {
    smoothPlane<KernelC>(radius, src, dst, stride, w, h, threshold, divin, interlaced);
}

#if defined(SMOOTHUV_X86)
void smoothPlaneSse2(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                     const uint16_t *divin, bool interlaced) {
    smoothPlane<KernelSse2>(radius, src, dst, stride, w, h, threshold, divin, interlaced);
}
#elif defined(SMOOTHUV_NEON)
void smoothPlaneNeon(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                     const uint16_t *divin, bool interlaced) {
    smoothPlane<KernelNeon>(radius, src, dst, stride, w, h, threshold, divin, interlaced);
}
#endif

PlaneFn selectPlaneFn(int opt) {
    if (opt == 0)
        return smoothPlaneC;
#if defined(SMOOTHUV_X86)
    static const bool avx2 = cpuHasAvx2();
    switch (opt) {
    case -1: return avx2 ? smoothPlaneAvx2 : smoothPlaneSse2;
    case 1: return smoothPlaneSse2;
    case 2: return avx2 ? smoothPlaneAvx2 : nullptr;
    default: return nullptr;
    }
#elif defined(SMOOTHUV_NEON)
    return (opt == -1 || opt == 3) ? smoothPlaneNeon : nullptr;
#else
    return opt == -1 ? smoothPlaneC : nullptr;
#endif
}

}
