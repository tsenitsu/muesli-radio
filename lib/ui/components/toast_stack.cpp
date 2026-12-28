module;
#include <visage_ui/frame.h>
module toast_stack;

import fonts;

namespace ui::components {

namespace {

// Below a message's progress bar: as tall as the windows' buttons, which a message sits next to or above. A message sizes its
// text from it, as a button does from its height, so the text matches too
constexpr float TOAST_H { 36.f };
constexpr float TOAST_FRAME_H { TOAST_H + ToastPopup::BAR_H };
constexpr float GAP { 10.f };
constexpr int DURATION_MS { 5000 };

}

ToastStack::ToastStack(visage::Frame& parent, const float margin, const float roomBelow)
 :  m_parent { parent },
    m_margin { margin },
    m_roomBelow { roomBelow },
    m_toasts { std::vector<std::unique_ptr<ToastPopup>> {} },
    m_toastToBeDeleted { std::vector<std::unique_ptr<ToastPopup>> {} } {}

auto ToastStack::post(std::string_view message) -> void {
    constexpr float iconSpace { TOAST_H + 5.f };   // The square of the "×", then a gap
    constexpr float rightPadding { 20.f };

    const visage::Font messageFont(TOAST_H * 0.45f, fonts::jetbrainsMonoRegular, m_parent.dpiScale());
    const visage::String visMessage(std::string { message });
    const float textWidth = messageFont.stringWidth(visMessage.c_str(), static_cast<int>(visMessage.length()));

    const float calculatedW = std::clamp(iconSpace + textWidth + rightPadding, 150.f, 1800.f);

    auto toast { std::make_unique<ToastPopup>(message, calculatedW, DURATION_MS) };

    toast->onDismiss([this](ToastPopup* t) {
        const auto it { std::ranges::find_if(m_toasts, [t](const auto& p)  {
            return p.get() == t;
        }) };

        if (it != m_toasts.end()) {
            m_parent.removeChild(t);

            m_toastToBeDeleted.clear();
            m_toastToBeDeleted.push_back(std::move(*it));

            m_toasts.erase(it);
            layout();
        }
    });

    m_parent.addChild(toast.get());
    m_toasts.push_back(std::move(toast));

    layout();
}

auto ToastStack::layout() const -> void {
    float currentY { m_parent.height() - m_margin - m_roomBelow - TOAST_FRAME_H };

    for (auto it { m_toasts.rbegin() }; it != m_toasts.rend(); ++it) {
        // Within the window's margins, which cut a longer message at its end. The window has no width until it opens
        const float dynamicW { std::clamp(m_parent.width() - (m_margin * 2.f), 0.f, (*it)->fullWidth()) };
        const float x { m_parent.width() - dynamicW - m_margin };
        (*it)->setBounds(x, currentY, dynamicW, TOAST_FRAME_H);
        currentY -= (TOAST_FRAME_H + GAP);
    }
}

}
