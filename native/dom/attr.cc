#include "mitto/dom/attr.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_attr.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/shadow_root.h"

namespace mitto {

// static
Attr* Attr::Create(Element& element, const QualifiedName& name) {
  return bindings::MakeGarbageCollected<Attr>(element, name);
}

// static
Attr* Attr::Create(Document& document,
                   const QualifiedName& name,
                   const std::u16string& value) {
  return bindings::MakeGarbageCollected<Attr>(document, name, value);
}

Attr::Attr(Element& element, const QualifiedName& name)
    : Node(&element.GetDocument()), element_(&element), name_(name) {}

Attr::Attr(Document& document,
           const QualifiedName& name,
           const std::u16string& value)
    : Node(&document), name_(name), standalone_value_(value) {}

const bindings::WrapperTypeInfo* Attr::GetWrapperTypeInfo() const {
  return &bindings::V8Attr::kWrapperTypeInfo;
}

void Attr::Trace(cppgc::Visitor* visitor) const {
  Node::Trace(visitor);
  visitor->Trace(element_);
  visitor->Trace(detached_scope_);
}

std::u16string Attr::Value() const {
  if (element_) {
    const std::u16string* value = element_->FindAttribute(name_);
    return value ? *value : std::u16string();
  }
  return standalone_value_;
}

void Attr::SetValue(const std::u16string& value,
                    bindings::ExceptionState& exception_state) {
  // Blink's Element::SetAttributeWithValidation(), with no trusted types to
  // check.
  if (element_) {
    element_->SetAttributeWithoutValidation(name_, value);
    return;
  }
  standalone_value_ = value;
}

uint16_t Attr::GetNodeType() const {
  return kAttributeNode;
}

std::u16string Attr::NodeName() const {
  return Name();
}

std::optional<std::u16string> Attr::NodeValue() const {
  return Value();
}

void Attr::SetNodeValue(const std::optional<std::u16string>& value,
                        bindings::ExceptionState& exception_state) {
  SetValue(value.value_or(std::u16string()), exception_state);
}

std::optional<std::u16string> Attr::TextContentForBinding() const {
  return Value();
}

void Attr::SetTextContentForBinding(
    const std::optional<bindings::TrustedString>& value,
    bindings::ExceptionState& exception_state) {
  // A TrustedScript gives its data, as any other string, as Blink's does.
  SetNodeValue(
      value ? std::optional<std::u16string>(value->value) : std::nullopt,
      exception_state);
}

void Attr::AttachToElement(Element& element) {
  element_ = &element;
  MoveToDocumentScope();
}

void Attr::DetachFromElementWithValue(const std::u16string& value) {
  standalone_value_ = value;
  // Already detached: script in an attribute change hook of
  // setAttributeNode(), which Blink's does not check again either, gave it
  // to a second element too, which let it go first. It keeps its scope, as
  // Blink's does.
  if (!element_) {
    return;
  }
  // Blink adopts an Attr into its element's tree scope when the element makes
  // it or takes it, and moves it with the element, so it leaves in the scope
  // that the element is in now.
  Node& root = element_->TreeRoot();
  element_ = nullptr;
  MoveToDocumentScope();
  if (root.IsShadowRoot()) {
    detached_scope_ = static_cast<ShadowRoot*>(&root);
    detached_scope_->AddDetachedAttr(*this);
  }
}

void Attr::MoveToDocumentScope() {
  if (detached_scope_) {
    detached_scope_->RemoveDetachedAttr(*this);
    detached_scope_ = nullptr;
  }
}

Node* Attr::CloneWithoutChildren(Document& document) const {
  return Create(document, name_, Value());
}

}  // namespace mitto
