#include "StartupIntro.h"
#include "MBStudioLookAndFeel.h"
#include <cmath>

namespace asf::intro
{
namespace
{
float smooth (float a, float b, float x)
{
    const float u = juce::jlimit (0.0f, 1.0f, (x - a) / (b - a));
    return u * u * (3.0f - 2.0f * u);
}
} // namespace

void paint (juce::Graphics& g, juce::Rectangle<float> area, double tSeconds)
{
    const float t = (float) tSeconds;
    const auto c = area.getCentre();
    const float unit = area.getHeight();

    g.setColour (juce::Colours::black);
    g.fillRect (area);

    // triangoli: partono dal centro, si allontanano e svaniscono quando compare il logo
    const float burst = smooth (0.2f, 1.6f, t);
    const float fade = 1.0f - smooth (1.6f, 2.6f, t);
    for (int i = 0; i < 14; ++i)
    {
        const float angle = (float) i * juce::MathConstants<float>::twoPi / 14.0f + 0.3f * std::sin ((float) i * 7.3f);
        const float reach = unit * 0.45f * (0.6f + 0.9f * (0.4f + 0.6f * std::fmod ((float) i * 0.37f, 1.0f))) * burst;
        const float size = unit * 0.05f * (1.0f + 0.5f * (float) (i % 3));

        juce::Path tri;
        tri.addTriangle (0.0f, -size, size * 0.87f, size * 0.5f, -size * 0.87f, size * 0.5f);
        const auto colour = (i % 2 == 0 ? juce::Colour (0xff3d8bff) : juce::Colours::white);
        g.setColour (colour.withAlpha (juce::jlimit (0.0f, 1.0f, fade) * 0.9f));
        g.fillPath (tri, juce::AffineTransform::rotation (angle + t * 1.5f)
                             .translated (c.x + std::cos (angle) * reach, c.y + std::sin (angle) * reach));
    }

    // logo e nome del prodotto
    const float logoAlpha = smooth (0.3f, 1.1f, t) * (1.0f - smooth (2.3f, 3.0f, t));
    if (logoAlpha > 0.0f)
    {
        const float lw = juce::jmin (area.getWidth() * 0.5f, unit * 2.4f);
        const juce::Rectangle<float> logo (c.x - lw * 0.5f, c.y - unit * 0.22f, lw, unit * 0.3f);

        g.beginTransparencyLayer (logoAlpha);
        mbstudio::ui::paintLogo (g, logo, false, mbstudio::ui::Imprint::printed, juce::Justification::centred);
        g.setColour (juce::Colour (0xff9b9da2));
        g.setFont (mbstudio::ui::Fonts::label (juce::jlimit (10.0f, 26.0f, unit * 0.1f)));
        g.drawText ("AI SONG FIXER", juce::Rectangle<float> (logo.getX(), logo.getBottom() + unit * 0.04f, lw, unit * 0.12f),
                    juce::Justification::centred);
        g.endTransparencyLayer();
    }
}

StartupSplash::StartupSplash()
{
    setInterceptsMouseClicks (false, false);
    startTime = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    startTimerHz (30);
}

double StartupSplash::elapsed() const
{
    return juce::Time::getMillisecondCounterHiRes() / 1000.0 - startTime;
}

void StartupSplash::paint (juce::Graphics& g)
{
    asf::intro::paint (g, getLocalBounds().toFloat(), elapsed());
}

void StartupSplash::timerCallback()
{
    if (elapsed() >= duration)
    {
        stopTimer();
        setVisible (false);
        return;
    }
    repaint();
}
} // namespace asf::intro
