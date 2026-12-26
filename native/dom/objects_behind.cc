#include "mitto/dom/objects_behind.h"

#include <string>
#include <tuple>

#include "base/memory/raw_ptr.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_ui_event.h"
#include "mitto/bindings/wrapper_type_info.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/ui_event.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace {

class EventTargetOfInterface final : public EventTarget {
 public:
  explicit EventTargetOfInterface(const bindings::WrapperTypeInfo& info)
      : info_(&info) {}

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override {
    return info_;
  }

 private:
  const raw_ptr<const bindings::WrapperTypeInfo> info_;
};

class EventOfInterface final : public Event {
 public:
  EventOfInterface(const bindings::WrapperTypeInfo& info,
                   const std::u16string& type,
                   const bindings::EventInit& init)
      : Event(type, init), info_(&info) {}

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override {
    return info_;
  }

 private:
  const raw_ptr<const bindings::WrapperTypeInfo> info_;
};

class UIEventOfInterface final : public UIEvent {
 public:
  UIEventOfInterface(const bindings::WrapperTypeInfo& info,
                     const std::u16string& type,
                     const bindings::UIEventInit& init)
      : UIEvent(type, init), info_(&info) {}

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override {
    return info_;
  }

 private:
  const raw_ptr<const bindings::WrapperTypeInfo> info_;
};

bool InheritsFromUIEvent(const bindings::WrapperTypeInfo& info) {
  for (const bindings::WrapperTypeInfo* type = &info; type;
       type = type->parent) {
    if (type == &bindings::V8UIEvent::kWrapperTypeInfo) {
      return true;
    }
  }
  return false;
}

// The members of `init` that the class behind the object takes. An empty one
// leaves each at its default. It is an object of the bindings' own whose
// members are converted already, so that reading them runs no code of the page
// and throws nothing.
template <typename Init>
Init TakeInit(v8::Local<v8::Object> init) {
  Init taken;
  if (!init.IsEmpty()) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    bindings::ExceptionState exception_state(isolate);
    std::ignore = bindings::FromV8(isolate, init, exception_state, &taken);
  }
  return taken;
}

bindings::ScriptWrappable* CreateEventTarget(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeGarbageCollected<EventTargetOfInterface>(info);
}

bindings::ScriptWrappable* CreateEvent(const bindings::WrapperTypeInfo& info,
                                       const std::u16string& type,
                                       v8::Local<v8::Object> init) {
  if (InheritsFromUIEvent(info)) {
    return bindings::MakeGarbageCollected<UIEventOfInterface>(
        info, type, TakeInit<bindings::UIEventInit>(init));
  }
  return bindings::MakeGarbageCollected<EventOfInterface>(
      info, type, TakeInit<bindings::EventInit>(init));
}

}  // namespace

bindings::PerIsolateData::ObjectHooks ObjectsBehindHooks() {
  return {&CreateEventTarget, &CreateEvent};
}

Event* CreateEventOfInterface(const bindings::WrapperTypeInfo& info) {
  if (InheritsFromUIEvent(info)) {
    return bindings::MakeGarbageCollected<UIEventOfInterface>(
        info, u"", bindings::UIEventInit());
  }
  return bindings::MakeGarbageCollected<EventOfInterface>(
      info, u"", bindings::EventInit());
}

}  // namespace mitto
