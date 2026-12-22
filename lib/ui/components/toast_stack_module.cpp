module;
#include <visage_ui/frame.h>
export module toast_stack;

import std;

import toast_popup;

namespace ui::components {

// The messages a window shows in its bottom right corner, the newest lowest, each until it times out or is clicked
export class ToastStack final {
public:
    // In the bottom right corner of parent, margin from its edges, above roomBelow kept free for its controls
    ToastStack(visage::Frame& parent, float margin, float roomBelow);

    auto post(std::string_view message) -> void;
    // Places the messages again, once parent resized
    auto layout() const -> void;

private:
    visage::Frame& m_parent;
    float m_margin;
    float m_roomBelow;
    std::vector<std::unique_ptr<ToastPopup>> m_toasts;
    // The message dismissed last, which its own callback dismissed: deleted with the next one
    std::vector<std::unique_ptr<ToastPopup>> m_toastToBeDeleted;
};

}
