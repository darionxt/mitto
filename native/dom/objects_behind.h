// The objects that the bindings make of an interface without a C++ class whose
// nearest ancestor with a class is EventTarget, Event or UIEvent: one of that
// class whose wrapper is of the interface, so that the ancestor's members work
// on it, such as addEventListener() on a FileReader or `view` on a TouchEvent.
// Their own members stay Known Gaps (docs/runtime.md, "What a Known Gap does").

#ifndef MITTO_DOM_OBJECTS_BEHIND_H_
#define MITTO_DOM_OBJECTS_BEHIND_H_

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/wrapper_type_info.h"

namespace mitto {

class Event;

// What PerIsolateData::SetObjectHooks() takes for the DOM's classes.
bindings::PerIsolateData::ObjectHooks ObjectsBehindHooks();

// An event whose wrapper is of `info`, an interface without a class that
// inherits from Event, with an empty type and nothing given, as createEvent()
// makes a TouchEvent.
Event* CreateEventOfInterface(const bindings::WrapperTypeInfo& info);

}  // namespace mitto

#endif  // MITTO_DOM_OBJECTS_BEHIND_H_
