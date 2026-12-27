module;
#include <visage_ui/frame.h>
#include <visage_widgets/text_editor.h>
export module channel_strip;

import std;
import dropdown;
import label;
import level_meter;

namespace ui::components {

// A channel of the mixer. From top to bottom: its routing, its meter and its name
export class ChannelStrip : public visage::Frame {
public:
    static constexpr float WIDTH { 112.f };

    // onNameChange returns whether the strip may take the name typed: if not, the last one comes back
    ChannelStrip(visage::theme::ColorId backgroundColor, std::string_view name, std::function<bool(std::string)> onNameChange);

    // A list that routes the channel, under its label, in one of the two rows above the meter: 0 or 1. It starts on its first item
    auto addRouting(int row, std::string_view label, std::function<std::vector<MenuItem>()> onMenuOpen,
                    std::function<bool(unsigned int, std::string_view)> onSelection) -> void;

    auto enabled(bool shouldEnable) -> void;
    auto closeLists() const -> void;
    // For the meter: see LevelMeter::levels()
    auto levels(std::span<const float> peaks) -> void;

    auto draw(visage::Canvas& canvas) -> void override;
    auto resized() -> void override;

private:
    visage::theme::ColorId m_backgroundColor;
    std::vector<std::unique_ptr<DropdownButton>> m_routingDropdowns;
    LevelMeter m_meter;
    visage::TextEditor m_name;
};

}
