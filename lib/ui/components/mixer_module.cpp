module;
#include <visage_ui/frame.h>
export module mixer;

import std;
import channel_strip;

namespace ui::components {

// Channel strips side by side, as tall as the mixer. When they don't fit its width, the wheel and the bar under them scroll them
export class Mixer : public visage::Frame, public visage::EventTimer {
public:
    // Called at each frame, for the peaks of each strip's channels, in the order the strips were added
    auto onMeter(std::function<std::span<const std::span<const float>>()> callback) -> void;

    auto add(std::unique_ptr<ChannelStrip> strip) -> void;
    auto clear() -> void;
    auto enabled(bool shouldEnable) const -> void;

    auto draw(visage::Canvas& canvas) -> void override;
    auto resized() -> void override;
    auto mouseDown(const visage::MouseEvent& e) -> void override;
    auto mouseDrag(const visage::MouseEvent& e) -> void override;
    auto mouseWheel(const visage::MouseEvent& e) -> bool override;
    auto timerCallback() -> void override;

private:
    // Places the strips where they are scrolled to
    auto layout() -> void;
    // What the strips take, with the room around them
    [[nodiscard]] auto stripsW() const -> float;

    std::vector<std::unique_ptr<ChannelStrip>> m_strips;
    std::function<std::span<const std::span<const float>>()> m_onMeter;
    float m_scroll { 0.f };
    // Where the mouse pressed the scroll bar, and how far the strips were scrolled then
    float m_dragX { 0.f };
    float m_dragScroll { 0.f };
};

}
