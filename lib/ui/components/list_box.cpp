module;
#include <visage_ui/frame.h>
module list_box;

import colors;
import fonts;

namespace ui::components {

ListBox::ListBox(std::vector<std::string> items, const float topInset)
 :  m_items { std::move(items) },
    m_topInset { topInset },
    m_selectedItem { 0 },
    m_hoveredItem { std::nullopt },
    m_onSelection { nullptr } {}

auto ListBox::onSelection(std::function<void(std::size_t)> callback) -> void {
    m_onSelection = std::move(callback);
}

auto ListBox::draw(visage::Canvas& canvas) -> void {
    canvas.setColor(colors::DarkBackgroundColor);
    canvas.fill(0, 0, width(), height());

    const visage::Font font { ROW_H * 0.45f, fonts::jetbrainsMonoRegular };
    for (std::size_t i { 0 }; i < m_items.size(); ++i) {
        const float rowY { m_topInset + PAD + (static_cast<float>(i) * ROW_PITCH) };
        const bool isSelected { i == m_selectedItem };

        if (isSelected || i == m_hoveredItem) {
            canvas.setColor(isSelected ? colors::DropDownSelection : colors::ComponentBackgroundHover);
            canvas.roundedRectangle(PAD, rowY, width() - (PAD * 2.f), ROW_H, RADIUS);
        }

        canvas.setColor(isSelected ? colors::ComponentTextPrimary : colors::ComponentTextSecondary);
        canvas.text(visage::String(m_items[i].c_str()), font, visage::Font::kLeft,
                    PAD + TEXT_PAD_X, rowY, width() - ((PAD + TEXT_PAD_X) * 2.f), ROW_H);
    }
}

auto ListBox::mouseMove(const visage::MouseEvent& e) -> void {
    const auto item { itemAt(e.position) };
    setCursorStyle(item.has_value() ? visage::MouseCursor::Pointing : visage::MouseCursor::Arrow);

    if (item != m_hoveredItem) {
        m_hoveredItem = item;
        redraw();
    }
}

auto ListBox::mouseExit(const visage::MouseEvent&) -> void {
    setCursorStyle(visage::MouseCursor::Arrow);
    m_hoveredItem = std::nullopt;
    redraw();
}

auto ListBox::mouseDown(const visage::MouseEvent& e) -> void {
    const auto item { itemAt(e.position) };
    if (not item.has_value() or item.value() == m_selectedItem)
        return;

    m_selectedItem = item.value();
    redraw();

    if (m_onSelection)
        m_onSelection(m_selectedItem);
}

auto ListBox::itemAt(const visage::Point position) const -> std::optional<std::size_t> {
    const float rowsY { position.y - m_topInset - PAD };

    if (position.x < PAD || position.x >= width() - PAD || rowsY < 0.f)
        return std::nullopt;

    const auto item { static_cast<std::size_t>(rowsY / ROW_PITCH) };

    // The gap under a row belongs to no item
    if (item >= m_items.size() || rowsY - (static_cast<float>(item) * ROW_PITCH) >= ROW_H)
        return std::nullopt;

    return item;
}

}
