#include "Pixels.h"

namespace valley::faces::px
{
float film (float c)
{
    c *= 0.9f;
    c = c * (2.51f * c + 0.03f) / (c * (2.43f * c + 0.59f) + 0.14f);
    return 255.0f * std::pow (clamp (c), 1.0f / 2.2f);
}

float mirror (float nx, float ny, float nz, float soft)
{
    struct V
    {
        float x, y, z;
        V (float a, float b, float c)  : x (a), y (b), z (c) {}
        float operator* (V o) const     { return x * o.x + y * o.y + z * o.z; }
        V operator^ (V o) const         { return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x }; }
        V normalised() const            { const float l = std::sqrt (*this * *this); return { x / l, y / l, z / l }; }
    };
    struct Window { V dir, right, up; float u, v, power; };
    static const auto windows = []
    {
        const auto make = [] (V d, float u, float v, float power)
        {
            d = d.normalised();
            const auto right = (V (0, 1, 0) ^ d).normalised();
            return Window { d, right, d ^ right, u, v, power };
        };
        return std::array<Window, 3> { make ({ -0.55f, 0.95f, 0.75f }, 0.75f, 0.34f, 6.0f),
                                       make ({ 0.9f, -0.2f, 0.8f }, 0.20f, 0.60f, 1.1f),
                                       make ({ 0.1f, -0.75f, 0.7f }, 1.20f, 0.10f, 0.9f) };
    }();
    const V d (nx * 2.0f * nz, ny * 2.0f * nz, 2.0f * nz * nz - 1.0f);
    float c = 0.10f + 0.20f * clamp (0.5f + 0.5f * d.y);
    for (auto& w : windows)
        if (const float k = d * w.dir; k > 0.05f)
            c += w.power * smooth (1.0f + soft, 1.0f - soft, std::abs ((d * w.right) / k) / w.u) * smooth (1.0f + soft, 1.0f - soft, std::abs ((d * w.up) / k) / w.v);
    return c;
}

float toEdge (float x, float y, juce::Rectangle<float> r, float corner)
{
    const float a = std::abs (x - r.getCentreX()) - r.getWidth() * 0.5f + corner, b = std::abs (y - r.getCentreY()) - r.getHeight() * 0.5f + corner;
    return std::hypot (juce::jmax (a, 0.0f), juce::jmax (b, 0.0f)) + juce::jmin (juce::jmax (a, b), 0.0f) - corner;
}

juce::Image piece (const char* data, int size)
{
    auto image = juce::ImageFileFormat::loadFrom (data, (size_t) size);
    return juce::SoftwareImageType().convert (image.convertedToFormat (juce::Image::ARGB));
}

juce::Image reduced (const juce::Image& source, int w, int h)
{
    auto result = blank (w, h);
    const juce::Image::BitmapData from (source, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData to (result, juce::Image::BitmapData::writeOnly);
    const float sx = (float) from.width / (float) to.width, sy = (float) from.height / (float) to.height;

    for (int y = 0; y < to.height; ++y)
        for (int x = 0; x < to.width; ++x)
        {
            const float x0 = (float) x * sx, x1 = x0 + sx, y0 = (float) y * sy, y1 = y0 + sy;
            float sum[4] {}, weight = 0.0f;

            for (int j = (int) y0; j < juce::jmin (from.height, (int) std::ceil (y1)); ++j)
                for (int i = (int) x0; i < juce::jmin (from.width, (int) std::ceil (x1)); ++i)
                {
                    const float k = (juce::jmin (x1, (float) (i + 1)) - juce::jmax (x0, (float) i)) * (juce::jmin (y1, (float) (j + 1)) - juce::jmax (y0, (float) j));
                    if (k <= 0.0f) continue;
                    const auto* p = reinterpret_cast<const juce::PixelARGB*> (from.getPixelPointer (i, j));
                    sum[0] += k * p->getAlpha(); sum[1] += k * p->getRed(); sum[2] += k * p->getGreen(); sum[3] += k * p->getBlue();
                    weight += k;
                }

            if (weight > 0.0f)
                reinterpret_cast<juce::PixelARGB*> (to.getPixelPointer (x, y))->setARGB (byte (sum[0] / weight), byte (sum[1] / weight), byte (sum[2] / weight), byte (sum[3] / weight));
        }

    return result;
}

void Sprite::draw (juce::Graphics& g, juce::Rectangle<float> area)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int w = juce::jmax (1, juce::roundToInt (area.getWidth() * scale)), h = juce::jmax (1, juce::roundToInt (area.getHeight() * scale));
    if (sizes.size() > 12) sizes.clear();       // al arrastrar el borde del panel pasan muchos tamaños
    auto& image = sizes[{ w, h }];
    if (image.isNull()) image = reduced (original, w, h);
    g.setOpacity (1.0f);        // si no, sale con la transparencia del último color
    g.drawImage (image, area);
}
}
