// Plane functions of the instruction set tiers and the runtime choice.
#pragma once

#include <cstdint>

namespace smoothuv {

using PlaneFn = void (*)(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                         const uint16_t *divin, bool interlaced);

void smoothPlaneC(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                  const uint16_t *divin, bool interlaced);
#if defined(SMOOTHUV_X86)
void smoothPlaneSse2(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                     const uint16_t *divin, bool interlaced);
void smoothPlaneAvx2(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                     const uint16_t *divin, bool interlaced);
#elif defined(SMOOTHUV_NEON)
void smoothPlaneNeon(int radius, const uint8_t *src, uint8_t *dst, int stride, int w, int h, int threshold,
                     const uint16_t *divin, bool interlaced);
#endif

// opt: -1 best available, 0 C++, 1 SSE2, 2 AVX2, 3 NEON; nullptr when this CPU or build lacks it.
PlaneFn selectPlaneFn(int opt);

}
