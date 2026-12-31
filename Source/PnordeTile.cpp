// ============================================================================
// PnordeTile.cpp - v1.0.0 a picture that a Mac shows without copying it first
// ============================================================================
// WHAT IT DOES
//   PnordeTile::make() for the Mac. Only a Mac builds this file.
// WHO USES IT
//   See PnordeTile.h.
// HOW IT WORKS
//   JUCE asks every picture whether it has a form of its own for the Mac (a CGImage). Only if not, JUCE makes one, with a
//   copy of all points. This picture says yes: its CGImage only knows where the points lie. When somebody writes into the
//   picture, the CGImage is thrown away, so the Mac never thinks that it has seen these points before.
// BE CAREFUL
//   The Mac may keep a CGImage longer than PNORDE keeps the picture. That is why the points are counted: whoever needs them
//   last gives them back.
//   It uses a part of JUCE that is not meant for others (juce_ImagePixelDataNativeExtensions.h). If a new JUCE does not
//   build with it any more, let make() do on a Mac what it does elsewhere (PnordeTile.h). Then everything works, a little slower.
// ============================================================================
#include "PnordeTile.h"
#if JUCE_MAC
#include <cstdint>
#include <memory>
#include <vector>
#include <CoreGraphics/CoreGraphics.h>
#include <juce_core/native/juce_CFHelpers_mac.h>
#include <juce_graphics/images/juce_ImagePixelDataNativeExtensions.h>

namespace PnordeTile
{
namespace
{
class Direct final : public juce::ImagePixelData
{
public:
    Direct(int w, int h) : juce::ImagePixelData(juce::Image::ARGB, w, h), points(new Points())
    {
        points->list.resize(static_cast<size_t>(w) * static_cast<size_t>(h + 1));      // JUCE adds a row, too: the Mac sometimes looks a little further
    }
    std::unique_ptr<juce::LowLevelGraphicsContext> createLowLevelContext() override { shown.reset(); return std::make_unique<juce::LowLevelGraphicsSoftwareRenderer>(juce::Image(juce::ImagePixelData::Ptr(this))); }
    juce::ImagePixelData::Ptr clone() override { auto* other = new Direct(width, height); other->points->list = points->list; return juce::ImagePixelData::Ptr(other); }
    std::unique_ptr<juce::ImageType> createType() const override { return std::make_unique<juce::NativeImageType>(); }
    void initialiseBitmapData(juce::Image::BitmapData& d, int x, int y, juce::Image::BitmapData::ReadWriteMode mode) override
    {
        const auto first = static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x);
        d.data = reinterpret_cast<juce::uint8*>(points->list.data() + first); d.size = (points->list.size() - first) * sizeof(std::uint32_t);
        d.pixelFormat = pixelFormat; d.pixelStride = 4; d.lineStride = width * 4;
        if (mode != juce::Image::BitmapData::readOnly) shown.reset();
    }
    NativeExtensions getNativeExtensions() override
    {
        struct Answer
        {
            juce::ReferenceCountedObjectPtr<Direct> tile;
            juce::Point<int> getTopLeft() const { return {}; }
            CGContextRef getCGContext() const { return nullptr; }
            juce::CFUniquePtr<CGImageRef> getCGImage(CGColorSpaceRef colours) const { return tile->forMac(colours); }
        };
        return NativeExtensions { Answer { juce::ReferenceCountedObjectPtr<Direct>(this) } };
    }
private:
    struct Points final : juce::ReferenceCountedObject { std::vector<std::uint32_t> list; };
    // What the Mac gets. It holds on to the points until it has done its work.
    juce::CFUniquePtr<CGImageRef> forMac(CGColorSpaceRef colours)
    {
        if (shown == nullptr)
        {
            points->incReferenceCount();
            const juce::CFUniquePtr<CGDataProviderRef> source { CGDataProviderCreateWithData(points.get(), points->list.data(), points->list.size() * sizeof(std::uint32_t),
                [](void* p, const void*, size_t) { static_cast<Points*>(p)->decReferenceCount(); }) };
            shown.reset(CGImageCreate(static_cast<size_t>(width), static_cast<size_t>(height), 8, 32, static_cast<size_t>(width) * 4, colours,
                                      static_cast<CGBitmapInfo>(static_cast<std::uint32_t>(kCGImageAlphaPremultipliedFirst) | static_cast<std::uint32_t>(kCGBitmapByteOrder32Host)), source.get(), nullptr, true, kCGRenderingIntentDefault));
        }
        return juce::CFUniquePtr<CGImageRef> { CGImageRetain(shown.get()) };
    }
    juce::ReferenceCountedObjectPtr<Points> points;
    juce::CFUniquePtr<CGImageRef> shown;
};
}

juce::Image make(int w, int h, const juce::ImageType&) { return juce::Image(juce::ImagePixelData::Ptr(new Direct(w, h))); }
}
#endif
