module;
#include <visage_ui/frame.h>
export module level_meter;

import std;

namespace ui::components {

// A vertical meter in dB: a bar for each channel, with a clip light on top of it, and their scale on the left
export class LevelMeter : public visage::Frame {
public:
    static constexpr float WIDTH { 60.f };

    LevelMeter();

    // The peaks of the channels, one or two, at each frame. A bar rises to its peak at once, and falls slowly
    auto levels(std::span<const float> peaks) -> void;

    auto draw(visage::Canvas& canvas) -> void override;
    auto resized() -> void override;

private:
    struct Bar {
        // In dB
        float m_level;
        // How many frames the clip light stays on
        int m_clipFrames;

        auto operator==(const Bar&) const -> bool = default;
    };

    auto drawBars(visage::Canvas& canvas) const -> void;
    // How far from the top a level is, on a whole pixel, so that the bars and the scale are sharp
    [[nodiscard]] auto levelY(float level) const -> float;

    // In a frame of their own: they move all the time, and the scale beside them isn't drawn again with them
    visage::Frame m_barsFrame;
    std::vector<Bar> m_bars;
};

}
