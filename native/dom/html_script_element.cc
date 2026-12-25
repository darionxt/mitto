// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nikolas Zimmermann <zimmermann@kde.org>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/html_script_element.h"

#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_script_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element_inner_text.h"
#include "mitto/dom/event.h"
#include "mitto/dom/render_blocking_resource_manager.h"
#include "mitto/dom/script_loader.h"
#include "mitto/dom/trusted_types_util.h"
#include "url/gurl.h"

namespace mitto {
namespace {

// Fires a trusted event of `type` at `target`, which does not bubble, as
// ScriptElementBase::DispatchLoadEvent() and DispatchErrorEvent() do.
void FireSimpleEvent(EventTarget& target, const std::u16string& type) {
  bindings::EventInit init;
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  target.DispatchEvent(event);
}

}  // namespace

// static
HTMLScriptElement* HTMLScriptElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLScriptElement>(document);
}

HTMLScriptElement::HTMLScriptElement(Document& document)
    : HTMLElement(document, u"script"),
      loader_(bindings::MakeGarbageCollected<ScriptLoader>(*this)) {}

HTMLScriptElement::~HTMLScriptElement() = default;

const bindings::WrapperTypeInfo* HTMLScriptElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLScriptElement::kWrapperTypeInfo;
}

void HTMLScriptElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(loader_);
  HTMLElement::Trace(visitor);
}

std::u16string HTMLScriptElement::Src() const {
  // Element::GetURLAttribute(): the attribute, stripped of HTML spaces,
  // resolved against the document's base URL, or the attribute itself where
  // that is no URL.
  const std::optional<std::u16string> value = GetAttribute(u"src");
  if (!value) {
    return std::u16string();
  }
  const std::u16string stripped(
      base::TrimString(*value, u" \t\n\f\r", base::TRIM_ALL));
  const GURL url = GetDocument().CompleteUrl(stripped);
  return url.is_valid() ? base::UTF8ToUTF16(url.spec()) : *value;
}

void HTMLScriptElement::SetSrc(const bindings::TrustedString& trusted_src,
                               bindings::ExceptionState& exception_state) {
  std::u16string compliant;
  const std::u16string& src = TrustedTypesCheckFor(
      bindings::TrustedString::Type::kScriptURL, trusted_src,
      TrustedTypesContextOf(GetDocument()), "HTMLScriptElement", "src",
      compliant, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetAttributeWithoutValidation(u"src", src);
}

bool HTMLScriptElement::Async() const {
  return HasAttribute(u"async") || loader_->IsForceAsync();
}

void HTMLScriptElement::SetAsync(bool async) {
  SetReflectedBooleanAttribute(u"async", async);
  loader_->HandleAsyncAttribute();
}

void HTMLScriptElement::SetText(const bindings::TrustedString& trusted_text,
                                bindings::ExceptionState& exception_state) {
  std::u16string compliant;
  const std::u16string& text = TrustedTypesCheckFor(
      bindings::TrustedString::Type::kScript, trusted_text,
      TrustedTypesContextOf(GetDocument()), "HTMLScriptElement", "text",
      compliant, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetTextContent(text);
}

void HTMLScriptElement::SetTextContent(const std::u16string& text) {
  // https://w3c.github.io/trusted-types/dist/spec/#setting-slot-values
  // "On setting [.. textContent ..]: Set [[ScriptText]] internal slot value
  // to the stringified attribute value. Perform the usual attribute setter
  // steps."
  SetScriptText(text);
  Node::SetTextContent(text);
}

std::optional<std::u16string> HTMLScriptElement::ScriptTextContentForBinding()
    const {
  return TextContentForBinding();
}

void HTMLScriptElement::SetScriptTextContentForBinding(
    const std::optional<bindings::TrustedString>& value,
    bindings::ExceptionState& exception_state) {
  // Null is checked as the empty string, as Blink's
  // TrustedTypesCheckForScript() takes it.
  const bindings::TrustedString empty;
  std::u16string compliant;
  const std::u16string& text = TrustedTypesCheckFor(
      bindings::TrustedString::Type::kScript, value ? *value : empty,
      TrustedTypesContextOf(GetDocument()), "HTMLScriptElement", "textContent",
      compliant, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetTextContent(text);
}

void HTMLScriptElement::SetScriptInnerTextForBinding(
    const bindings::TrustedString& value,
    bindings::ExceptionState& exception_state) {
  std::u16string compliant;
  const std::u16string& text = TrustedTypesCheckFor(
      bindings::TrustedString::Type::kScript, value,
      TrustedTypesContextOf(GetDocument()), "HTMLScriptElement", "innerText",
      compliant, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  // https://w3c.github.io/trusted-types/dist/spec/#setting-slot-values
  // "On setting the innerText [...]: Set [[ScriptText]] internal slot value to
  // the stringified attribute value. Perform the usual attribute setter steps."
  SetScriptText(text);
  SetInnerTextOf(*this, text);
}

// static
bool HTMLScriptElement::Supports(const std::u16string& type) {
  return type == u"classic" || type == u"module" || type == u"importmap" ||
         type == u"speculationrules" || type == u"webbundle";
}

void HTMLScriptElement::SetCreatedByParser(Document& parser_document) {
  loader_->SetCreatedByParser(parser_document);
}

void HTMLScriptElement::SetScriptText(const std::u16string& text) {
  // A script that has started reads the slot no more.
  if (loader_->AlreadyStarted()) {
    ReleaseScriptText();
    return;
  }
  script_text_ = text;
}

void HTMLScriptElement::ReleaseScriptText() {
  std::u16string().swap(script_text_);
}

bool HTMLScriptElement::ChildTextIsScriptText(
    const std::u16string& child_text) const {
  return child_text == script_text_;
}

std::string_view HTMLScriptElement::InterfaceName() const {
  return "HTMLScriptElement";
}

void HTMLScriptElement::FinishParsingChildren() {
  // A script whose children the API changed keeps the slot that the API gave
  // it, and one that has started, as a fragment's has, reads it no more.
  if (!children_changed_by_api_ && !loader_->AlreadyStarted()) {
    script_text_ = ChildTextContent();
  }
}

void HTMLScriptElement::SetAlreadyStarted() {
  loader_->SetAlreadyStarted();
}

void HTMLScriptElement::SetStartPosition(int line, int column) {
  start_line_ = line;
  start_column_ = column;
}

Element& HTMLScriptElement::AsElement() {
  return *this;
}

const Element& HTMLScriptElement::AsElement() const {
  return *this;
}

ScriptLoader& HTMLScriptElement::Loader() const {
  return *loader_;
}

int HTMLScriptElement::StartLine() const {
  return start_line_;
}

int HTMLScriptElement::StartColumn() const {
  return start_column_;
}

std::optional<std::u16string> HTMLScriptElement::SourceAttributeValue() const {
  return GetAttribute(u"src");
}

std::optional<std::u16string> HTMLScriptElement::TypeAttributeValue() const {
  return GetAttribute(u"type");
}

std::optional<std::u16string> HTMLScriptElement::LanguageAttributeValue()
    const {
  return GetAttribute(u"language");
}

std::optional<std::u16string> HTMLScriptElement::EventAttributeValue() const {
  return GetAttribute(u"event");
}

std::optional<std::u16string> HTMLScriptElement::ForAttributeValue() const {
  return GetAttribute(u"for");
}

std::optional<std::u16string> HTMLScriptElement::CharsetAttributeValue() const {
  return GetAttribute(u"charset");
}

std::optional<std::u16string> HTMLScriptElement::IntegrityAttributeValue()
    const {
  return GetAttribute(u"integrity");
}

std::optional<std::u16string> HTMLScriptElement::CrossOriginAttributeValue()
    const {
  return GetAttribute(u"crossorigin");
}

std::optional<std::u16string> HTMLScriptElement::ReferrerPolicyAttributeValue()
    const {
  return GetAttribute(u"referrerpolicy");
}

std::optional<std::u16string> HTMLScriptElement::FetchPriorityAttributeValue()
    const {
  return GetAttribute(u"fetchpriority");
}

bool HTMLScriptElement::AsyncAttributeValue() const {
  return HasAttribute(u"async");
}

bool HTMLScriptElement::DeferAttributeValue() const {
  return HasAttribute(u"defer");
}

bool HTMLScriptElement::NomoduleAttributeValue() const {
  return HasAttribute(u"nomodule");
}

bool HTMLScriptElement::IsPotentiallyRenderBlocking() const {
  // The attribute of no namespace that `blocking` reflects, as Blink's
  // BlockingAttribute::HasRenderToken() reads it.
  if (const std::u16string* const blocking = FindAttribute(u"blocking")) {
    for (const std::u16string_view token :
         base::SplitStringPiece(*blocking, u" \t\n\f\r", base::KEEP_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY)) {
      if (token == u"render") {
        return true;
      }
    }
  }
  return loader_->IsParserInserted() &&
         loader_->GetScriptType() ==
             ScriptLoader::ScriptTypeAtPrepare::kClassic &&
         !HasAttribute(u"async") && !HasAttribute(u"defer");
}

void HTMLScriptElement::DispatchLoadEvent() {
  FireSimpleEvent(*this, u"load");
}

void HTMLScriptElement::DispatchErrorEvent() {
  FireSimpleEvent(*this, u"error");
}

Node::InsertionNotificationRequest HTMLScriptElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);
  // The script prepares itself once every node of the insertion is in.
  return insertion_point.IsConnected()
             ? InsertionNotificationRequest::
                   kInsertionShouldCallDidNotifySubtreeInsertions
             : InsertionNotificationRequest::kInsertionDone;
}

void HTMLScriptElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  // Blink's RemovedFrom(), while the element is still its document's, before
  // another document adopts it. A script that moveBefore() moves keeps
  // blocking.
  RenderBlockingResourceManager* const manager =
      GetDocument().GetRenderBlockingResourceManager();
  if (manager && !GetDocument().StatePreservingAtomicMoveInProgress()) {
    manager->RemovePendingScript(*this);
  }
}

void HTMLScriptElement::DidNotifySubtreeInsertionsToDocument() {
  loader_->DidNotifySubtreeInsertionsToDocument();
}

void HTMLScriptElement::ChildrenChanged(ChildrenChangeType type,
                                        Node& child,
                                        bool by_parser) {
  HTMLElement::ChildrenChanged(type, child, by_parser);
  children_changed_by_api_ |= !by_parser;
  // A child that moveBefore() moves in or out prepares nothing.
  if (!GetDocument().StatePreservingAtomicMoveInProgress()) {
    loader_->ChildrenChanged(type == ChildrenChangeType::kElementInserted ||
                             type == ChildrenChangeType::kNonElementInserted);
  }
}

void HTMLScriptElement::AttributeChanged(const QualifiedName& name,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  // HTMLScriptElement::ParseAttribute(), for attributes of no namespace.
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"src") {
    loader_->HandleSourceAttribute(new_value ? *new_value : std::u16string());
  } else if (name.local_name == u"async") {
    loader_->HandleAsyncAttribute();
  } else if (name.local_name == u"blocking") {
    RenderBlockingResourceManager* const manager =
        GetDocument().GetRenderBlockingResourceManager();
    if (manager && !IsPotentiallyRenderBlocking()) {
      manager->RemovePendingScript(*this);
    }
  }
}

Node* HTMLScriptElement::CloneWithoutChildren(Document& document) const {
  // The HTML Standard's cloning steps: a copy of a script that has already
  // started has too.
  auto* const copy = static_cast<HTMLScriptElement*>(
      HTMLElement::CloneWithoutChildren(document));
  if (loader_->AlreadyStarted()) {
    copy->Loader().SetAlreadyStarted();
  }
  return copy;
}

}  // namespace mitto
