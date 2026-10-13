#include "vtfDSBMgr.hpp"
#include "vtfZUtils.hpp"
#include "vtfZImage.hpp"
#include "vtfIotaUtils.hpp"

namespace vtf
{
int k;

template<class X, class V = std::vector<X>>
void print(const char* s, span::span<V> a, uint32_t n)
{
    std::cout << (s ? s : "");
    for (uint32_t i = 0; i < n && i < a.size(); ++i)
        std::cout << a[i] << ' ';
    std::cout << std::endl;
}

template<class X, class V = std::vector<X>>
int cmp(
    span::span<V> a,
    span::span<V> b,
    uint32_t n)
{
    print<X, V>("A\n", a, n);
    print<X, V>("B\n", b, n);
    X va, vb;
    for (uint32_t i = 0; i < n; ++i) {
        va = a[i]; vb = b[i];
        if (va != vb)
            return 1;
    }
    return 0;
}

[[maybe_unused]] int imageTest(ZQueue queue)
{
    ZDevice device = queue.getParam<ZDevice>();
    LayoutManager lm(device, queue);
    const uint32_t width = 64;
    const uint32_t height = 20;
    ZImage img = createImage(device, VK_FORMAT_R32_UINT, VK_IMAGE_TYPE_2D, width, height, VK_IMAGE_USAGE_STORAGE_BIT);
    ZImageView view = createImageView(img);
    lm.addBinding(view, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);

    auto coord = [&](uint32_t x, uint32_t y) {
        return y * width + x;
        };

    const uint32_t leadingPad = 5;
    std::vector<uint32_t> dst, src(leadingPad * 30 + width * height);

    LayoutManager::BindingRW rw;

    iotav(src, 1u);
    rw.srcElementIndex = leadingPad;
    rw.dstElementIndex = coord(0, 0);
    rw.imageInclusiveXYelement = coord(width / 2 - 1, height / 2 - 1);
    lm.writeBinding(0, src, rw);

    rw.srcElementIndex = coord(0, 0);
    rw.dstElementIndex = leadingPad * 2;
    rw.imageInclusiveXYelement = coord(width / 2 - 1, height / 2 - 1);
    lm.readBinding(0, dst, rw);

    int r1 = cmp<uint32_t>(
        span::make_span(src, leadingPad, src.size() - leadingPad),
        span::make_span(dst, leadingPad * 2, span::span_max), (width * height) / 4);

    iotav(src, 100u);
    rw.srcElementIndex = leadingPad * 2;
    rw.dstElementIndex = coord(width / 2, 0);
    rw.imageInclusiveXYelement = coord(width - 1, height / 2 - 1);
    lm.writeBinding(0, src, rw);

    rw.srcElementIndex = coord(width / 2, 0);
    rw.dstElementIndex = leadingPad;
    rw.imageInclusiveXYelement = coord(width - 1, height / 2 - 1);
    lm.readBinding(0, dst, rw);

    int r2 = cmp<uint32_t>(
        span::make_span(src, leadingPad * 2, src.size() - leadingPad * 2),
        span::make_span(dst, leadingPad, span::span_max), (width * height) / 4);

    iotav(src, 200u);
    rw.srcElementIndex = leadingPad * 3;
    rw.dstElementIndex = coord(0, height / 2);
    rw.imageInclusiveXYelement = coord(width / 2 - 1, height - 1);
    lm.writeBinding(0, src, rw);

    rw.srcElementIndex = rw.dstElementIndex;
    rw.dstElementIndex = leadingPad * 2;
    rw.imageInclusiveXYelement = rw.imageInclusiveXYelement;
    lm.readBinding(0, dst, rw);

    int r3 = cmp<uint32_t>(
        span::make_span(src, leadingPad * 3, src.size() - leadingPad * 3),
        span::make_span(dst, leadingPad * 2, span::span_max), (width * height) / 4);

    iotav(src, 300u);
    rw.srcElementIndex = leadingPad;
    rw.dstElementIndex = coord(width / 2, height / 2);
    rw.imageInclusiveXYelement = coord(width - 1, height - 1);
    lm.writeBinding(0, src, rw);

    rw.srcElementIndex = rw.dstElementIndex;
    rw.dstElementIndex = leadingPad;
    rw.imageInclusiveXYelement = rw.imageInclusiveXYelement;
    lm.readBinding(0, dst, rw);

    int r4 = cmp<uint32_t>(
        span::make_span(src, leadingPad, src.size() - leadingPad),
        span::make_span(dst, leadingPad, span::span_max), (width * height) / 4);

    iotav(src, 500u);
    rw.srcElementIndex = leadingPad * 3;
    rw.dstElementIndex = coord(0, 0);
    rw.imageInclusiveXYelement = coord(width - 1, height - 1);
    lm.writeBinding(0, src, rw);

    rw.srcElementIndex = coord(uint32_t(0.25 * width), uint32_t(0.25 * height));
    rw.dstElementIndex = leadingPad * 11;
    rw.imageInclusiveXYelement = coord(uint32_t(0.75 * width) - 1, uint32_t(0.75 * height) - 1);
    lm.readBinding(0, dst, rw);

    int r5 = 0;
    for (uint32_t i = 0; i < height / 2; ++i)
    {
        int rx = cmp<uint32_t>(
            span::make_span(src, leadingPad * 3 + rw.srcElementIndex + i * width, span::span_max),
            span::make_span(dst, leadingPad * 11 + i * (width / 2), span::span_max), width / 2);
        r5 = r5 + rx;
    }

    return r1 + r2 + r3 + r4 + r5;
}

int bufferTests(ZQueue queue)
{
    ZDevice device = queue.getParam<ZDevice>();
    LayoutManager lm(device, queue);

    ZBuffer buffer = createBuffer<uint32_t>(device, 30);
    lm.addBinding(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);

    std::vector<uint32_t> src(30), dst;
    iotav(src, 0u);

    LayoutManager::BindingRW rw;

    rw.srcElementIndex = 20;
    rw.dstElementIndex = 20;
    rw.requestedElementCount = 10;
    lm.writeBinding(0, src, rw);

    rw.srcElementIndex = 10;
    rw.dstElementIndex = 10;
    rw.requestedElementCount = 10;
    lm.writeBinding(0, src, rw);

    rw.srcElementIndex = 0;
    rw.dstElementIndex = 0;
    rw.requestedElementCount = 10;
    lm.writeBinding(0, src, rw);

    rw.srcElementIndex = 20;
    rw.dstElementIndex = 20;
    rw.requestedElementCount = 10;
    lm.readBinding(0, dst, rw);

    rw.srcElementIndex = 10;
    rw.dstElementIndex = 10;
    rw.requestedElementCount = 10;
    lm.readBinding(0, dst, rw);

    rw.srcElementIndex = 0;
    rw.dstElementIndex = 0;
    rw.requestedElementCount = 10;
    lm.readBinding(0, dst, rw);

    return dst == src ? 0 : 1;
}

int DescriptorSetBindingManager::selfTests(ZQueue queue)
{
    return bufferTests(queue) + imageTest(queue);
}

} // namespace vtf
