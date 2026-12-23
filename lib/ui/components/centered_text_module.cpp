module;
#include <visage_ui/frame.h>
export module centered_text;

import std;

namespace ui::components {

// Draws text in the middle of frame, but from a whole pixel: centered by Visage, it can start between two, which blurs the
// letters and cuts off their right edge
export auto drawCenteredText(visage::Canvas& canvas, const visage::Frame& frame, const std::string& text, float fontSize) -> void;

}
