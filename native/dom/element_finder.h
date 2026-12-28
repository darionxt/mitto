// Where a person sees an element of a page, and where they have to turn the
// wheel until they see it, for a caller's gesture that goes to it. No script
// of the page can tell that something has looked, but for the time it took.

#ifndef MITTO_DOM_ELEMENT_FINDER_H_
#define MITTO_DOM_ELEMENT_FINDER_H_

#include <optional>
#include <string>

#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/vector2d.h"

namespace mitto {

class Element;

// All in the pixels of the display, from the top left corner of the frame's
// viewport.
struct ElementPlace {
  // What shows of the element, or of the box that has to scroll to show it.
  gfx::Rect area;
  // How far that box has to scroll to the right and down, or nothing.
  gfx::Vector2d scroll;
  // A smooth scroll of a box around the element runs, so that all this is
  // about to change.
  bool is_scrolling = false;
};

// Where `element`, of a document that has a frame, is once its layout is up to
// date: what shows of the first of its boxes that is not empty, as WebDriver
// takes the first of its client rects. Nothing if it has none, if none is one
// that a person can bring into view, or if its `visibility` hides it.
//
// A box shows if half of it does, or half of what shows of the box that it
// scrolls in, along each axis. The boxes around it scroll from the outermost
// one on, each until the middle of the next one, or of the element, is as near
// to its own middle as it gets.
std::optional<ElementPlace> FindElementPlace(Element& element);

// What the mouse is over at `point` instead of `element` or something in it, as
// a person would name it, such as "<div id=\"veil\">", or nothing if it is over
// the element.
std::optional<std::u16string> FindCover(const Element& element,
                                        const gfx::Point& point);

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_FINDER_H_
