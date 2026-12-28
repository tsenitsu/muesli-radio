module;
#include <visage_ui/frame.h>
export module button;

import std;
import colors;

namespace ui::components {

export class Button : public visage::Frame {
public:
    explicit Button(std::string_view text);

    auto enabled(bool shouldEnable) -> void;
    auto onClick(std::function<void()> callback) -> void;
    // Back to its idle look, neither hovered nor pressed: for a window that closes under the mouse, which some platforms do
    // without telling the button that the mouse left
    auto reset() -> void;

    auto draw(visage::Canvas& canvas) -> void override;
    auto mouseDown(const visage::MouseEvent& e) -> void override;
    auto mouseUp(const visage::MouseEvent& e) -> void override;
    auto mouseEnter(const visage::MouseEvent& e) -> void override;
    auto mouseExit(const visage::MouseEvent& e) -> void override;

protected:
    // Highlighted, its border is blue
    auto appearance(std::string_view text, bool isHighlighted) -> void;

private:
    std::string m_text;
    bool m_isHighlighted;
    bool m_isHovered;
    bool m_isPressed;
    bool m_isEnabled;
    std::function<void()> m_onClick;
};

}