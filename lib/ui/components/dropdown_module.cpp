module;
#include <visage_ui/frame.h>
export module dropdown;

import std;

namespace ui::components {

export struct MenuItem {
    unsigned int id;
    std::string label;
};

// The height of a row of the list a dropdown opens
export constexpr float LIST_ROW_HEIGHT { 32.f };

// The items of a menu of count values, made by makeItem from a value's position, which is the item's id
export [[nodiscard]] auto makeMenuItems(const std::size_t count, const auto& makeItem) -> std::vector<MenuItem> {
    return std::views::iota(0u, static_cast<unsigned int>(count)) | std::views::transform(makeItem) | std::ranges::to<std::vector>();
}

// text, cut at its start until it fits maxWidth: a long name or path keeps its end
export [[nodiscard]] auto fitStart(const std::string& text, const visage::Font& font, float maxWidth) -> std::string;

export class DropdownButton;

// The list a dropdown opens, over its window: it shows the rows that fit below the dropdown, and the wheel scrolls through
// the others
class DropdownPopup : public visage::Frame {
public:
    DropdownPopup(DropdownButton* owner, float listX, float listY, float listW, float maxListH,
                  std::vector<MenuItem> items, unsigned int selectedId);

    auto draw(visage::Canvas& canvas) -> void override;
    auto mouseDown(const visage::MouseEvent& e) -> void override;
    auto mouseMove(const visage::MouseEvent& e) -> void override;
    auto mouseExit(const visage::MouseEvent&) -> void override;
    auto mouseUp(const visage::MouseEvent& e) -> void override;
    auto mouseWheel(const visage::MouseEvent& e) -> bool override;

private:
    [[nodiscard]] auto listHeight() const -> float;
    // The position of the item under position, none outside the list
    [[nodiscard]] auto itemAt(visage::Point position) const -> std::optional<std::size_t>;

    static constexpr auto PAD_X { 12.f };
    static constexpr auto RADIUS { 4.f };
    static constexpr auto BORDER_W { 1.f };
    static constexpr auto THUMB_W { 4.f };
    static constexpr auto THUMB_INSET { 3.f };
    static constexpr auto THUMB_MIN_H { 16.f };

    DropdownButton* m_owner;
    float m_listX;
    float m_listY;
    float m_listW;
    std::vector<MenuItem> m_items;
    unsigned int m_selectedId;
    std::size_t m_visibleRows;
    std::size_t m_firstRow;
    std::optional<std::size_t> m_hoveredItem;
    // The wheel's turns not scrolled yet: it scrolls a row per notch
    float m_wheelTurns;
};

class DropdownButton : public visage::Frame {
public:
    explicit DropdownButton(std::string_view text);

    auto text(std::string_view text) -> void;
    auto items(std::vector<MenuItem>&& items) -> void;
    auto selectedId(unsigned int id) -> void;
    auto enabled(bool shouldEnable) -> void;
    // Like ToggleButton's onToggle, onSelection can refuse a selection by returning false:
    // the popup closes and the dropdown keeps its current selection
    auto onSelection(std::function<bool(unsigned int, std::string_view)> onSelection) -> void;
    auto onMenuOpen(std::function<std::vector<MenuItem>()> onMenuOpen) -> void;

    auto popupSelected(unsigned int id, std::string_view label) -> void;
    auto closePopup() -> void;
    auto reset() -> void;

    auto draw(visage::Canvas& canvas) -> void override;
    auto mouseEnter(const visage::MouseEvent&) -> void override;
    auto mouseExit(const visage::MouseEvent&) -> void override;
    auto mouseDown(const visage::MouseEvent& e) -> void override;

private:
    // Between the list's last row and the bottom of the window
    static constexpr auto LIST_MARGIN { 10.f };

    std::string m_text;
    std::string m_defaultText;
    std::function<bool(unsigned int, std::string_view)> m_onSelection;
    std::function<std::vector<MenuItem>()> m_onMenuOpen;
    std::vector<MenuItem> m_items;
    unsigned int m_selectedId;
    bool m_menuOpen;
    bool m_hovered;
    bool m_enabled;
    DropdownPopup* m_popup;
};

}
