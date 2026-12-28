module;
#include <visage_ui/frame.h>
module button;

import centered_text;

namespace ui::components {

Button::Button(std::string_view text)
 :  m_text { text },
    m_isHighlighted { false },
    m_isHovered { false },
    m_isPressed { false },
    m_isEnabled { true },
    m_onClick { nullptr } {}

auto Button::enabled(const bool shouldEnable) -> void {
    m_isEnabled = shouldEnable;

    if (!m_isEnabled) {
        m_isHovered = false;
        m_isPressed = false;
        setCursorStyle(visage::MouseCursor::Arrow);
    }

    redraw();
}

auto Button::onClick(std::function<void()> callback) -> void {
    m_onClick = std::move(callback);
}

auto Button::draw(visage::Canvas& canvas) -> void {
    using namespace visage::dimension;

    const float h { height() };

    if (!m_isEnabled) {
        canvas.setColor(colors::ComponentBackgroundDisabled);
    } else if (m_isPressed) {
        canvas.setColor(colors::DropDownBorderOpen);
    } else if (m_isHovered) {
        canvas.setColor(colors::ComponentBackgroundHover);
    } else {
        canvas.setColor(colors::ComponentBackground);
    }

    // The whole frame in pixels: its width() and height() can end between two, where the outline would be blurred or cut
    canvas.roundedRectangle(0, 0, 100_vw, 100_vh, 4.f);

    if (!m_isEnabled) {
        canvas.setColor(colors::ComponentBorderDisabled);
    } else {
        canvas.setColor(m_isPressed || m_isHighlighted ? colors::DropDownBorderOpen : colors::ComponentBorder);
    }

    canvas.roundedRectangleBorder(0, 0, 100_vw, 100_vh, 4.f, 1.f);

    if (!m_isEnabled) {
        canvas.setColor(colors::ComponentDisabledText);
    } else {
        canvas.setColor(colors::ComponentTextPrimary);
    }

    drawCenteredText(canvas, *this, m_text, h * 0.45f);
}

auto Button::mouseDown(const visage::MouseEvent&) -> void {
    if (m_isEnabled) {
        m_isPressed = true;
        redraw();
    }
}

auto Button::mouseUp(const visage::MouseEvent& e) -> void {
    if (m_isEnabled && m_isPressed) {
        m_isPressed = false;
        // Not when released outside the button, nor when the window loses the focus with the mouse still down
        if (m_onClick && !e.isCancelled() && localBounds().contains(e.position)) {
            m_onClick();
        }

        redraw();
    }
}

auto Button::mouseEnter(const visage::MouseEvent&) -> void {
    if (m_isEnabled) {
        m_isHovered = true;
        setCursorStyle(visage::MouseCursor::Pointing);
        redraw();
    }
}

auto Button::mouseExit(const visage::MouseEvent&) -> void {
    reset();
}

auto Button::reset() -> void {
    if (m_isHovered || m_isPressed) {
        m_isHovered = false;
        m_isPressed = false;
        setCursorStyle(visage::MouseCursor::Arrow);
        redraw();
    }
}

auto Button::appearance(std::string_view text, const bool isHighlighted) -> void {
    m_text = text;
    m_isHighlighted = isHighlighted;
    redraw();
}

}