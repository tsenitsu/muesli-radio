module;
#include <visage_ui/frame.h>
module title_bar;

import colors;
import centered_text;

namespace ui::components {

TitleBar::TitleBar(std::string_view title)
 :  m_title { title } {
    setIgnoresMouseEvents(true, true);
}

auto TitleBar::draw(visage::Canvas& canvas) -> void {
    canvas.setColor(colors::BackgroundColor);
    canvas.rectangle(0, 0, width(), height());

    canvas.setColor(colors::TextColor);
    drawCenteredText(canvas, *this, m_title, height() / 2);
}

}