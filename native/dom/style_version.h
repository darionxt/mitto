// A number that changes each time that something may change the style of an
// element that DomTreeVersion() does not count: what a pseudo-class tells of a
// form control, a dialog or a popover, a text's data, a document's style
// sheets, or its mode.
//
// A Page runs one thread, so one number serves every document.

#ifndef MITTO_DOM_STYLE_VERSION_H_
#define MITTO_DOM_STYLE_VERSION_H_

#include <stdint.h>

namespace mitto {

uint64_t StyleVersion();
void IncrementStyleVersion();

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_VERSION_H_
