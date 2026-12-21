// What Blink's tests of where lines break measure their text with. Theirs is
// Ahem, each character of which is as wide as the font is high. The Windows
// fonts here have no such face, so Consolas stands in for it: all its
// characters are as wide as each other, 563 layout units at 16 pixels, and
// the places in its text are whole layout units, as Ahem's are.

#ifndef MITTO_TEST_LAYOUT_MONOSPACE_FOR_TEST_H_
#define MITTO_TEST_LAYOUT_MONOSPACE_FOR_TEST_H_

#include <string>
#include <string_view>

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/constraint_space.h"

namespace mitto {

class LayoutBlockFlow;

// The declarations that give a box that font.
inline constexpr std::u16string_view kMonospace =
    u"font-family: Consolas; font-size: 16px";

// The width of each character of that font, which Blink's tests write as the
// font's size, and `ch` as well.
inline constexpr float kCharWidth = 563.f / 64;

// `count` characters of that font, in pixels as a declaration writes them.
std::u16string Chars(float count);

// What Blink's RenderingTest::ConstraintSpaceForAvailableSize() gives: a space
// `inline_size` wide, with no end below.
ConstraintSpace ConstraintSpaceForAvailableSize(LayoutUnit inline_size);

// The width of the block's first fragment, once it is laid out.
LayoutUnit FragmentWidth(const LayoutBlockFlow& block);

}  // namespace mitto

#endif  // MITTO_TEST_LAYOUT_MONOSPACE_FOR_TEST_H_
