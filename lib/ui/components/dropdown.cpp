module;
#include <visage_ui/frame.h>
module dropdown;

import colors;
import fonts;

namespace ui::components {

auto fitStart(const std::string& text, const visage::Font& font, const float maxWidth) -> std::string {
    const std::u32string full { visage::String { text }.toUtf32() };
    float width { font.stringWidth(full) };
    if (width <= maxWidth)
        return text;

    // Widths add up: each character cut from the start takes its own width off
    constexpr std::u32string_view DOTS { U"..." };
    const float dotsWidth { font.stringWidth(DOTS.data(), static_cast<int>(DOTS.size())) };
    std::size_t start { 0 };
    while (start < full.size() and dotsWidth + width > maxWidth) {
        width -= font.stringWidth(&full[start], 1);
        ++start;
    }

    const std::u32string cut { std::u32string { DOTS } + full.substr(start) };
    return visage::String { cut.c_str() }.toUtf8();
}

DropdownPopup::DropdownPopup(DropdownButton* owner, const float listX, const float listY, const float listW, const float maxListH,
        std::vector<MenuItem> items, const unsigned int selectedId)
 :  m_owner { owner},
    m_listX { listX },
    m_listY { listY },
    m_listW { listW } ,
    m_items { std::move(items) },
    m_selectedId { selectedId },
    m_visibleRows { 0 },
    m_firstRow { 0 },
    m_hoveredItem { std::nullopt },
    m_wheelTurns { 0.f } {

    // At least a row, even when the dropdown is at the bottom of the window, but none without items
    const auto fittingRows { std::max(static_cast<std::size_t>(std::max(maxListH, 0.f) / LIST_ROW_HEIGHT), std::size_t { 1 }) };
    m_visibleRows = std::min(fittingRows, m_items.size());

    // The list opens on the selected item: at its top, unless it is in the first rows
    if (const auto selected { std::ranges::find(m_items, m_selectedId, &MenuItem::id) }; selected != m_items.end()) {
        const auto selectedPosition { static_cast<std::size_t>(selected - m_items.begin()) };
        if (selectedPosition >= m_visibleRows)
            m_firstRow = std::min(selectedPosition, m_items.size() - m_visibleRows);
    }
}

auto DropdownPopup::draw(visage::Canvas& canvas) -> void {
    const float listH { listHeight() };

    canvas.setColor(colors::ComponentBackground);
    canvas.roundedRectangle(m_listX, m_listY, m_listW, listH, RADIUS);

    const visage::Font font(LIST_ROW_HEIGHT * 0.45f, fonts::jetbrainsMonoRegular, dpiScale());
    // The rows' text ends on a whole pixel, so that its letters are sharp
    const float textW { (std::round((m_listX + m_listW - PAD_X) * dpiScale()) / dpiScale()) - m_listX - PAD_X };
    for (auto i { m_firstRow }; i < m_firstRow + m_visibleRows; ++i) {
        const float rowY { m_listY + (static_cast<float>(i - m_firstRow) * LIST_ROW_HEIGHT) };
        const bool isSelected { m_items[i].id == m_selectedId };

        if (isSelected || i == m_hoveredItem) {
            canvas.setColor(isSelected ? colors::DropDownSelection : colors::ComponentBackgroundHover);
            canvas.fill(m_listX + BORDER_W, rowY + 1.f, m_listW - (BORDER_W * 2.f), LIST_ROW_HEIGHT - 1.f);
        }

        canvas.setColor(isSelected ? colors::ComponentTextPrimary : colors::ComponentTextSecondary);
        // Right-aligned, and cut at its start when too long
        canvas.text(visage::String { fitStart(m_items[i].label, font, textW) }, font, visage::Font::kRight,
                    m_listX + PAD_X, rowY, textW, LIST_ROW_HEIGHT);
    }

    // The thumb tells where the rows shown are, in a list longer than them
    if (m_items.size() > m_visibleRows) {
        const float trackH { listH - (THUMB_INSET * 2.f) };
        const float thumbH { std::max(trackH * static_cast<float>(m_visibleRows) / static_cast<float>(m_items.size()), THUMB_MIN_H) };
        const float thumbY { m_listY + THUMB_INSET +
            ((trackH - thumbH) * static_cast<float>(m_firstRow) / static_cast<float>(m_items.size() - m_visibleRows)) };

        canvas.setColor(colors::ComponentTextSecondary);
        canvas.roundedRectangle(m_listX + m_listW - THUMB_INSET - THUMB_W, thumbY, THUMB_W, thumbH, THUMB_W * 0.5f);
    }

    canvas.setColor(colors::DropDownBorderOpen);
    canvas.roundedRectangleBorder(m_listX, m_listY, m_listW, listH, RADIUS, BORDER_W);
}

auto DropdownPopup::mouseDown(const visage::MouseEvent& e) -> void {
    if (itemAt(e.position).has_value())
        return;

    m_owner->closePopup();
}

auto DropdownPopup::mouseMove(const visage::MouseEvent& e) -> void {
    const auto item { itemAt(e.position) };
    setCursorStyle(item.has_value() ? visage::MouseCursor::Pointing : visage::MouseCursor::Arrow);

    if (item != m_hoveredItem) {
        m_hoveredItem = item;
        redraw();
    }
}

auto DropdownPopup::mouseExit(const visage::MouseEvent&) -> void {
    setCursorStyle(visage::MouseCursor::Arrow);
    m_hoveredItem = std::nullopt;
    redraw();
}

auto DropdownPopup::mouseUp(const visage::MouseEvent& e) -> void {
    if (const auto item { itemAt(e.position) }; item.has_value())
        m_owner->popupSelected(m_items[item.value()].id, m_items[item.value()].label);
}

auto DropdownPopup::mouseWheel(const visage::MouseEvent& e) -> bool {
    if (m_items.size() <= m_visibleRows)
        return true;

    m_wheelTurns += e.wheel_delta_y;
    const auto rows { static_cast<int>(m_wheelTurns) };
    if (rows == 0)
        return true;

    m_wheelTurns -= static_cast<float>(rows);

    // Turned away from the user, the wheel scrolls up
    const auto lastFirstRow { static_cast<int>(m_items.size() - m_visibleRows) };
    m_firstRow = static_cast<std::size_t>(std::clamp(static_cast<int>(m_firstRow) - rows, 0, lastFirstRow));
    m_hoveredItem = itemAt(e.position);
    redraw();
    return true;
}

auto DropdownPopup::listHeight() const -> float {
    return static_cast<float>(m_visibleRows) * LIST_ROW_HEIGHT;
}

auto DropdownPopup::itemAt(const visage::Point position) const -> std::optional<std::size_t> {
    if (position.x < m_listX || position.x >= m_listX + m_listW || position.y < m_listY || position.y >= m_listY + listHeight())
        return std::nullopt;

    return m_firstRow + static_cast<std::size_t>((position.y - m_listY) / LIST_ROW_HEIGHT);
}

DropdownButton::DropdownButton(std::string_view text)
 :  m_text { text },
    m_defaultText { text },
    m_onSelection { nullptr },
    m_onMenuOpen { nullptr },
    m_items { std::vector<MenuItem>{} },
    m_selectedId { std::numeric_limits<unsigned int>::max() },
    m_menuOpen { false },
    m_hovered { false },
    m_enabled { true },
    m_popup { nullptr } {}

auto DropdownButton::text(std::string_view text) -> void {
    m_text = text;
    redraw();
}

auto DropdownButton::items(std::vector<MenuItem>&& items) -> void {
    m_items = std::move(items);
    redraw();
}

auto DropdownButton::selectedId(const unsigned int id) -> void {
    m_selectedId = id;
    redraw();
}

auto  DropdownButton::enabled(const bool shouldEnable) -> void {
    m_enabled = shouldEnable;

    if (!m_enabled) {
        if (m_menuOpen) closePopup();
        m_hovered = false;
    }

    redraw();
}

auto DropdownButton::onSelection(std::function<bool(unsigned int, std::string_view)> onSelection) -> void {
    m_onSelection = std::move(onSelection);
}

auto DropdownButton::onMenuOpen(std::function<std::vector<MenuItem>()> onMenuOpen) -> void {
    m_onMenuOpen = std::move(onMenuOpen);
}

auto DropdownButton::popupSelected(const unsigned int id, std::string_view label) -> void {
    // Copied before the callback runs: the label points into the popup's items, which resetting this dropdown destroys
    const std::string selectedLabel { label };

    closePopup();

    if (m_onSelection and not m_onSelection(id, selectedLabel))
        return;

    m_selectedId = id;
    m_text = selectedLabel;
    redraw();
}

auto DropdownButton::closePopup() -> void {
    if (!m_popup)
        return;

    m_popup->setVisible(false);
    m_menuOpen = false;

    redraw();
}

auto DropdownButton::reset() -> void {
    m_items.clear();
    m_text = m_defaultText;
    m_selectedId = std::numeric_limits<unsigned int>::max();

    if (m_popup) {
        if (auto* top { topParentFrame() }) {
            top->removeChild(m_popup);
        }

        m_popup = nullptr;
    }

    m_menuOpen = false;
    redraw();
}

auto DropdownButton::draw(visage::Canvas& canvas) -> void {
    using namespace visage::dimension;

    const float w { width() };
    const float h { height() };

    canvas.setColor(m_enabled ? (m_hovered ? colors::ComponentBackgroundHover : colors::ComponentBackground) : colors::ComponentBackgroundDisabled);
    // The whole frame in pixels: its width() and height() can end between two, where the outline would be blurred or cut
    canvas.roundedRectangle(0, 0, 100_vw, 100_vh, 4.f);

    canvas.setColor(m_enabled ? (m_menuOpen ? colors::DropDownBorderOpen : colors::ComponentBorder) : colors::ComponentBorderDisabled);
    canvas.roundedRectangleBorder(0, 0, 100_vw, 100_vh, 4.f, 1.f);

    canvas.setColor(m_enabled ? colors::ComponentTextPrimary : colors::ComponentDisabledText);

    // Right-aligned to a whole pixel, left of the arrow, and cut at its start when too long
    const visage::Font font { h * 0.45f, fonts::jetbrainsMonoRegular, dpiScale() };
    const float textW { (std::round((w - h) * dpiScale()) / dpiScale()) - 8.f };
    canvas.text(visage::String { fitStart(m_text, font, textW) }, font, visage::Font::kRight, 8.f, 0.f, textW, h);

    const float cx { w - (h * 0.5f) };
    const float cy { h * 0.5f };
    constexpr float aw { 8.f };
    constexpr float ah { 4.f };

    canvas.setColor(m_enabled ? (m_hovered ? colors::ComponentTextPrimary : colors::ComponentTextSecondary) : colors::DropDownDisabledChevron);

    if (m_menuOpen) {
        canvas.segment(cx - aw/2, cy + ah/2, cx, cy - ah/2, 1.5f, false);
        canvas.segment(cx, cy - ah/2, cx + aw/2, cy + ah/2, 1.5f, false);
    } else {
        canvas.segment(cx - aw/2, cy - ah/2, cx, cy + ah/2, 1.5f, false);
        canvas.segment(cx, cy + ah/2, cx + aw/2, cy - ah/2, 1.5f, false);
    }
}

auto DropdownButton::mouseEnter(const visage::MouseEvent&) -> void {
    if (m_enabled) {
        m_hovered = true;
        setCursorStyle(visage::MouseCursor::Pointing);
        redraw();
    }
}

auto DropdownButton::mouseExit (const visage::MouseEvent&) -> void {
    if (m_enabled) {
        setCursorStyle(visage::MouseCursor::Arrow);
    }

    m_hovered = false;
    redraw();
}

auto DropdownButton::mouseDown(const visage::MouseEvent&) -> void {
    if (!m_enabled)
        return;

    if (m_menuOpen) {
        closePopup();
        return;
    }

    if (m_popup) {
        if (auto* top = topParentFrame()) top->removeChild(m_popup);
        m_popup = nullptr;
    }

    m_menuOpen = true;

    if (m_onMenuOpen) {
        items(m_onMenuOpen());
    }

    auto* top { topParentFrame() };
    const visage::Bounds b { top->relativeBounds(this) };
    // On a whole pixel: between two, the rows' text would be blurred and lose its bottom
    const float listY { std::round((b.y() + b.height()) * dpiScale()) / dpiScale() };

    auto popup { std::make_unique<DropdownPopup>(this, b.x(), listY, b.width(), top->height() - listY - LIST_MARGIN, m_items, m_selectedId) };
    m_popup = popup.get();
    top->addChild(std::move(popup));

    m_popup->setOnTop(true);
    m_popup->setBounds(top->bounds());

    // Popup needs to be created otherwise button will always be selected
    if (m_items.empty()) {
        closePopup();
        return;
    }

    redraw();
}

}