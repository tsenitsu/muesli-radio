module;
#include <visage_ui/frame.h>
module centered_text;

import fonts;

namespace ui::components {

auto drawCenteredText(visage::Canvas& canvas, const visage::Frame& frame, const std::string& text, const float fontSize) -> void {
    const float scale { frame.dpiScale() };
    const visage::Font font { fontSize, fonts::jetbrainsMonoRegular, scale };
    const visage::String string { text };
    const float x { std::round((frame.width() - font.stringWidth(string.toUtf32())) * 0.5f * scale) / scale };
    canvas.text(string, font, visage::Font::kLeft, x, 0.f, frame.width() - x, frame.height());
}

}
