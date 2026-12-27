#include "Pixels.h"

namespace valley::faces::px
{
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
