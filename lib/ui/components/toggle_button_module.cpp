module;
#include <visage_ui/frame.h>
export module toggle_button;

import std;
import button;

namespace ui::components {

export class ToggleButton : public Button {
public:
    ToggleButton(std::string_view offText, std::string_view onText);

    auto toggleState(bool shouldBeOn, bool triggerCallback = true) -> void;

    // The callback returns whether the toggle succeeded: when it returns false, the button keeps its state
    auto onToggle(std::function<bool(bool)> callback) -> void;

private:
    std::string m_offText;
    std::string m_onText;
    bool m_isOn;

    std::function<bool(bool)> m_onToggle;
};

}