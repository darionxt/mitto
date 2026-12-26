// A number that changes each time that something other than an element, which
// style_invalidation.h hears of, may change any style: a document's style
// sheets, its language, its target or its mode.
//
// A Page runs one thread, so one number serves every document.

#ifndef MITTO_DOM_STYLE_VERSION_H_
#define MITTO_DOM_STYLE_VERSION_H_

#include <stdint.h>

#include "base/functional/callback_forward.h"

namespace mitto {

uint64_t StyleVersion();
void IncrementStyleVersion();

// Runs `callback` once, at the next change that this number,
// DomTreeVersion() or a document's FlatTreeVersion() counts. The change may be
// half done then, so the callback only asks for something later.
void RunAtNextStyleChange(base::OnceClosure callback);
// What IncrementDomTreeVersion() and Document::IncFlatTreeVersion() run for
// it.
void RunStyleChangeCallbacks();
// How many such changes there were.
uint64_t StyleChangeCount();

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_VERSION_H_
