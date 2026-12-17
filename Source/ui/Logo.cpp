#include "Logo.h"
#include "TxCommonData.h"

namespace tx
{
juce::String logoSvg (LogoColor c)
{
    return c == LogoColor::blanco ? juce::String::fromUTF8 (TxCommonData::TxSoundlogoblanco_svg, TxCommonData::TxSoundlogoblanco_svgSize)
                                  : juce::String::fromUTF8 (TxCommonData::TxSoundlogonegro_svg, TxCommonData::TxSoundlogonegro_svgSize);
}

juce::Image logoImage (LogoColor c, int px)
{
    juce::Image img (juce::Image::ARGB, juce::jmax (1, px), juce::jmax (1, px), true, juce::SoftwareImageType());
    if (const auto xml = juce::parseXML (logoSvg (c)))
        if (const auto d = juce::Drawable::createFromSVG (*xml))
        {
            juce::Graphics g (img);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            d->drawWithin (g, img.getBounds().toFloat(), juce::RectanglePlacement::centred, 1.0f);   // ajusta al dibujo, sin margen
        }
    return img;
}

void Logo::draw (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto r = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), area.getHeight()), juce::jmin (area.getWidth(), area.getHeight()));
    if (! g.getClipBounds().toFloat().intersects (r)) return;
    const int px = juce::roundToInt (r.getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor());
    if (cache.getWidth() != px) cache = logoImage (color, px);
    g.setOpacity (1.0f);
    g.drawImage (cache, r);
}
} // namespace tx
