module;
#include <visage_ui/frame.h>
module toggle_button;

namespace ui::components {

ToggleButton::ToggleButton(std::string_view offText, std::string_view onText)
 :  Button { offText },
    m_offText(offText),
    m_onText(onText),
    m_isOn { false },
    m_onToggle { nullptr } {

    onClick([this] { toggleState(!m_isOn); });
}

auto ToggleButton::toggleState(const bool shouldBeOn, const bool triggerCallback) -> void {
    if (m_isOn == shouldBeOn) return;

    if (triggerCallback && m_onToggle) {
        if (const bool success = m_onToggle(shouldBeOn); !success) {
            return;
        }
    }

    m_isOn = shouldBeOn;
    appearance(m_isOn ? m_onText : m_offText, m_isOn);
}

auto ToggleButton::onToggle(std::function<bool(bool)> callback) -> void {
    m_onToggle = std::move(callback);
}

}