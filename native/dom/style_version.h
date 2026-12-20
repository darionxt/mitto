// A number that changes each time that something other than an element, which
// style_invalidation.h hears of, may change any style: a document's style
// sheets, its language, its target or its mode.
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
