module;
#include <visage_ui/frame.h>
export module list_box;

import std;

namespace ui::components {

// A list of items with one selected: the first, until a click selects another
export class ListBox : public visage::Frame {
public:
    // Its rows start topInset below its top, e.g. under a window's own buttons drawn over it
    ListBox(std::vector<std::string> items, float topInset);

    // Called with the position of the item a click selected
    auto onSelection(std::function<void(std::size_t)> callback) -> void;

    auto draw(visage::Canvas& canvas) -> void override;
    auto mouseMove(const visage::MouseEvent& e) -> void override;
    auto mouseExit(const visage::MouseEvent& e) -> void override;
    auto mouseDown(const visage::MouseEvent& e) -> void override;

private:
    // The position of the item under position, none outside the items
    [[nodiscard]] auto itemAt(visage::Point position) const -> std::optional<std::size_t>;

    static constexpr auto ROW_H { 36.f };
    // Between rows, so that a hovered row and the selected one stay apart
    static constexpr auto ROW_GAP { 4.f };
    static constexpr auto ROW_PITCH { ROW_H + ROW_GAP };
    static constexpr auto PAD { 8.f };
    static constexpr auto TEXT_PAD_X { 12.f };
    static constexpr auto RADIUS { 4.f };

    std::vector<std::string> m_items;
    float m_topInset;
    std::size_t m_selectedItem;
    std::optional<std::size_t> m_hoveredItem;
    std::function<void(std::size_t)> m_onSelection;
};

}
