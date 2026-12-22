module;
#include <visage_ui/frame.h>
export module title_bar;

import std;
import colors;

namespace ui::components {

export class TitleBar : public visage::Frame {
public:
    // A window's own title bar takes the window's background color
    explicit TitleBar(std::string_view title, visage::theme::ColorId backgroundColor = colors::DarkBackgroundColor);

    auto draw(visage::Canvas& canvas) -> void override;

private:
    std::string m_title;
    visage::theme::ColorId m_backgroundColor;
};

}
