module;
#include <visage_ui/frame.h>
module toggle_button;

import colors;
import centered_text;

namespace ui::components {

ToggleButton::ToggleButton(std::string_view offText, std::string_view onText)
 :  m_offText(offText),
    m_onText(onText),
    m_isOn { false },
    m_isHovered { false },
    m_isPressed { false },
    m_isEnabled { true },
    m_onToggle { nullptr } {}

auto ToggleButton::toggleState(const bool shouldBeOn, const bool triggerCallback) -> void {
    if (m_isOn == shouldBeOn) return;

    if (triggerCallback && m_onToggle) {
        if (const bool success = m_onToggle(shouldBeOn); !success) {
            return;
        }
    }

    m_isOn = shouldBeOn;
    redraw();
}

auto ToggleButton::enabled(const bool shouldEnable) -> void {
    m_isEnabled = shouldEnable;
    if (!m_isEnabled) {
        m_isHovered = false;
        m_isPressed = false;
        setCursorStyle(visage::MouseCursor::Arrow);
    }

    redraw();
}

auto ToggleButton::onToggle(std::function<bool(bool)> callback) -> void {
    m_onToggle = std::move(callback);
}

auto ToggleButton::draw(visage::Canvas& canvas) -> void {
    using namespace visage::dimension;

    const float h { height() };

    if (!m_isEnabled) {
        canvas.setColor(colors::ComponentBackgroundDisabled);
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
        canvas.setColor(m_isOn ? colors::DropDownBorderOpen : colors::ComponentBorder);
    }

    canvas.roundedRectangleBorder(0, 0, 100_vw, 100_vh, 4.f, 1.f);

    const std::string& label = m_isOn ? m_onText : m_offText;

    if (!m_isEnabled) {
        canvas.setColor(colors::ComponentDisabledText);
    } else {
        canvas.setColor(colors::ComponentTextPrimary);
    }

    drawCenteredText(canvas, *this, label, h * 0.45f);
}

auto ToggleButton::mouseDown(const visage::MouseEvent&) -> void {
    m_isPressed = m_isEnabled;
}

auto ToggleButton::mouseUp(const visage::MouseEvent& e) -> void {
    if (m_isPressed) {
        m_isPressed = false;
        // Not when released outside the button, nor when the window loses the focus with the mouse still down
        if (!e.isCancelled() && localBounds().contains(e.position)) {
            toggleState(!m_isOn);
        }
    }
}

auto ToggleButton::mouseEnter(const visage::MouseEvent&) -> void {
    if (m_isEnabled) {
        m_isHovered = true;
        setCursorStyle(visage::MouseCursor::Pointing);
        redraw();
    }
}

auto ToggleButton::mouseExit(const visage::MouseEvent&) -> void {
    m_isHovered = false;
    m_isPressed = false;
    setCursorStyle(visage::MouseCursor::Arrow);
    redraw();
}

}