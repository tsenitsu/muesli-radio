module;
#include <visage_ui/frame.h>
module toast_popup;

import colors;
import fonts;

namespace ui::components {
ToastPopup::ToastPopup(std::string_view message, const float fullWidth, int durationMs)
 :  m_message(message),
    m_fullWidth { fullWidth },
    m_startTime { std::chrono::steady_clock::now() },
    m_durationMs { durationMs },
    m_isHovered { false },
    m_onDismiss { nullptr },
    m_progress { 0.f } {
    startTimer(POLL_MS);
}

auto ToastPopup::fullWidth() const -> float {
    return m_fullWidth;
}

auto ToastPopup::onDismiss(std::function<void(ToastPopup*)> callback) -> void {
    m_onDismiss = std::move(callback);
}

auto ToastPopup::timerCallback() -> void {
    const auto elapsed { std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - m_startTime).count() };

    m_progress = std::min(1.0f, static_cast<float>(elapsed) / static_cast<float>(m_durationMs));

    if (elapsed >= m_durationMs) {
        stopTimer();
        dismiss();
    } else {
        redraw();

        if (auto* parentComponent = parent()) {
            parentComponent->redraw();
        }
    }
}

auto ToastPopup::draw(visage::Canvas& canvas) -> void {
    using namespace visage::dimension;

    const float w { width() };
    const float h { height() };
    // Below the progress bar: the glyph and the message are sized and centred in it, as a button's label is in the button
    const float bodyH { h - BAR_H };
    // The bar in whole pixels, as the text starts below it: text that starts between two pixels is blurred and loses its bottom
    const float barH { std::floor(BAR_H * dpiScale()) / dpiScale() };

    // 1. Draw Background & Border
    canvas.setColor(m_isHovered ? colors::ComponentBackgroundHover : colors::ComponentBackground);
    // The whole frame in pixels: its width() and height() can end between two, where the outline would be blurred or cut
    canvas.roundedRectangle(0, 0, 100_vw, 100_vh, 4.f);

    canvas.setColor(colors::ComponentBorder);
    canvas.roundedRectangleBorder(0, 0, 100_vw, 100_vh, 4.f, 1.f);

    // 2. Draw Progress Bar
    canvas.setColor(visage::Color(1.0f, 1.0f, 1.0f, 1.0f));
    const float barWidth { w * (1.0f - m_progress) };
    canvas.fill(0, 0, barWidth, barH);

    // 3. Draw the 'X' with the font, as the "×" glyph
    canvas.setColor(m_isHovered ? colors::ComponentTextPrimary : colors::ComponentTextSecondary);
    const visage::Font closeFont(bodyH * 0.50f, fonts::jetbrainsMonoRegular, dpiScale());

    // This centers the "×" multiplication glyph inside the square below the bar, starting on a whole pixel
    const visage::String closeGlyph("×");
    const float closeX { std::round((bodyH - closeFont.stringWidth(closeGlyph.toUtf32())) * 0.5f * dpiScale()) / dpiScale() };
    canvas.text(closeGlyph, closeFont, visage::Font::kLeft, closeX, barH, bodyH - closeX, bodyH);

    // 4. Draw Message Text
    canvas.setColor(colors::ComponentTextPrimary);
    const visage::Font font(bodyH * 0.45f, fonts::jetbrainsMonoRegular);
    canvas.text(visage::String(m_message.c_str()), font, visage::Font::kLeft, bodyH + 5.f, barH, w - bodyH - 10.f, bodyH);
}

auto ToastPopup::dismiss() -> void {
    if (m_onDismiss)
        m_onDismiss(this);
}

auto ToastPopup::mouseDown(const visage::MouseEvent&) -> void {
    setCursorStyle(visage::MouseCursor::Arrow);
    dismiss();
}

auto ToastPopup::mouseEnter(const visage::MouseEvent&) -> void {
    m_isHovered = true;
    setCursorStyle(visage::MouseCursor::Pointing);
    redraw();
}

auto ToastPopup::mouseExit(const visage::MouseEvent&) -> void {
    m_isHovered = false;
    setCursorStyle(visage::MouseCursor::Arrow);
    redraw();
}

}