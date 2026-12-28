module;
#include <visage_ui/frame.h>
module mixer;

import colors;

namespace ui::components {

namespace {

// Before the first strip and after the last one
constexpr float PADDING { 10.f };
constexpr float STRIP_GAP { 4.f };
// The strips leave room for it even when they all fit, so that they are always as tall
constexpr float SCROLL_BAR_H { 12.f };
constexpr float THUMB_H { 4.f };
// How far a notch of the wheel scrolls
constexpr float WHEEL_SCROLL { 100.f };
// Visage checks its timers once per frame: at 60 Hz, this one is due at each. The shortest block of a stream lasts longer than a
// frame, 21 ms, so the meters see them all
constexpr int METER_INTERVAL_MS { 10 };

}

auto Mixer::onMeter(std::function<std::span<const std::span<const float>>()> callback) -> void {
    m_onMeter = std::move(callback);
    startTimer(METER_INTERVAL_MS);
}

auto Mixer::add(std::unique_ptr<ChannelStrip> strip) -> void {
    addChild(strip.get());
    m_strips.push_back(std::move(strip));
    layout();
}

auto Mixer::clear() -> void {
    m_strips.clear();
    layout();
}

auto Mixer::enabled(const bool shouldEnable) const -> void {
    for (const auto& strip : m_strips)
        strip->enabled(shouldEnable);
}

auto Mixer::draw(visage::Canvas& canvas) -> void {
    using namespace visage::dimension;

    if (stripsW() <= width())
        return;

    // The scroll bar is what the mixer shows of the strips, scaled down to its track
    const float scale { (width() - (PADDING * 2.f)) / stripsW() };
    canvas.setColor(colors::ComponentTextSecondary);
    canvas.roundedRectangle(PADDING + (m_scroll * scale), 100_vh - ((SCROLL_BAR_H + THUMB_H) * 0.5f),
                            width() * scale, THUMB_H, THUMB_H * 0.5f);
}

auto Mixer::resized() -> void {
    // An open list keeps the size and place it opened with
    for (const auto& strip : m_strips)
        strip->closeLists();

    layout();
}

auto Mixer::mouseDown(const visage::MouseEvent& e) -> void {
    m_dragX = e.position.x;
    m_dragScroll = m_scroll;
}

auto Mixer::mouseDrag(const visage::MouseEvent& e) -> void {
    m_scroll = m_dragScroll + ((e.position.x - m_dragX) * stripsW() / (width() - (PADDING * 2.f)));
    layout();
}

auto Mixer::mouseWheel(const visage::MouseEvent& e) -> bool {
#if defined(__APPLE__)
    // Visage passes on macOS's own sign, the opposite of the other platforms'
    const float horizontal { -e.precise_wheel_delta_x };
#else
    const float horizontal { e.precise_wheel_delta_x };
#endif

    // Turned away from the user, the wheel scrolls back
    m_scroll += (horizontal - e.precise_wheel_delta_y) * WHEEL_SCROLL;
    layout();
    return true;
}

auto Mixer::timerCallback() -> void {
    for (auto&& [strip, peaks] : std::views::zip(m_strips, m_onMeter()))
        strip->levels(peaks);
}

auto Mixer::layout() -> void {
    m_scroll = std::clamp(m_scroll, 0.f, std::max(stripsW() - width(), 0.f));

    // From a whole pixel, so that the outlines of the lists they open are sharp
    float x { std::round((PADDING - m_scroll) * dpiScale()) / dpiScale() };
    for (const auto& strip : m_strips) {
        strip->setBounds(x, 0.f, ChannelStrip::WIDTH, height() - SCROLL_BAR_H);
        x += ChannelStrip::WIDTH + STRIP_GAP;
    }

    redraw();
}

auto Mixer::stripsW() const -> float {
    return (PADDING * 2.f) + (static_cast<float>(m_strips.size()) * (ChannelStrip::WIDTH + STRIP_GAP)) - STRIP_GAP;
}

}
