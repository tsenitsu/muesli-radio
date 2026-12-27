module;
#include <visage_ui/frame.h>
#include <visage_widgets/text_editor.h>
module channel_strip;

import colors;
import fonts;

namespace ui::components {

namespace {

// From the strip's edges, and between its parts
constexpr float PADDING { 4.f };
constexpr float INNER_W { ChannelStrip::WIDTH - (PADDING * 2.f) };
constexpr float LABEL_H { 20.f };
constexpr float ROW_H { 28.f };
// A list below its label
constexpr float ROUTING_H { LABEL_H + ROW_H };
constexpr float RADIUS { 4.f };
constexpr float BORDER_W { 1.f };
// Below both rows, also in an output, which has no list in the first: all the meters line up
constexpr float METER_Y { (2.f * ROUTING_H) + (PADDING * 2.f) };
constexpr float METER_X { 24.f };
// At this size a letter is 8 px wide at every display scale up to 200%, so a centered name starts on a whole pixel
constexpr float NAME_FONT_SIZE { 13.f };

}

ChannelStrip::ChannelStrip(const visage::theme::ColorId backgroundColor, std::string_view name, std::function<bool(std::string)> onNameChange)
 :  m_backgroundColor { backgroundColor },
    m_routingDropdowns {},
    m_meter {},
    m_name {} {

    m_name.setFont(visage::Font { NAME_FONT_SIZE, fonts::jetbrainsMonoRegular });
    // Room for 12 letters: a longer name scrolls
    m_name.setMargin(PADDING, 0.f);
    m_name.setBackgroundColorId(backgroundColor);
    m_name.setText(std::string { name });
    // A name left blank, or refused, goes back to the last one
    m_name.onFocusChange() += [this, lastName = std::string { name }, callback = std::move(onNameChange)](const bool isFocused, bool) mutable {
        if (isFocused)
            return;

        if (m_name.text().trim().isEmpty() or not callback(m_name.text().toUtf8()))
            m_name.setText(lastName);

        lastName = m_name.text().toUtf8();
    };
    // Enter confirms the name: the strip takes the focus
    m_name.onEnterKey() += [this] { requestKeyboardFocus(); };

    addChild(m_meter);
    addChild(m_name);
}

auto ChannelStrip::addRouting(const int row, std::string_view label, std::function<std::vector<MenuItem>()> onMenuOpen,
                              std::function<bool(unsigned int, std::string_view)> onSelection) -> void {
    const float y { static_cast<float>(row) * ROUTING_H };
    auto routingLabel { std::make_unique<Label>(label) };
    routingLabel->setBounds(PADDING, y, INNER_W, LABEL_H);
    addChild(std::move(routingLabel));

    const auto items { onMenuOpen() };
    auto& dropdown { m_routingDropdowns.emplace_back(std::make_unique<DropdownButton>(items.front().label)) };
    dropdown->setBounds(PADDING, y + LABEL_H, INNER_W, ROW_H);
    dropdown->selectedId(items.front().id);
    dropdown->onMenuOpen(std::move(onMenuOpen));
    dropdown->onSelection(std::move(onSelection));
    addChild(dropdown.get());
}

auto ChannelStrip::enabled(const bool shouldEnable) -> void {
    for (const auto& dropdown : m_routingDropdowns)
        dropdown->enabled(shouldEnable);

    m_name.setActive(shouldEnable);
    m_name.setIgnoresMouseEvents(not shouldEnable, true);
    m_name.deselect();
}

auto ChannelStrip::closeLists() const -> void {
    for (const auto& dropdown : m_routingDropdowns)
        dropdown->closePopup();
}

auto ChannelStrip::levels(const std::span<const float> peaks) -> void {
    m_meter.levels(peaks);
}

auto ChannelStrip::draw(visage::Canvas& canvas) -> void {
    using namespace visage::dimension;

    canvas.setColor(m_backgroundColor);
    // The whole frame in pixels: its height() can end between two, where the outline would be blurred or cut
    canvas.roundedRectangle(0.f, 0.f, 100_vw, 100_vh, RADIUS);
    // An output's background has the same color, so only an input shows it
    canvas.setColor(colors::DarkBackgroundColor);
    canvas.roundedRectangleBorder(0.f, 0.f, 100_vw, 100_vh, RADIUS, BORDER_W);
}

auto ChannelStrip::resized() -> void {
    const float nameY { height() - PADDING - ROW_H };
    m_meter.setBounds(METER_X, METER_Y, LevelMeter::WIDTH, nameY - PADDING - METER_Y);
    m_name.setBounds(PADDING, nameY, INNER_W, ROW_H);
}

}
