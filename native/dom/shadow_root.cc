#include "mitto/dom/shadow_root.h"

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_shadow_root.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/child_list_mutation_scope.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/markup_serializer.h"
#include "mitto/dom/slot_assignment.h"

namespace mitto {

ShadowRoot::ShadowRoot(Element& host,
                       ShadowRootMode mode,
                       SlotAssignmentMode slotting)
    : DocumentFragment(host.GetDocument()), mode_(mode), slotting_(slotting) {
  SetHost(&host);
}

ShadowRoot::~ShadowRoot() = default;

const bindings::WrapperTypeInfo* ShadowRoot::GetWrapperTypeInfo() const {
  return &bindings::V8ShadowRoot::kWrapperTypeInfo;
}

// An attribute that AddDetachedAttr() keeps, in a list that drops the ones
// that are gone or have left the tree scope as it is walked.
struct ShadowRoot::DetachedAttr final
    : public cppgc::GarbageCollected<DetachedAttr> {
  DetachedAttr(Attr& attr, DetachedAttr* next) : attr(&attr), next(next) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(attr);
    visitor->Trace(next);
  }

  cppgc::WeakMember<Attr> attr;
  cppgc::Member<DetachedAttr> next;
};

void ShadowRoot::Trace(cppgc::Visitor* visitor) const {
  DocumentFragment::Trace(visitor);
  visitor->Trace(registry_);
  visitor->Trace(slot_name_map_);
  visitor->Trace(first_slot_cache_);
  visitor->Trace(detached_attrs_);
}

void ShadowRoot::AddDetachedAttr(Attr& attr) {
  cppgc::Member<DetachedAttr>* link = &detached_attrs_;
  while (DetachedAttr* const entry = link->Get()) {
    Attr* const kept = entry->attr.Get();
    if (!kept || kept->DetachedScope() != this) {
      *link = entry->next;
      continue;
    }
    if (kept == &attr) {
      return;
    }
    link = &entry->next;
  }
  detached_attrs_ =
      bindings::MakeGarbageCollected<DetachedAttr>(attr, detached_attrs_.Get());
}

void ShadowRoot::DidMoveToNewDocument(Document& old_document) {
  DocumentFragment::DidMoveToNewDocument(old_document);
  // Blink's TreeScopeAdopter moves this root's document, which is the
  // document of each attribute whose tree scope it is.
  for (DetachedAttr* entry = detached_attrs_.Get(); entry;
       entry = entry->next.Get()) {
    Attr* const attr = entry->attr.Get();
    if (attr && attr->DetachedScope() == this) {
      attr->SetTreeDocument(GetDocument());
    }
  }
}

FirstSlotCache& ShadowRoot::EnsureFirstSlotCache() {
  if (!first_slot_cache_) {
    first_slot_cache_ = bindings::MakeGarbageCollected<FirstSlotCache>();
  }
  return *first_slot_cache_;
}

void ShadowRoot::ClearFirstSlotCache() {
  if (first_slot_cache_) {
    first_slot_cache_->Clear();
  }
}

SlotNameMap& ShadowRoot::EnsureSlotNameMap() {
  if (!slot_name_map_) {
    slot_name_map_ = bindings::MakeGarbageCollected<SlotNameMap>();
  }
  return *slot_name_map_;
}

std::u16string ShadowRoot::Mode() const {
  return IsOpen() ? u"open" : u"closed";
}

std::u16string ShadowRoot::SlotAssignment() const {
  return slotting_ == SlotAssignmentMode::kManual ? u"manual" : u"named";
}

std::u16string ShadowRoot::InnerHTML() const {
  return SerializeChildren(*this);
}

void ShadowRoot::SetInnerHTML(const std::u16string& html,
                              bindings::ExceptionState& exception_state) {
  // Blink's SetInnerHTMLInternal(): the markup parses as a fragment of the
  // host, with no declarative shadow roots, and takes the children's place
  // in one record.
  const NodeVector nodes =
      Host()->ParseFragment(html, *Host(), exception_state);
  if (exception_state.HadException()) {
    return;
  }
  const ChildListMutationScope mutation(*this);
  RemoveChildren();
  for (const cppgc::Persistent<Node>& node : nodes) {
    ParserAppendChild(node.Get());
  }
}

void ShadowRoot::SetHTMLUnsafe(const std::u16string& html,
                               bindings::ExceptionState& exception_state) {
  const NodeVector nodes =
      Host()->ParseFragmentWithShadowRoots(html, *Host(), exception_state);
  const ChildListMutationScope mutation(*this);
  RemoveChildren();
  for (const cppgc::Persistent<Node>& node : nodes) {
    ParserAppendChild(node.Get());
  }
}

std::u16string ShadowRoot::GetHTML(
    const bindings::GetHTMLOptions& options,
    bindings::ExceptionState& exception_state) const {
  return SerializeChildren(*this, ShadowRootInclusionFor(options));
}

mitto::CustomElementRegistry* ShadowRoot::CustomElementRegistry() const {
  switch (assignment_) {
    case RegistryAssignment::kExplicit:
      return registry_.Get();
    case RegistryAssignment::kInherit:
      return GetDocument().CustomElementRegistry();
    case RegistryAssignment::kWait:
      return nullptr;
  }
  NOTREACHED();
}

void ShadowRoot::SetCustomElementRegistry(
    RegistryAssignment assignment,
    mitto::CustomElementRegistry* registry) {
  CHECK_EQ(assignment == RegistryAssignment::kExplicit, registry != nullptr);
  assignment_ = assignment;
  registry_ = registry;
}

bool ShadowRoot::IsShadowRoot() const {
  return true;
}

Node* ShadowRoot::CloneWithoutChildren(Document& document) const {
  // cloneNode() refuses a shadow root, and a host's copy attaches its own.
  NOTREACHED();
}

}  // namespace mitto
