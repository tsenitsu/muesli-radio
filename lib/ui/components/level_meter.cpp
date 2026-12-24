module;
#include <visage_ui/frame.h>
module level_meter;

import colors;
import fonts;

namespace ui::components {

namespace {

// The scale goes from here to 0 dB, full scale
constexpr float MIN_LEVEL { -60.f };
// Between two values of the scale, when the meter is tall enough
constexpr float VALUE_STEP { 3.f };
// At 60 frames per second: 20 dB in 1.7 s, as digital peak meters usually do, and 2 s
constexpr float FALL { 0.2f };
constexpr int CLIP_FRAMES { 120 };

// Room for "-Inf" at every display scale
constexpr float VALUE_W { 28.f };
constexpr float VALUE_H { 16.f };
constexpr float VALUE_FONT_SIZE { 10.f };
constexpr float GAP { 4.f };
constexpr float TICK_W { 4.f };
constexpr float BARS_X { VALUE_W + GAP + TICK_W + GAP };
constexpr float BARS_W { LevelMeter::WIDTH - BARS_X };
constexpr float CLIP_LIGHT_H { 4.f };

}

LevelMeter::LevelMeter()
 :  m_barsFrame {},
    m_bars {} {
    m_barsFrame.onDraw() += [this](visage::Canvas& canvas) { drawBars(canvas); };
    addChild(m_barsFrame);
}

auto LevelMeter::levels(const std::span<const float> peaks) -> void {
    if (peaks.size() != m_bars.size()) {
        m_bars.assign(peaks.size(), Bar { MIN_LEVEL, 0 });
        m_barsFrame.redraw();
    }

    for (auto&& [bar, peak] : std::views::zip(m_bars, peaks)) {
        const Bar last { bar };
        bar.m_level = std::max({ MIN_LEVEL, last.m_level - FALL, std::min(20.f * std::log10(peak), 0.f) });
        bar.m_clipFrames = peak >= 1.f ? CLIP_FRAMES : std::max(last.m_clipFrames - 1, 0);

        if (bar != last)
            m_barsFrame.redraw();
    }
}

auto LevelMeter::draw(visage::Canvas& canvas) -> void {
    // As many values as fit
    float step { VALUE_STEP };
    while (step < -MIN_LEVEL and levelY(-step) - levelY(0.f) < VALUE_H)
        step *= 2.f;

    canvas.setColor(colors::MeterScale);
    const visage::Font font { VALUE_FONT_SIZE, fonts::jetbrainsMonoRegular, dpiScale() };
    for (float level { 0.f }; level >= MIN_LEVEL; level -= step) {
        const float y { levelY(level) };
        // The bars are empty at the lowest level, as with silence
        const std::string value { level > MIN_LEVEL ? std::format("{}", level) : "-Inf" };
        canvas.text(value, font, visage::Font::kRight, 0.f, y - (VALUE_H * 0.5f), VALUE_W, VALUE_H);
        canvas.fill(VALUE_W + GAP, y, TICK_W, 1.f / dpiScale());
    }
}

auto LevelMeter::resized() -> void {
    m_barsFrame.setBounds(BARS_X, 0.f, BARS_W, height());
}

auto LevelMeter::drawBars(visage::Canvas& canvas) const -> void {
    const float top { levelY(0.f) };
    const float bottom { levelY(MIN_LEVEL) };
    // A single bar is as wide as two with their gap
    const float pitch { (BARS_W + GAP) / static_cast<float>(m_bars.size()) };
    const float barW { pitch - GAP };

    float x { 0.f };
    for (const auto& bar : m_bars) {
        canvas.setColor(bar.m_clipFrames > 0 ? colors::MeterClip : colors::MeterTrack);
        canvas.fill(x, 0.f, barW, CLIP_LIGHT_H);
        canvas.setColor(colors::MeterTrack);
        canvas.fill(x, top, barW, bottom - top);

        const float barY { levelY(bar.m_level) };
        canvas.setColor(colors::MeterBar);
        canvas.fill(x, barY, barW, bottom - barY);

        x += pitch;
    }
}

auto LevelMeter::levelY(const float level) const -> float {
    // Half of the first value is above the scale, and half of the last one below it
    return std::round(((VALUE_H * 0.5f) + ((height() - VALUE_H) * level / MIN_LEVEL)) * dpiScale()) / dpiScale();
}

}
