// The HTML Standard's CustomElementRegistry, the window's customElements,
// which document.customElementRegistry gives too: the object alone, with no
// custom elements. Its methods are Known Gaps.
//
// Upstream:
// third_party/blink/renderer/core/html/custom/custom_element_registry.cc

#ifndef MITTO_DOM_CUSTOM_ELEMENT_REGISTRY_H_
#define MITTO_DOM_CUSTOM_ELEMENT_REGISTRY_H_

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class CustomElementRegistry final : public bindings::ScriptWrappable {
 public:
  // A window's registry, as Blink's global custom element registry.
  static CustomElementRegistry* Create();
  // The one a Known Gap gives, whose wrapper is of `info`, which new
  // CustomElementRegistry() makes: a scoped registry, of no window.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  explicit CustomElementRegistry(bool is_global);
  ~CustomElementRegistry() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Whether it is a window's, as Blink's IsGlobalRegistry().
  bool IsGlobalRegistry() const { return is_global_; }

  // The members of the interface.

 private:
  const bool is_global_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CUSTOM_ELEMENT_REGISTRY_H_
