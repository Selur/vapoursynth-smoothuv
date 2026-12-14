#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <VapourSynth4.h>
#include <VSHelper4.h>

#include "kernels.hpp"


typedef struct SmoothUVData {
    VSNode *clip;
    const VSVideoInfo *vi;

    int radius;
    int threshold;
    bool interlaced;
    bool interlaced_exists;

    uint16_t divin[256];
    smoothuv::PlaneFn plane;
} SmoothUVData;


static const VSFrame *VS_CC smoothUVGetFrame(int n, int activationReason, void *instanceData, void **frameData, VSFrameContext *frameCtx, VSCore *core, const VSAPI *vsapi) {
    (void)frameData;

    const SmoothUVData *d = (const SmoothUVData *)instanceData;

    if (activationReason == arInitial) {
        vsapi->requestFrameFilter(n, d->clip, frameCtx);
    } else if (activationReason == arAllFramesReady) {
        const VSFrame *src = vsapi->getFrameFilter(n, d->clip, frameCtx);

        int width = vsapi->getFrameWidth(src, 0);
        int height = vsapi->getFrameHeight(src, 0);

        // Reuse the luma plane, allocate memory for the chroma planes.
        const VSFrame *plane_src[3] = { src, nullptr, nullptr };
        int planes[3] = { 0 };

        VSFrame *dst = vsapi->newVideoFrame2(&d->vi->format, width, height, plane_src, planes, src, core);

        const VSMap *props = vsapi->getFramePropertiesRO(src);
        int err;
        int64_t field_based = vsapi->mapGetInt(props, "_FieldBased", 0, &err);

        bool interlaced = field_based == 1 || field_based == 2;
        if (d->interlaced_exists)
            interlaced = d->interlaced;

        for (int plane = 1; plane < 3; plane++) {
            const uint8_t *srcp = vsapi->getReadPtr(src, plane);
            uint8_t *dstp = vsapi->getWritePtr(dst, plane);

            ptrdiff_t stride = vsapi->getStride(src, plane);
            width = vsapi->getFrameWidth(src, plane);
            height = vsapi->getFrameHeight(src, plane);

            d->plane(d->radius, srcp, dstp, (int)stride, width, height, d->threshold, d->divin, interlaced);
        }

        vsapi->freeFrame(src);

        return dst;
    }

    return nullptr;
}


static void VS_CC smoothUVFree(void *instanceData, VSCore *core, const VSAPI *vsapi) {
    (void)core;

    SmoothUVData *d = (SmoothUVData *)instanceData;

    vsapi->freeNode(d->clip);

    free(d);
}


static void VS_CC smoothUVCreate(const VSMap *in, VSMap *out, void *userData, VSCore *core, const VSAPI *vsapi) {
    (void)userData;

    SmoothUVData d;
    memset(&d, 0, sizeof(d));

    int err;

    d.radius = vsh::int64ToIntS(vsapi->mapGetInt(in, "radius", 0, &err));
    if (err)
        d.radius = 3;

    d.threshold = vsh::int64ToIntS(vsapi->mapGetInt(in, "threshold", 0, &err));
    if (err)
        d.threshold = 270;

    d.interlaced = !!vsapi->mapGetInt(in, "interlaced", 0, &err);
    d.interlaced_exists = !err;


    if (d.radius < 1 || d.radius > 7) {
        vsapi->mapSetError(out, "SmoothUV: radius must be between 1 and 7 (inclusive).");
        return;
    }

    if (d.threshold < 0 || d.threshold > 450) {
        vsapi->mapSetError(out, "SmoothUV: threshold must be between 0 and 450 (inclusive).");
        return;
    }

    int opt = vsh::int64ToIntS(vsapi->mapGetInt(in, "opt", 0, &err));
    if (err)
        opt = -1;
    d.plane = smoothuv::selectPlaneFn(opt);
    if (!d.plane) {
        vsapi->mapSetError(out, "SmoothUV: opt is not supported by this CPU or build.");
        return;
    }


    d.clip = vsapi->mapGetNode(in, "clip", 0, nullptr);
    d.vi = vsapi->getVideoInfo(d.clip);

    if (!vsh::isConstantVideoFormat(d.vi) ||
        d.vi->format.sampleType != stInteger ||
        d.vi->format.bitsPerSample != 8 ||
        d.vi->format.colorFamily != cfYUV) {
        vsapi->mapSetError(out, "SmoothUV: only 8 bit YUV with constant format supported.");
        vsapi->freeNode(d.clip);
        return;
    }


    for (int i = 1; i < 256; i++)
        d.divin[i] = (uint16_t)std::min((int)(65536.0 / i + 0.5), 65535);


    SmoothUVData *data = (SmoothUVData *)malloc(sizeof(SmoothUVData));
    *data = d;

    VSFilterDependency deps[] = { { data->clip, rpStrictSpatial } };
    vsapi->createVideoFilter(out, "SmoothUV", data->vi, smoothUVGetFrame, smoothUVFree, fmParallel, deps, 1, data, core);
}


VS_EXTERNAL_API(void) VapourSynthPluginInit2(VSPlugin *plugin, const VSPLUGINAPI *vspapi) {
    vspapi->configPlugin("com.nodame.smoothuv", "smoothuv", "SmoothUV is a spatial derainbow filter", VS_MAKE_VERSION(1, 2), VAPOURSYNTH_API_VERSION, 0, plugin);
    vspapi->registerFunction("SmoothUV",
                             "clip:vnode;"
                             "radius:int:opt;"
                             "threshold:int:opt;"
                             "interlaced:int:opt;"
                             "opt:int:opt;",
                             "clip:vnode;",
                             smoothUVCreate, nullptr, plugin);
}
