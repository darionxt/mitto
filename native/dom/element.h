// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003-2011, 2013, 2014 Apple Inc. All rights reserved.
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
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
//
// The DOM's Element, with its attributes, the selectors API and the markup
// of innerHTML and outerHTML.
//
// An element and each of its attributes has a name with a namespace, as Blink's
// QualifiedName: the HTML parser and setAttribute() make attributes of no
// namespace, and foreign content and the methods that name a namespace make
// others.
//
// Upstream: third_party/blink/renderer/core/dom/element.h
// Upstream: third_party/blink/renderer/core/dom/element.cc

#ifndef MITTO_DOM_ELEMENT_H_
#define MITTO_DOM_ELEMENT_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/function_ref.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/dom/dom_token_list.h"
#include "mitto/dom/focusgroup.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/node.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace bindings {
struct FocusOptions;
}  // namespace bindings

class Animation;
class Attr;
class CSSPseudoElement;
class CSSStyleDeclaration;
class CustomElementDefinition;
class CustomElementReactionQueue;
class ComputedStyle;
class ComputedStyleBuilder;
class CssPropertyValueSet;
class DOMRect;
class DOMRectList;
class DOMStringMap;
class DisplayLockContext;
class ElementAnimations;
class Element;
class CustomElementRegistry;
class ElementIntersectionObserverData;
class InlineCSSStyleDeclaration;
class ComputedStyleMaps;
class InlineStylePropertyMap;
class InputDeviceCapabilities;
class LayoutBox;
class NamedNodeMap;
class PseudoElement;
class PseudoElementData;
class ResizeObserverData;
class ScrollPromiseResolver;
class ScrollStateQuerySnapshot;
class ShadowRoot;
class StyleEngine;
class ViewTransition;
class StylePropertyMap;
class StylePropertyMapReadOnly;
struct FocusParams;
struct ScrollIntoViewParams;
enum class CssPseudoType : uint8_t;
enum class FocusType;
enum class RegistryAssignment;
enum class SelectionBehaviorOnFocus;
enum class ShadowRootMode;
enum class SlotAssignmentMode;

// The HTML Standard's custom element state, as Blink's CustomElementState: an
// element starts uncustomized, or undefined when it is of the HTML namespace
// and has a valid custom element name or an is value; an upgrade fails, or
// makes it precustomized while its constructor runs and custom once it
// returns.
enum class CustomElementState : uint8_t {
  kUncustomized,
  kUndefined,
  kFailed,
  kPreCustomized,
  kCustom,
};

// An element that a page set for an attribute that reflects elements, as an
// entry of Blink's ExplicitlySetAttrElementsMap. Blink holds them weakly; a
// Page holds them, which only a garbage collection could tell apart.
class ExplicitlySetAttrElement final
    : public cppgc::GarbageCollected<ExplicitlySetAttrElement> {
 public:
  ExplicitlySetAttrElement(std::u16string_view name, Element* element);
  ~ExplicitlySetAttrElement();
  void Trace(cppgc::Visitor* visitor) const;

  const std::u16string name;
  const cppgc::Member<Element> element;
};

// The frozen array of elements that an attribute's getter gave last, and the
// elements it holds, as Blink's CachedAttrAssociatedElementsMap keeps it.
class CachedAttrAssociatedElements final
    : public cppgc::GarbageCollected<CachedAttrAssociatedElements> {
 public:
  explicit CachedAttrAssociatedElements(std::u16string_view name);
  ~CachedAttrAssociatedElements();
  void Trace(cppgc::Visitor* visitor) const;

  const std::u16string name;
  HeapVector<Element> elements;
  v8::TracedReference<v8::Array> array;
};

class AnchorPositionScrollData;
class OutOfFlowData;
struct ContainerSize;
struct HtmlSettingOptions;
class TrustedHTMLParserOptions;
class WritableStream;

class Element : public Node {
 public:
  struct Attribute {
    QualifiedName name;
    std::u16string value;
  };

  // An element of `namespace_uri`, null for none, as Document's factory makes
  // it for a name that has no class of its own.
  static Element* Create(Document& document,
                         const std::optional<std::u16string>& namespace_uri,
                         const std::optional<std::u16string>& prefix,
                         const std::u16string& local_name);

  Element(Document& document,
          const std::optional<std::u16string>& namespace_uri,
          const std::optional<std::u16string>& prefix,
          const std::u16string& local_name);
  ~Element() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::optional<std::u16string>& NamespaceURI() const {
    return tag_name_.namespace_uri;
  }
  const std::optional<std::u16string>& Prefix() const {
    return tag_name_.prefix;
  }
  const std::u16string& LocalName() const { return tag_name_.local_name; }
  std::u16string TagName() const;
  std::optional<std::u16string> GetAttribute(const std::u16string& name) const;
  std::optional<std::u16string> GetAttributeNS(
      const std::optional<std::u16string>& namespace_uri,
      const std::u16string& local_name) const;
  std::vector<std::u16string> GetAttributeNamesForBindings() const;
  void SetAttribute(const std::u16string& name,
                    const bindings::TrustedString& value,
                    bindings::ExceptionState& exception_state);
  void SetAttributeNS(const std::optional<std::u16string>& namespace_uri,
                      const std::u16string& qualified_name,
                      const bindings::TrustedString& value,
                      bindings::ExceptionState& exception_state);
  void RemoveAttribute(const std::u16string& name);
  void RemoveAttributeNS(const std::optional<std::u16string>& namespace_uri,
                         const std::u16string& local_name);
  bool ToggleAttribute(const std::u16string& name,
                       std::optional<bool> force,
                       bindings::ExceptionState& exception_state);
  bool HasAttribute(const std::u16string& name) const;
  bool HasAttributeNS(const std::optional<std::u16string>& namespace_uri,
                      const std::u16string& local_name) const;
  // The same NamedNodeMap and DOMTokenLists on every read.
  NamedNodeMap* AttributesForBindings();
  DOMTokenList* ClassList();
  DOMTokenList* Part();
  // The same list of the content attribute `attribute_name` on every read,
  // as Blink's element classes keep relList, sandbox and the rest.
  DOMTokenList* EnsureTokenList(std::u16string_view attribute_name,
                                DOMTokenList::SupportedTokens supported_tokens);
  // CSSOM View's geometry of the element's box, which element_geometry.cc
  // defines: each read brings the document's style and layout up to date
  // first, and gives what Blink's members give, divided by the zoom.
  DOMRectList* GetClientRects();
  DOMRect* GetBoundingClientRectForBinding();
  bool CheckVisibility(const bindings::CheckVisibilityOptions& options);
  // Those of ViewTransitionSupplement's that the interface has. An empty
  // function is none.
  ViewTransition* StartViewTransition(
      bindings::ExceptionState& exception_state);
  ViewTransition* StartViewTransition(
      v8::Local<v8::Function> update,
      bindings::ExceptionState& exception_state);
  ViewTransition* StartViewTransition(
      const bindings::ViewTransitionOptions& options,
      bindings::ExceptionState& exception_state);
  ViewTransition* ActiveViewTransition() const;
  int32_t ScrollWidth();
  int32_t ScrollHeight();
  // How far its box has scrolled, or the viewport for the scrolling element,
  // which element_scrolling.cc defines.
  double ScrollTop();
  void SetScrollTop(double top);
  double ScrollLeft();
  void SetScrollLeft(double left);
  v8::Local<v8::Promise> ScrollTo(double x, double y);
  v8::Local<v8::Promise> ScrollTo(const bindings::ScrollToOptions& options);
  v8::Local<v8::Promise> ScrollBy(double x, double y);
  v8::Local<v8::Promise> ScrollBy(const bindings::ScrollToOptions& options);
  v8::Local<v8::Promise> ScrollIntoView(
      const bindings::ScrollIntoViewOptionsOrBoolean& arg);
  void ScrollIntoViewIfNeeded(std::optional<bool> center_if_needed);
  // What scrollIntoViewIfNeeded(false) does, without the report of a Known Gap,
  // for which it returns what ScrollRectToVisible() does.
  bool ScrollToNearestEdge();
  // The same once the layout is up to date, as a navigation to a fragment
  // scrolls, too. The next sequential focus navigation starts at the element.
  // Returns what ScrollRectToVisible() does.
  bool ScrollIntoViewNoVisualUpdate(const ScrollIntoViewParams& params,
                                    ScrollPromiseResolver* resolver = nullptr);
  // Scrolls what the element's box is in so that the box shows. It does
  // nothing without a box. The layout has to be up to date. Returns whether the
  // place may not be Chrome's, as layout only stands in for that of a frame.
  bool ScrollRectToVisible(const ScrollIntoViewParams& params,
                           ScrollPromiseResolver* resolver = nullptr);
  // The box that those scroll, or null if the element's does not scroll.
  LayoutBox* GetLayoutBoxForScrolling() const;
  // Where its last box had scrolled to, for its next one.
  const gfx::Vector2dF& SavedLayerScrollOffset() const {
    return saved_layer_scroll_offset_;
  }
  void SetSavedLayerScrollOffset(const gfx::Vector2dF& offset) {
    saved_layer_scroll_offset_ = offset;
  }
  // Whether a script or a smooth scroll, or a snap after a layout, has scrolled
  // it, or the viewport for a document element. Then it does not start at a
  // `scroll-initial-target` any more.
  bool HasBeenExplicitlyScrolled() const {
    return has_been_explicitly_scrolled_;
  }
  void SetHasBeenExplicitlyScrolled() { has_been_explicitly_scrolled_ = true; }
  // GetDomNodeId(), as far as scroll snapping tells its areas apart by it. It
  // is not 0.
  uint32_t SnapAreaId();
  // SetHasFocusWithinUpToAncestor()'s search for snap containers: tells those
  // that the element is in that the focus came to it or left it.
  void UpdateFocusDataOfSnapContainers();
  int32_t ClientTop();
  int32_t ClientLeft();
  int32_t ClientWidth();
  int32_t ClientHeight();
  double CurrentCSSZoom();
  // The element gets the events of a pointer that has a button down, wherever
  // it is, until all its buttons are up or it is told to stop.
  void SetPointerCapture(int32_t pointer_id,
                         bindings::ExceptionState& exception_state);
  void ReleasePointerCapture(int32_t pointer_id,
                             bindings::ExceptionState& exception_state);
  bool HasPointerCapture(int32_t pointer_id) const;
  // HTMLOrForeignElement's dataset, the same object on every read.
  DOMStringMap* Dataset();
  // HTMLOrSVGOrMathMLElement's nonce, as Blink's Element::nonce() keeps it
  // apart from the content attribute: a change of the attribute to a value
  // that is not empty sets it, removing the attribute clears it, and the
  // setter leaves the attribute alone.
  std::u16string Nonce() const { return nonce_.value_or(u""); }
  void SetNonce(const std::u16string& nonce) { nonce_ = nonce; }
  // HTMLOrSVGOrMathMLElement's focusGroup, of the focusgroup attribute's
  // tokens, which focusgroup::IsValidFocusgroupToken() supports.
  DOMTokenList* FocusGroup() {
    return EnsureTokenList(u"focusgroup",
                           DOMTokenList::SupportedTokens::kFocusgroup);
  }
  // The focusgroup attribute's value, as Blink's NodeRareData keeps it,
  // parsed once the element is in a tree, and the item of its group that
  // last had the focus, which it holds weakly, or null for a group of
  // nomemory.
  const FocusgroupData& GetFocusgroupData() const { return focusgroup_data_; }
  Element* GetFocusgroupLastFocused() const;
  void SetFocusgroupLastFocused(Element& element) {
    focusgroup_last_focused_ = &element;
  }
  // Whether the parser's tag for the element had an attribute twice, which
  // keeps its nonce from counting, as Blink's HasDuplicateAttribute().
  bool HasDuplicateAttribute() const { return has_duplicate_attribute_; }
  void SetHasDuplicateAttribute() { has_duplicate_attribute_ = true; }
  // For the parser, once it has set the attributes of an element that had none.
  void SetHasShareableData() { has_shareable_data_ = true; }
  Attr* GetAttributeNode(const std::u16string& name);
  Attr* GetAttributeNodeNS(const std::optional<std::u16string>& namespace_uri,
                           const std::u16string& local_name);
  Attr* SetAttributeNode(Attr* attr, bindings::ExceptionState& exception_state);
  Attr* SetAttributeNodeNS(Attr* attr,
                           bindings::ExceptionState& exception_state);
  Attr* RemoveAttributeNode(Attr* attr,
                            bindings::ExceptionState& exception_state);
  bool HasAttributes() const { return !attributes().empty(); }
  std::u16string InnerHTML() const;
  void SetInnerHTML(const bindings::TrustedString& html,
                    bindings::ExceptionState& exception_state);
  std::u16string OuterHTML() const;
  // The markup of its children, as innerHTML gives it, with the shadow roots
  // of it and of the elements inside it that the options name, each as a
  // declarative shadow root's template, as Blink's getHTML() writes them.
  std::u16string GetHTML(const bindings::GetHTMLOptions& options,
                         bindings::ExceptionState& exception_state) const;
  // Animatable's: an animation of the element by `keyframes`, or by none for
  // an empty one, which plays, or null once the document has lost its window.
  Animation* Animate(
      v8::Local<v8::Object> keyframes,
      const std::optional<
          bindings::UnrestrictedDoubleOrKeyframeAnimationOptions>& options,
      bindings::ExceptionState& exception_state);
  HeapValueVector<cppgc::Member<Animation>> GetAnimations(
      const bindings::GetAnimationsOptions& options);
  // Blink's attachShadow(): a shadow root of the mode and options that `init`
  // gives, with Blink's checks and messages, or the declarative shadow root
  // that the parser attached, emptied, for the same mode.
  ShadowRoot* AttachShadow(const bindings::ShadowRootInit& init,
                           bindings::ExceptionState& exception_state);
  // The shadow root that a page may read: an open one.
  ShadowRoot* OpenShadowRoot() const;
  // The HTML Standard's setHTMLUnsafe() and setHTML(), as Blink's
  // SetInnerHTMLInternal() runs them: the markup replaces the children, as a
  // fragment of this element in HTML whatever the document, which attaches
  // declarative shadow roots, sanitized as the options say
  // (fragment_parser.h): setHTML() always, by the "default" preset unless they
  // name a Sanitizer, with removeUnsafe(), and setHTMLUnsafe() only by a
  // Sanitizer that they name. Empty markup clears the children, as innerHTML's
  // does, before any Sanitizer.
  void SetHTMLUnsafe(const bindings::TrustedString& html,
                     bindings::ExceptionState& exception_state);
  void SetHTMLUnsafe(const bindings::TrustedString& html,
                     const bindings::SetHTMLUnsafeOptions& options,
                     bindings::ExceptionState& exception_state);
  void SetHTMLUnsafe(const bindings::TrustedString& html,
                     TrustedHTMLParserOptions* options,
                     bindings::ExceptionState& exception_state);
  void SetHTML(const std::u16string& html,
               const bindings::SetHTMLOptions& options,
               bindings::ExceptionState& exception_state);
  // The positional HTML-setting methods, in it and around it
  // (fragment_parser.h).
  void AppendHTML(const std::u16string& html,
                  const bindings::SetHTMLOptions& options,
                  bindings::ExceptionState& exception_state);
  void AppendHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  void PrependHTML(const std::u16string& html,
                   const bindings::SetHTMLOptions& options,
                   bindings::ExceptionState& exception_state);
  void PrependHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  void BeforeHTML(const std::u16string& html,
                  const bindings::SetHTMLOptions& options,
                  bindings::ExceptionState& exception_state);
  void BeforeHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  void AfterHTML(const std::u16string& html,
                 const bindings::SetHTMLOptions& options,
                 bindings::ExceptionState& exception_state);
  void AfterHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  void ReplaceWithHTML(const std::u16string& html,
                       const bindings::SetHTMLOptions& options,
                       bindings::ExceptionState& exception_state);
  void ReplaceWithHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  // The stream methods, in it and around it (html_stream.h).
  WritableStream* StreamHTML(const bindings::SetHTMLOptions& options,
                             bindings::ExceptionState& exception_state);
  WritableStream* StreamHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamAppendHTML(const bindings::SetHTMLOptions& options,
                                   bindings::ExceptionState& exception_state);
  WritableStream* StreamAppendHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamPrependHTML(const bindings::SetHTMLOptions& options,
                                    bindings::ExceptionState& exception_state);
  WritableStream* StreamPrependHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamBeforeHTML(const bindings::SetHTMLOptions& options,
                                   bindings::ExceptionState& exception_state);
  WritableStream* StreamBeforeHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamAfterHTML(const bindings::SetHTMLOptions& options,
                                  bindings::ExceptionState& exception_state);
  WritableStream* StreamAfterHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamReplaceWithHTML(
      const bindings::SetHTMLOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamReplaceWithHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  void SetOuterHTML(const bindings::TrustedString& html,
                    bindings::ExceptionState& exception_state);
  Element* Closest(const std::u16string& selectors,
                   bindings::ExceptionState& exception_state);
  bool Matches(const std::u16string& selectors,
               bindings::ExceptionState& exception_state);
  Element* InsertAdjacentElement(const std::u16string& where,
                                 Element* element,
                                 bindings::ExceptionState& exception_state);
  void InsertAdjacentText(const std::u16string& where,
                          const std::u16string& data,
                          bindings::ExceptionState& exception_state);
  void InsertAdjacentHTML(const std::u16string& position,
                          const bindings::TrustedString& text,
                          bindings::ExceptionState& exception_state);
  // HTMLOrForeignElement's tabIndex: the attribute's integer, or else the
  // element's default, as Blink's Element::tabIndex() reads it.
  int32_t TabIndex() const;
  void SetTabIndex(int32_t value);
  // Blink's DefaultTabIndex(): 0 for an element that the HTML Standard
  // makes focusable, such as a link or a form control, and -1 otherwise.
  virtual int32_t DefaultTabIndex() const;

  // The focus, as Blink's Element has it (element_focus.cc).
  //
  // HTMLOrForeignElement's focus() and blur().
  void FocusForBindings(const bindings::FocusOptions& options);
  void Blur();
  // Blink's Focus(): the HTML Standard's focusing steps, which give the
  // element the focus, or its focusable area if it can't have it itself, as
  // `params` say, for an element of a document that a frame shows.
  void Focus();
  virtual void Focus(const FocusParams& params);
  // Whether the element has the focus, which the host of the shadow tree of
  // the element that has it has too, and whether it or an element inside it
  // in the flat tree has it: what :focus and :focus-within match.
  bool IsFocused() const { return is_focused_; }
  // Whether an edit in this editing host can be undone or made again
  // (editor.h).
  bool HasUndoStack() const { return has_undo_stack_; }
  void SetHasUndoStack(bool has_undo_stack) {
    has_undo_stack_ = has_undo_stack;
  }
  bool HasFocusWithin() const { return has_focus_within_; }
  // The element gets the focus or loses it, as `focus_type` moved it, and so
  // does the host of each shadow tree that it is in.
  virtual void SetFocused(bool now_focused, FocusType focus_type);
  // Whether the user holds the element down, as Space does a button, or a
  // button of the mouse it and those around it in the flat tree: what :active
  // matches. A label's control has the label's state.
  bool IsActive() const { return is_active_; }
  virtual void SetActive(bool active);
  // Whether a button of the mouse went down on the element or on one inside it
  // in the flat tree, until it comes up.
  bool InActiveChain() const { return in_active_chain_; }
  void SetInActiveChain(bool in_active_chain) {
    in_active_chain_ = in_active_chain;
  }
  // Whether the mouse is over the element or over one inside it in the flat
  // tree, up to the top layer: what :hover matches. A label's control has the
  // label's state.
  bool IsHovered() const { return is_hovered_; }
  virtual void SetHovered(bool hovered);
  // UserActionElementSet::DidDetach(): the element has left the flat tree, with
  // the mouse no longer over it nor holding it down. No style is told, as it
  // has none any more.
  void ClearHoveredAndActive() {
    is_hovered_ = false;
    is_active_ = false;
    in_active_chain_ = false;
  }
  // Element::FocusStateChanged(): :focus, :focus-visible and :focus-within may
  // match the element now where they did not, or the other way round, as it or
  // its frame got the focus or lost it.
  void FocusStateChanged();
  // Element::FocusVisibleStateChanged(): :focus-visible may match the element
  // now where it did not, or the other way round, with the focus as it was.
  void FocusVisibleStateChanged();
  // UserActionElementTraversal::Next(): the parent in the flat tree, which
  // :focus-within goes up to, but none for an element of the top layer, whose
  // focus stays inside it.
  Element* UserActionElementParent() const;
  // The element and those that UserActionElementParent() goes up to, before
  // `ancestor`, or to the top for null, have the focus inside them or not.
  void SetHasFocusWithinUpToAncestor(bool has_focus_within, Element* ancestor);
  // Node::CommonAncestor() of two elements, by the parents that
  // UserActionElementParent() gives, or null where they have none.
  static Element* CommonUserActionAncestor(Element& a, Element& b);

  // Blink's FocusableState: whether an element can have the focus, or can
  // only as a scroller that the keyboard may reach.
  enum class FocusableState {
    kNotFocusable,
    kFocusable,
    kKeyboardFocusableScroller,
  };
  // Whether a script or a click can give the element the focus, and whether
  // sequential navigation can.
  bool IsFocusable() const;
  bool IsMouseFocusable() const;
  virtual bool IsKeyboardFocusable() const;
  // Whether it is connected and its style lets it have the focus, and then
  // what the element itself says: its class's rules.
  virtual FocusableState IsFocusableState() const;
  virtual FocusableState SupportsFocus() const;
  // Whether its style lets it have the focus: it has a box, or is in a canvas
  // that has one, and is neither inert nor hidden. The styles and the boxes
  // are brought up to date first.
  virtual bool IsFocusableStyle() const;
  // Whether its tabindex attribute is an integer.
  bool HasTabIndexWasSetExplicitly() const;
  bool IsShadowHostWithDelegatesFocus() const;
  // The HTML Standard's focusable area of an element that can't have the
  // focus itself: the element of its shadow tree that delegatesFocus gives it
  // to, or null.
  Element* GetFocusableArea() const;
  // The focus delegate of the element, or of its shadow root if that
  // delegates the focus: the first element inside that has autofocus and a
  // focusable area, or else the first focusable one, which for a dialog is
  // one that sequential navigation can reach, or null.
  Element* GetFocusDelegate() const;
  // ContainerNode::GetAutofocusDelegate(): the first element inside, not in
  // a shadow tree, that has autofocus and a focusable area, or null.
  Element* GetAutofocusDelegate() const;
  // TreeScope::AdjustedFocusedElement() of the element's tree: the element
  // that has the focus, or the host in this tree of the shadow tree that holds
  // it, or the element of the frame that holds it.
  Element* AdjustedFocusedElementInTreeScope() const;
  // Whether a scroller that the keyboard can reach may be the element, by its
  // box after a layout, and whether it is: one that has the focus, or holds
  // nothing that the keyboard can reach.
  bool CanBeKeyboardFocusableScroller() const;
  bool IsKeyboardFocusableScroller() const;
  bool ContainsKeyboardFocusableElementsSlow() const;
  // Whether it is an element of HTML or SVG with an autofocus attribute.
  bool IsAutofocusable() const;
  // The open popover that the element invoked, which sequential navigation
  // visits after it, or null, as for a popover that holds its own invoker.
  HTMLElement* GetOpenPopoverTarget() const;
  // Whether the element takes text input from a keyboard on screen, which
  // :focus-visible reads after a click.
  virtual bool MayTriggerVirtualKeyboard() const;
  // What its access key does once the element has the focus, if it can.
  virtual void AccessKeyAction() {}

  // The focus and blur events at the element, and the focusin, focusout,
  // DOMFocusIn and DOMFocusOut events that bubble from it, which say which
  // element had the focus or gets it. A class adds what it does as it gets
  // the focus or loses it.
  virtual void DispatchFocusEvent(Element* old_focused_element,
                                  FocusType type,
                                  InputDeviceCapabilities* source_capabilities);
  virtual void DispatchBlurEvent(Element* new_focused_element,
                                 FocusType type,
                                 InputDeviceCapabilities* source_capabilities);
  void DispatchFocusInEvent(const std::u16string& event_type,
                            Element* old_focused_element,
                            FocusType type,
                            InputDeviceCapabilities* source_capabilities);
  void DispatchFocusOutEvent(const std::u16string& event_type,
                             Element* new_focused_element,
                             InputDeviceCapabilities* source_capabilities);
  // What the element does with the selection once it has the focus: an
  // editing host collapses the document's selection at its start, a text
  // control selects its text or puts back its selection, and an element with
  // a box scrolls into view unless `options` prevent it.
  virtual void UpdateSelectionOnFocus(SelectionBehaviorOnFocus behavior,
                                      const bindings::FocusOptions& options);
  // What a command may insert of `text` into this editing host, and what the
  // host does once a command has changed what it holds. The inner editor of a
  // text control asks and tells its control, and any other host takes all and
  // does nothing.
  virtual std::u16string FilterBeforeTextInserted(const std::u16string& text);
  virtual void NotifyEditableContentChanged();

  // What the bindings call for a reflected attribute: the content attribute
  // `name`, which is lower case.
  std::u16string ReflectedStringAttribute(std::u16string_view name) const;
  void SetReflectedStringAttribute(std::u16string_view name,
                                   const std::u16string& value);
  bool ReflectedBooleanAttribute(std::u16string_view name) const;
  void SetReflectedBooleanAttribute(std::u16string_view name, bool value);
  // One that [ReflectOnly] limits to `keywords`, as bind_gen's
  // make_reflect_process_keyword_state() reads it: the content attribute in
  // lower case if it is one of them, and otherwise the default for a missing,
  // an empty or another value, or null, for a nullable attribute, or "".
  std::optional<std::u16string> ReflectedKeywordAttribute(
      std::u16string_view name,
      base::span<const std::u16string_view> keywords,
      std::optional<std::u16string_view> missing_default,
      std::optional<std::u16string_view> invalid_default,
      std::optional<std::u16string_view> empty_default,
      bool nullable) const;
  // A nullable one, which gives null when the content attribute is missing
  // and which null removes.
  std::optional<std::u16string> ReflectedNullableStringAttribute(
      std::u16string_view name) const;
  void SetReflectedNullableStringAttribute(
      std::u16string_view name,
      const std::optional<std::u16string>& value);
  // One of a URL, Blink's GetURLAttribute(): the content attribute without
  // its leading and trailing HTML spaces, resolved against the document's
  // base URL, or as it is if it does not resolve, and "" when it is missing.
  std::u16string ReflectedURLAttribute(std::u16string_view name) const;
  // One of a long, Blink's GetIntegralAttribute() and SetIntegralAttribute():
  // the HTML Standard's rules for parsing integers, and 0 for a content
  // attribute that is missing or does not parse.
  int32_t ReflectedIntegerAttribute(std::u16string_view name) const;
  void SetReflectedIntegerAttribute(std::u16string_view name, int32_t value);
  // One of an unsigned long, Blink's GetUnsignedIntegralAttribute() and
  // SetUnsignedIntegralAttribute(): a negative value reads as 0, and a value
  // above 2147483647 is set as 0.
  uint32_t ReflectedUnsignedIntegerAttribute(std::u16string_view name) const;
  void SetReflectedUnsignedIntegerAttribute(std::u16string_view name,
                                            uint32_t value);

  // Node's.
  uint16_t GetNodeType() const override;
  std::u16string NodeName() const override;

  // What the DOM and the parser use.
  const QualifiedName& TagQName() const { return tag_name_; }
  // Gives the element of a name with a prefix, which createElementNS() makes
  // through the factory of its namespace, that prefix, as Blink's
  // SetTagNameForCreateElementNS() does.
  void SetPrefixForCreateElementNS(const std::optional<std::u16string>& prefix);
  // The is value the element was made with, from createElement()'s options or
  // the parser's is attribute, which later changes to that attribute leave
  // alone, as Blink's IsValue().
  const std::optional<std::u16string>& IsValue() const { return is_value_; }
  // Sets it, which makes an uncustomized element of the HTML namespace
  // undefined, as Blink makes an element created with an is value.
  void SetIsValue(const std::u16string& is_value);

  // Custom elements (custom_element.h).
  CustomElementState GetCustomElementState() const {
    return custom_element_state_;
  }
  void SetCustomElementState(CustomElementState state);
  // Element::PseudoStateChanged(): `type` can match the element now where it
  // did not, or the other way round. A change of the tree or of an attribute
  // needs no call.
  void PseudoStateChanged(CssPseudoType type);
  // Whether :defined matches it: uncustomized or custom.
  bool IsDefined() const {
    return custom_element_state_ == CustomElementState::kUncustomized ||
           custom_element_state_ == CustomElementState::kCustom;
  }
  // The definition that made it custom, which makes it custom, as Blink's
  // SetCustomElementDefinition() does.
  CustomElementDefinition* GetCustomElementDefinition() const;
  void SetCustomElementDefinition(CustomElementDefinition* definition);
  // The custom element reactions that wait for it, which the reaction stack
  // takes once it has run them.
  CustomElementReactionQueue* GetReactionQueue() const;
  CustomElementReactionQueue& EnsureReactionQueue();
  void ClearReactionQueue();
  // The registry whose upgrade candidates hold it, which it joins once.
  mitto::CustomElementRegistry* UpgradeCandidateOf() const;
  void SetUpgradeCandidateOf(mitto::CustomElementRegistry* registry);
  // Its custom element registry, as Blink's Element::customElementRegistry()
  // gives it: one that it keeps, which may be none, or else its tree's
  // (custom_element::RegistryOfTree()). It keeps none before a scoped
  // registry is used with its document. The type is named in full, as the
  // method takes its name.
  mitto::CustomElementRegistry* CustomElementRegistry() const;
  // Blink's SetCustomElementRegistry(): keeps kExplicit's `registry`, or
  // none for kWait, unless that is its tree's, which it then needs not keep,
  // but for `always_retain`, which keeps it across a move; kInherit keeps
  // nothing.
  void SetCustomElementRegistry(RegistryAssignment assignment,
                                mitto::CustomElementRegistry* registry,
                                bool always_retain = false);
  // Whether it keeps a registry, and forgets the one it keeps, as Blink's
  // rare data's HasCustomElementRegistrySet() and
  // ClearCustomElementRegistry().
  bool KeepsCustomElementRegistry() const {
    return keeps_custom_element_registry_;
  }
  void ForgetCustomElementRegistry();
  // Its attributes, with the style attribute brought up to date, as Blink's
  // Attributes() synchronizes them.
  const std::vector<Attribute>& attributes() const {
    SynchronizeStyleAttribute();
    return attributes_;
  }
  // The same, where the style attribute can be missing or have an old value,
  // unless SynchronizeAttribute() brought it up to date.
  const std::vector<Attribute>& AttributesWithoutUpdate() const {
    return attributes_;
  }
  // Brings the attribute of no namespace whose local name is `local_name` up
  // to date, which only the style attribute can need.
  void SynchronizeAttribute(std::u16string_view local_name) const {
    if (style_attribute_is_dirty_ && local_name == u"style") [[unlikely]] {
      SynchronizeStyleAttribute();
    }
  }
  void SynchronizeAttribute(const QualifiedName& name) const {
    if (!name.namespace_uri) {
      SynchronizeAttribute(std::u16string_view(name.local_name));
    }
  }
  // The DOM standard: an HTML element of an HTML document matches attribute
  // names in lower case.
  std::u16string AttributeNameForLookup(const std::u16string& name) const;
  // What gives the element's presentational hints calls this, where `has_hints`
  // is whether any attribute gave one. As Blink's
  // UpdatePresentationAttributeStyle(), it brings the style attribute up to
  // date if an attribute is new. Blink asks that of the attributes that can
  // give hints alone.
  void DidReadPresentationalHints(bool has_hints) const {
    if (has_hints && has_new_attributes_) {
      SynchronizeStyleAttribute();
    }
    has_new_attributes_ = false;
  }
  // The last presentational hints, if an attribute that gives any may stand for
  // an image, or else null. Blink keeps the hints until an attribute that gives
  // any is written, and so what their image has loaded. Here they stay unless
  // the image's attribute is written, or another one makes them others.
  const scoped_refptr<const CssPropertyValueSet>& HintsWithImage() const {
    return hints_with_image_;
  }
  void SetHintsWithImage(scoped_refptr<const CssPropertyValueSet> hints) const {
    hints_with_image_ = std::move(hints);
  }
  // The value of the attribute of no namespace whose local name is `name`, or
  // null, as Blink's FastGetAttribute() reads an HTML attribute.
  const std::u16string* FindAttribute(std::u16string_view name) const;
  // The value of the attribute of `name`'s local name and namespace, or null.
  const std::u16string* FindAttribute(const QualifiedName& name) const;
  // Sets the attribute of no namespace whose local name is `name`, which the
  // caller has checked, without lower-casing it, as the parser does.
  void SetAttributeWithoutValidation(std::u16string_view name,
                                     const std::u16string& value);
  // Sets the attribute of `name`'s local name and namespace, keeping the
  // prefix of one that is there, as Blink's setAttribute(QualifiedName) does
  // and the parser does for the attributes of foreign content.
  void SetAttributeWithoutValidation(const QualifiedName& name,
                                     const std::u16string& value);
  // Element::GetComputedStyle(): the style that the document's last update
  // gave, or null for an element that has no box and none in it either, as in
  // `display: none` and out of the document.
  // Document::UpdateStyleAndLayoutTree() and its like come first.
  const ComputedStyle* GetComputedStyle() const;
  // The same, also of an element in `display: none` whose style was asked for.
  const ComputedStyle* GetComputedStyleOrEnsured() const;
  // Whether that style has rules for a ::first-letter, which has a box if the
  // element's text has a letter for it.
  bool HasStyleOfFirstLetter() const;
  // Element::EnsureComputedStyle(): brings the style up to date and gives it
  // whether there is a box or not. Null out of the flat tree of a document that
  // its window shows.
  // For a `pseudo_id` it is that of a pseudo-element, as
  // StyleEngine::EnsurePseudoElementStyle() has it, or of the box of a
  // ::first-letter.
  const ComputedStyle* EnsureComputedStyle(
      PseudoId pseudo_id = kPseudoIdNone,
      std::u16string_view argument = std::u16string_view());
  // Whether its style, where that is up to date, makes no scroll container of
  // it. Its box may be older, which Blink's never is once the style is there.
  bool HasStyleWithoutScrolling() const;
  // For StyleEngine: the style of one version of the document, or null.
  const ComputedStyle* ComputedStyleOf(uint64_t version) const {
    return computed_style_version_ == version ? computed_style_.get() : nullptr;
  }
  void SetComputedStyle(scoped_refptr<const ComputedStyle> style,
                        uint64_t version);
  // Has the element get its style again, though the document has no other
  // version.
  void ClearComputedStyle();
  // The same for its pseudo-elements.
  void ClearPseudoElementStyles();
  // What StyleEngine keeps of the element to tell which styles are out of date.
  struct StyleMarks {
    // Whether the element's own is.
    bool is_outdated = false;
    // ElementAnimations::IsAnimationStyleChange(): whether that is only because
    // of what animates it.
    bool is_only_animated = false;
    // Whether the element has got a style for a change of its own that the box
    // tree has not seen yet.
    bool has_own_new_style = false;
    // Whether the element has been out of the tree since it got its style, from
    // which no transition starts then.
    bool has_left_tree = false;
    // Whether attr() in a rule has read an attribute of it.
    bool reads_attributes = false;
    // Whether a scrollbar of its box has had a style from ::-webkit-scrollbar
    // that goes by the metrics of a font.
    bool do_scrollbars_depend_on_fonts = false;
    // The versions from which on the styles of its children and those of all
    // that is in it, in the flat tree, go by something else than before.
    uint64_t children_outdated_from = 0;
    uint64_t descendants_outdated_from = 0;
  };
  StyleMarks& GetStyleMarks() { return style_marks_; }
  const StyleMarks& GetStyleMarks() const { return style_marks_; }
  // The last version that the style was brought up to date for, or 0.
  uint64_t ComputedStyleVersion() const { return computed_style_version_; }
  // The style of any version, or null.
  const scoped_refptr<const ComputedStyle>& LastComputedStyle() const {
    return computed_style_;
  }
  // The style is also that of `version`.
  void KeepComputedStyle(uint64_t version);
  // By the pseudo-element and the name in its parentheses.
  using PseudoElementStyles = std::map<std::pair<PseudoId, std::u16string>,
                                       scoped_refptr<const ComputedStyle>>;
  // Those of the element's pseudo-elements that were asked for since the
  // element got its style, by which they go.
  PseudoElementStyles& EnsurePseudoElementStyles();
  // Null for none.
  const PseudoElementStyles* GetPseudoElementStyles() const {
    return pseudo_element_styles_.get();
  }
  // The numbers of the element's own random() functions, by their names.
  std::map<std::u16string, double>& EnsureRandomBaseValues();
  // For the tree of boxes: the style that its last update built the element's
  // boxes from, or null where it found the element in `display: none` or
  // nowhere.
  const ComputedStyle* BoxStyle() const { return box_style_.get(); }
  void SetBoxStyle(scoped_refptr<const ComputedStyle> style);
  // Its pseudo-element that has a box, or that has lost it but is animated, as
  // the last update left them, or null.
  PseudoElement* GetPseudoElement(PseudoId pseudo_id) const;
  // That, or the element of the user agent's shadow tree that the
  // pseudo-element is, as ::placeholder is one, or null.
  Element* GetStyledPseudoElement(PseudoId pseudo_id) const;
  bool HasPseudoElements() const { return pseudo_elements_; }
  void SetPseudoElement(PseudoId pseudo_id, PseudoElement* pseudo_element);
  void ClearPseudoElements();
  // The effects that animate it, and its pseudo-elements that are no elements
  // here, or null if there never was one.
  ElementAnimations* GetElementAnimations() const {
    return element_animations_.Get();
  }
  ElementAnimations& EnsureElementAnimations();
  // The ResizeObservers that observe it, or null if none ever did.
  ResizeObserverData* GetResizeObserverData() const {
    return resize_observer_data_.Get();
  }
  ResizeObserverData& EnsureResizeObserverData();
  // The IntersectionObservers that observe it or have it as their root, or null
  // if none ever did.
  ElementIntersectionObserverData* GetIntersectionObserverData() const {
    return intersection_observer_data_.Get();
  }
  ElementIntersectionObserverData& EnsureIntersectionObserverData();
  // What has it skip its contents while nobody sees them, and remember its
  // size, or null if its style never asked for either.
  DisplayLockContext* GetDisplayLockContext() const {
    return display_lock_context_.Get();
  }
  DisplayLockContext& EnsureDisplayLockContext();
  // Its size as @container sees it, which its layout tells, or null.
  ContainerSize* GetContainerSize() const { return container_size_.get(); }
  ContainerSize& EnsureContainerSize();
  // For one that loses its box and may get another. The styles that went by the
  // size are made again when that has a size.
  void ForgetContainerSize();
  void ClearContainerSize();
  // What its layouts go by from frame to frame as a positioned box, or null.
  OutOfFlowData* GetOutOfFlowData() const { return out_of_flow_data_.Get(); }
  OutOfFlowData& EnsureOutOfFlowData();
  void ClearOutOfFlowData();
  // How its box goes along with its anchor's scrollers, or null for one that
  // has no default anchor.
  AnchorPositionScrollData* GetAnchorPositionScrollData() const {
    return anchor_position_scroll_data_.Get();
  }
  void EnsureAnchorPositionScrollData();
  void RemoveAnchorPositionScrollData();
  // Returns what it had, which goes on as a client of the document.
  AnchorPositionScrollData* SwapAnchorPositionScrollData(
      AnchorPositionScrollData* data);
  // What the queries that ask for its scroll-state() go by, or null for one
  // that none has asked.
  ScrollStateQuerySnapshot* GetScrollStateQuerySnapshot() const {
    return scroll_state_query_snapshot_.Get();
  }
  ScrollStateQuerySnapshot& EnsureScrollStateQuerySnapshot();
  void RemoveScrollStateQuerySnapshot();
  // Also what its scroller had for the queries, as both go in Blink where the
  // element loses its box for good.
  void ForgetScrollState();
  // ContainerQueryEvaluator::DependsOnStyle(): a style() query has been asked
  // of it. One for its name alone does not count.
  bool IsStyleContainer() const { return is_style_container_; }
  void SetIsStyleContainer() { is_style_container_ = true; }
  // The anchor that its box has without a name: the element that invoked a
  // popover, or that of a pseudo-element. Null for none.
  Element* ImplicitAnchorElement() const;
  // Whether it has been such an anchor, so that layout keeps its place.
  bool MayBeImplicitAnchor() const { return may_be_implicit_anchor_; }
  void SetMayBeImplicitAnchor();
  // What an element that loads something for its box does at
  // Element::AttachLayoutTree(), which made the element's boxes, and at
  // Element::DetachLayoutTree(), after which it has none. Neither may change
  // the tree or run a script.
  virtual void DidAttachBoxes() {}
  virtual void DidDetachBoxes() {}
  // Element::DidRecalcStyle(): the element's style was resolved again, to
  // `style`, as part of an update of the document's styles, which it may not
  // change.
  virtual void DidRecalcStyle(const ComputedStyle& style) {}
  // The style of an element of the user agent's that no rule gives, whose
  // host has its own of the engine's version, or null for one that the rules
  // style.
  virtual scoped_refptr<const ComputedStyle> CustomStyleForLayoutObject(
      StyleEngine& engine);
  // What the element itself adds to its style after the rules and the theme.
  virtual void AdjustStyle(ComputedStyleBuilder& builder) const {}

  // The inline style of an element of HTML, SVG or MathML.
  //
  // A change of the style attribute gives it one, which is the attribute's
  // text parsed. A change by script or by the library itself changes the
  // declarations, and the attribute takes their text only once something reads
  // it, so it can come after an attribute that was set later.
  //
  // The declarations, or null for none. A set never changes while someone else
  // holds it, so a holder can tell by it whether the inline style changed.
  const CssPropertyValueSet* InlineStyle() const { return inline_style_.get(); }
  // The same for script, which makes an empty set where there is none. A set
  // that script has read takes the text of a later style attribute as
  // `cssText` does, and not as the parser does.
  const CssPropertyValueSet& InlineStyleForScript();
  // Whether it can have an inline style.
  bool IsStyledElement() const;
  // The declarations to change. DidChangeInlineStyle() follows a change.
  MutableCssPropertyValueSet& InlineStyleToChange();
  void DidChangeInlineStyle();
  // Runs `change`, which changes the declarations for script and says what came
  // of it, as Blink does in a StyleAttributeMutationScope: mutation observers
  // get a record of a change, and a custom element its attributeChangedCallback
  // for each write, whether or not it changed anything.
  void ChangeInlineStyle(
      base::FunctionRef<MutableCssPropertyValueSet::SetResult()> change);
  // Blink's SetInlineStyleProperty() calls, which no policy checks: sets the
  // declarations to those of `style`, as a document of a kind builds its
  // elements' style.
  void SetInlineStyleProperties(std::u16string_view style);
  // The member of ElementCSSInlineStyle, the same object on each read.
  CSSStyleDeclaration* Style();
  // The other one, the same object on each read too.
  StylePropertyMap* AttributeStyleMap();
  // Element.computedStyleMap(), the same object on each call.
  StylePropertyMapReadOnly* ComputedStyleMap();

  // Element.pseudo(): the object of the pseudo-element that `type` names, the
  // same for as long as something holds it, or null if that has none.
  CSSPseudoElement* Pseudo(const std::u16string& type);
  // The same by the pseudo-element and the name in its parentheses.
  CSSPseudoElement* EnsureCSSPseudoElement(PseudoId pseudo_id,
                                           std::u16string_view argument);

  // Blink's SetAttributeWithValidation(): sets the value of `attribute`, a
  // node of this element's, to what Trusted Types give for `value`, unless
  // the check, which may run script, took the node away.
  void SetAttributeWithValidation(Attr& attribute,
                                  const std::u16string& value,
                                  bindings::ExceptionState& exception_state);
  // Removes the attribute of `name`'s local name and namespace, if any.
  void RemoveAttribute(const QualifiedName& name);
  // The node of the attribute of `name`'s local name and namespace, the same
  // one for as long as the attribute is there, as Blink's EnsureAttr().
  Attr* EnsureAttr(const QualifiedName& name);
  // Removes the attribute that `name` or the qualified name `name` finds, and
  // gives its node, which keeps its value, or null if there is none, as
  // Blink's DetachAttribute() does for removeNamedItemNS() and
  // removeNamedItem().
  Attr* DetachAttribute(const QualifiedName& name);
  Attr* DetachAttributeByQualifiedName(const std::u16string& name);
  // The DOM standard's "locate a namespace prefix" and "locate a namespace",
  // as Blink's Element::LocateNamespacePrefix() and Node::lookupNamespaceURI()
  // run them on an element.
  std::optional<std::u16string> LocateNamespacePrefix(
      const std::u16string& namespace_uri) const;
  std::optional<std::u16string> LocateNamespace(
      const std::optional<std::u16string>& prefix) const;
  // Whether it is an element of the HTML namespace.
  bool IsHTMLElement() const;
  // Whether it is an HTML element whose local name is `name`.
  bool HasHTMLTagName(std::u16string_view name) const {
    return IsHTMLElement() && tag_name_.local_name == name;
  }
  // Whether the box of this replaced element takes its `overflow`.
  bool IsReplacedElementRespectingCSSOverflow() const;
  // Blink's SetSynchronizedLazyAttribute(): sets the attribute `name` to
  // `value` as an SVG animated value writes back what a page set, with no
  // record for mutation observers.
  void SetSynchronizedLazyAttribute(const QualifiedName& name,
                                    const std::u16string& value);
  // The same for a value that is null, such as an empty SVG list's, which
  // removes the attribute.
  void RemoveSynchronizedLazyAttribute(const QualifiedName& name);
  // Its shadow root, open, closed or the user agent's, or null. What a script
  // sees goes by AuthorShadowRoot() or OpenShadowRoot() instead.
  ShadowRoot* GetShadowRoot() const { return shadow_root_.Get(); }
  // The same, but null for the user agent's.
  ShadowRoot* AuthorShadowRoot() const;
  // The same of an element that no page can attach a shadow root to.
  ShadowRoot* UserAgentShadowRoot() const;
  // Attaches the user agent's shadow root, with nothing in it, unless the
  // element has it.
  ShadowRoot& EnsureUserAgentShadowRoot();
  // The slot in that shadow tree that takes `child`, a slottable child of this,
  // as Blink's ManuallyAssignSlots() assigns it, or null.
  virtual HTMLSlotElement* UserAgentSlotFor(const Node& child) const;
  // Makes that tree if it is to have one, and brings it up to date, for an
  // element that Document::ScheduleShadowTreeUpdate() took.
  virtual void UpdateUserAgentShadowTree() {}
  // The name by which a rule outside finds an element in the user agent's
  // shadow tree, such as "-webkit-input-placeholder", or an empty string.
  std::u16string_view ShadowPseudoId() const;
  void SetShadowPseudoId(const std::u16string& id);
  // With ShadowRootReferenceTarget, the element of its shadow root that the
  // root's reference target names by ID, or that element's own target in
  // turn, which stands for it where an attribute such as for or form names
  // it, as Blink's GetShadowReferenceTarget() gives it, or null; and as
  // GetShadowReferenceTargetOrSelf() gives it, the element itself without a
  // reference target, or null for one that names no element.
  Element* GetShadowReferenceTarget() const;
  Element* GetShadowReferenceTargetOrSelf();
  // Whether attachShadow() may attach a shadow root to it: an element of a
  // valid custom element name or of one of the HTML Standard's names, of the
  // HTML namespace only while the Page has ShadowRootNamespaceCheck, as
  // Blink's CanAttachShadowRoot().
  bool CanAttachShadowRoot() const;
  // Whether its custom element definition's disabledFeatures holds "shadow",
  // which attaching a shadow root refuses.
  bool ShadowDisabledByDefinition() const;
  // Blink's AttachShadowRootInternal(): attaches a new shadow root, or
  // empties the declarative one that it has and returns it.
  ShadowRoot& AttachShadowRootInternal(
      ShadowRootMode mode,
      bool delegates_focus,
      SlotAssignmentMode slotting,
      RegistryAssignment registry_assignment,
      mitto::CustomElementRegistry* registry,
      bool serializable,
      bool clonable,
      const std::optional<std::u16string>& reference_target);
  // Parses `html` as a fragment for `context` and returns its nodes, with no
  // parent. Throws for a document that is not HTML.
  NodeVector ParseFragment(const std::u16string& html,
                           Element& context,
                           bindings::ExceptionState& exception_state);
  // The same with the custom element registry that the fragment's elements
  // take, where the context's is not the one: a shadow root's for its
  // markup, as Blink's FragmentParserConfig gives it.
  NodeVector ParseFragment(const std::u16string& html,
                           Element& context,
                           mitto::CustomElementRegistry* registry,
                           bindings::ExceptionState& exception_state);
  // The same with the options that a default policy's createParserOptions()
  // vetted for innerHTML, outerHTML or insertAdjacentHTML(), which Blink's
  // SetInnerHTMLInternal() parses with: their Sanitizer, unsafe, and their
  // runScripts.
  NodeVector ParseFragment(const std::u16string& html,
                           Element& context,
                           mitto::CustomElementRegistry* registry,
                           const HtmlSettingOptions& settings,
                           bindings::ExceptionState& exception_state);
  // Blink's AttachDeclarativeShadowRoot(): attaches the shadow root that the
  // parser's template with a shadowrootmode of `mode` declares, and returns
  // whether it did. One that cannot attach, such as a second, logs Blink's
  // error in the console and attaches nothing, and the parser keeps the
  // template as an ordinary one.
  bool AttachDeclarativeShadowRoot(
      std::u16string_view mode,
      bool delegates_focus,
      SlotAssignmentMode slotting,
      bool serializable,
      bool clonable,
      const std::optional<std::u16string>& reference_target,
      bool waiting_for_scoped_registry);
  // Gives `copy`, a copy of this element, a copy of its shadow root and of
  // the shadow root's tree if the shadow root is clonable, as Blink's
  // Element::Clone() does.
  void CloneShadowRootInto(Element& copy) const;
  // The registry of an element of no registry that Node::CloneInto() copies,
  // which importNode()'s options give, as Blink passes Clone()'s
  // fallback_registry: CloneWithoutChildren() reads the innermost scope's,
  // whose copy it makes, and else none.
  class CloneFallbackRegistryScope {
    STACK_ALLOCATED();

   public:
    explicit CloneFallbackRegistryScope(mitto::CustomElementRegistry* fallback);
    CloneFallbackRegistryScope(const CloneFallbackRegistryScope&) = delete;
    CloneFallbackRegistryScope& operator=(const CloneFallbackRegistryScope&) =
        delete;
    ~CloneFallbackRegistryScope();

    static mitto::CustomElementRegistry* Current();

   private:
    const cppgc::Persistent<mitto::CustomElementRegistry> fallback_;
    CloneFallbackRegistryScope* const outer_;
  };

  // Called once the attribute `name` has changed from `old_value` to
  // `new_value`, null for none, through the DOM and the parser alike, as
  // Blink's Element::AttributeChanged() is. An element whose tabindex changes
  // loses the focus if it can't have it any more.
  virtual void AttributeChanged(const QualifiedName& name,
                                const std::u16string* old_value,
                                const std::u16string* new_value);

  // Blink's element reflection, of an attribute that
  // IsElementReflectionAttribute() lists, such as commandfor or
  // aria-activedescendant: the element that a page set, while it is in a tree
  // of this element's, or else the first that the attribute names by ID in
  // this element's tree, connected or not. A change of the attribute forgets
  // the element that a page set, and setting one sets the attribute to "".
  Element* GetElementAttribute(std::u16string_view name) const;
  void SetElementAttribute(std::u16string_view name, Element* element);
  // The same for one that names several, as Blink's
  // GetAttrAssociatedElements(): none without the attribute.
  std::optional<HeapValueVector<cppgc::Member<Element>>>
  GetAttrAssociatedElements(std::u16string_view name) const;
  // GetElementArrayAttribute(): them as a frozen array, the same array while
  // they stay the same, or null without the attribute.
  v8::Local<v8::Value> GetElementArrayAttribute(std::u16string_view name);
  void SetElementArrayAttribute(
      std::u16string_view name,
      const std::optional<std::vector<Element*>>& elements);

  // The members of AriaRelationshipAttributes.
  Element* AriaActiveDescendantElement() const {
    return GetElementAttribute(u"aria-activedescendant");
  }
  void SetAriaActiveDescendantElement(Element* element) {
    SetElementAttribute(u"aria-activedescendant", element);
  }
  v8::Local<v8::Value> AriaActionsElements() {
    return GetElementArrayAttribute(u"aria-actions");
  }
  void SetAriaActionsElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-actions", elements);
  }
  v8::Local<v8::Value> AriaControlsElements() {
    return GetElementArrayAttribute(u"aria-controls");
  }
  void SetAriaControlsElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-controls", elements);
  }
  v8::Local<v8::Value> AriaDescribedByElements() {
    return GetElementArrayAttribute(u"aria-describedby");
  }
  void SetAriaDescribedByElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-describedby", elements);
  }
  v8::Local<v8::Value> AriaDetailsElements() {
    return GetElementArrayAttribute(u"aria-details");
  }
  void SetAriaDetailsElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-details", elements);
  }
  v8::Local<v8::Value> AriaErrorMessageElements() {
    return GetElementArrayAttribute(u"aria-errormessage");
  }
  void SetAriaErrorMessageElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-errormessage", elements);
  }
  v8::Local<v8::Value> AriaFlowToElements() {
    return GetElementArrayAttribute(u"aria-flowto");
  }
  void SetAriaFlowToElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-flowto", elements);
  }
  v8::Local<v8::Value> AriaLabelledByElements() {
    return GetElementArrayAttribute(u"aria-labelledby");
  }
  void SetAriaLabelledByElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-labelledby", elements);
  }

  // Blink's NamedItemType: which of its name and ID an element of an HTML
  // document's tree adds to the document's named items, which document[name]
  // finds: the name, the name or the ID, or the ID only while the element has
  // a name too.
  enum class NamedItemType { kNone, kName, kNameOrId, kNameOrIdWithName };
  virtual NamedItemType GetNamedItemType() const;

  // Node's. An element that enters or leaves a document's tree adds its ID,
  // and its named items, to the document or removes them.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  // The elements that a move takes the focus out of no longer match
  // :focus-within, and those that it takes it into do, as the move skips the
  // steps of removal and insertion that would.
  void MovedFrom(Node& old_parent) override;

  // Blink's IsFinishedParsingChildren(): whether the parser has put in all of
  // the element's children, as one that no parser made always has. The HTML
  // and XML parsers call BeginParsingChildren() on each element that they
  // insert, the first once it is in its parent, the second before, and
  // FinishParsingChildren() as it leaves their stack of open elements, or at
  // once for one that the HTML parser inserts closed.
  bool IsFinishedParsingChildren() const { return finished_parsing_children_; }
  void BeginParsingChildren() { finished_parsing_children_ = false; }
  // Element::FinishParsingChildren(), as every element has it, which the
  // parsers call beside an element's own, if it has one.
  void FinishParsingChildren();
  // Element::DidFinishParsingChildren(), once the parser has put in all of
  // the children, or a patch has: a link of rel=expect that waits for the
  // element's ID waits no more.
  void DidFinishParsingChildren();
  // Blink's HideNonce(), which an HTML, SVG or MathML element runs as it goes
  // into a tree, and the parser once it has added attributes to one: the nonce
  // content attribute becomes "" in a document that has a window and whose
  // response delivered a Content Security Policy, while the element keeps its
  // nonce, but for a move.
  void HideNonce();

  // Blink's CloneWithoutChildren(), a copy for an edit: unlike cloneNode(), it
  // leaves a clonable shadow tree out.
  Element& CloneWithoutChildren() const;

 protected:
  // What an override of Blink's FinishParsingChildren() does after
  // Element's, as HTMLAnchorElementBase's does.
  virtual void AfterFinishParsingChildren() {}
  // Blink's ProcessElementRenderBlocking(): a link of rel=expect that waits
  // for `id_or_name`, the element's ID or an anchor's name, null for none,
  // waits no more, once the parser has put in all of the element's children,
  // if it is connected.
  void ProcessElementRenderBlocking(const std::u16string* id_or_name);

  // Node's: a copy of the registry that Blink's Element::Clone() gives it,
  // its own or the clone's fallback (CloneFallbackRegistryScope), a
  // window's becoming the effective global registry of `document`.
  Node* CloneWithoutChildren(Document& document) const override;
  // Called on a copy once CloneWithoutChildren() has copied the attributes,
  // which Blink's CloneAttributesFrom() passes through AttributeChanged().
  // Elements whose event handler content attributes set handlers replay them.
  virtual void DidCloneAttributes() {}
  // The nodes of its attributes move with it, as Blink's
  // Element::DidMoveToNewDocument() adopts them.
  void DidMoveToNewDocument(Document& old_document) override;
  // The one call after each change of the inline style, but for a copy's.
  // `is_attribute_behind` is whether the style attribute has yet to take it,
  // as after Blink's InvalidateStyleAttribute().
  virtual void InlineStyleChanged(bool is_attribute_behind);

 private:
  // The index of the first attribute whose qualified name is `name`, as
  // Blink's AttributeCollection::FindHinted() finds it: an attribute without
  // a prefix by its local name, which is compared with `lowered`, the name in
  // lower case where AttributeNameForLookup() says so, then one with a prefix
  // by "prefix:local", which is compared with `name` as it is.
  std::optional<size_t> FindAttributeIndexHinted(
      std::u16string_view name,
      std::u16string_view lowered) const;
  std::optional<size_t> FindAttributeIndex(const QualifiedName& name) const;
  // `index` if it still finds the attribute of `name`'s local name and
  // namespace, or else that attribute's index found again, as Blink's
  // ValidateAttributeIndex() does after a check of Trusted Types, whose
  // default policy may have changed the attributes.
  std::optional<size_t> ValidateAttributeIndex(std::optional<size_t> index,
                                               const QualifiedName& name) const;
  // Every change to the attributes goes through these, as through Blink's
  // AppendAttributeInternal(), SetAttributeInternal() and
  // RemoveAttributeInternal().
  // `record` is false only for Blink's kBySynchronizationOfLazyAttribute,
  // which makes no record for observers.
  void AppendAttributeInternal(const QualifiedName& name,
                               const std::u16string& value,
                               bool record = true);
  void SetAttributeValueInternal(size_t index,
                                 const std::u16string& value,
                                 bool record = true);
  // Detaches the attribute's node too, which keeps its value.
  void RemoveAttributeInternal(size_t index, bool record = true);
  // Blink's UpdateName() and UpdateId(), for a change of the name or ID
  // attribute of no namespace from `old_value` to `new_value`, null for none,
  // of an element in its document's tree, which counts its IDs and named
  // items. The callers check that it is in the tree, or was, for one that
  // has just left it.
  // Blink's UpdateFocusgroup(): parses the focusgroup attribute's value,
  // `input`, null for none, and UpdateFocusgroupInShadowRootIfNeeded(): the
  // same for the elements of its shadow tree, which a tree of their own
  // parsed before the host's was in one, as their insertion is.
  void UpdateFocusgroup(const std::u16string* input);
  void UpdateFocusgroupInShadowRootIfNeeded();
  // EnqueueAutofocus() of Element::InsertedInto(): an element with autofocus
  // that went into a document of a window becomes a candidate of the
  // top-level document, unless a sandbox without allow-scripts, or a frame
  // around whose origin is not the top-level frame's, stops it, which the
  // console says.
  void EnqueueAutofocus();
  void UpdateName(const std::u16string* old_value,
                  const std::u16string* new_value);
  void UpdateId(const std::u16string* old_value,
                const std::u16string* new_value);
  // Element::AttributeChanged() for an ID that changes to `new_value`, null
  // for none: a link of rel=expect that waits for it waits no more, in ASCII
  // lowercase in quirks mode for one with an upper-case letter, as Blink
  // passes the ID that style resolution uses, and then for the ID as it is,
  // once the parser has put in all of the element's children.
  void IdChangedForRenderBlocking(const std::u16string* new_value);
  // UpdateNamedItemRegistration() and UpdateIdNamedItemRegistration().
  void UpdateNamedItemRegistration(NamedItemType type,
                                   const std::u16string* old_name,
                                   const std::u16string* new_name);
  void UpdateIdNamedItemRegistration(NamedItemType type,
                                     const std::u16string* old_id,
                                     const std::u16string* new_id);
  // The node of the attribute of `name`'s local name and namespace, if any.
  Attr* AttrIfExists(const QualifiedName& name) const;
  // Blink's DetachAttribute(): the node of the attribute at `index`, made if
  // there is none, after the attribute goes.
  Attr* DetachAttributeAt(size_t index);
  // Blink's InsertAdjacent(): inserts `node` where `where` says, and returns
  // it, or null if it went nowhere.
  Node* InsertAdjacent(const std::u16string& where,
                       Node* node,
                       bindings::ExceptionState& exception_state);

  // Replaces the children, or a template's contents, with `nodes`, which have
  // no parent, in one record, as Blink's ReplaceChildrenWithFragment().
  void ReplaceChildrenWithNodes(const NodeVector& nodes);
  // Blink's SetInnerHTMLInternal() of setHTML() (`safe`) and setHTMLUnsafe().
  void SetHTMLInternal(const std::u16string& html,
                       bool safe,
                       const HtmlSettingOptions& options,
                       bindings::ExceptionState& exception_state);

  // HTMLElement::OnNonceAttrChanged(), for an element of any namespace that
  // has the mixin.
  void UpdateNonce(const QualifiedName& name, const std::u16string* value);
  // SynchronizeContentAttributeAndElementReference(): forgets the elements
  // set for `name` if IsElementReflectionAttribute() lists it.
  void ForgetExplicitlySetElements(const QualifiedName& name);
  // Has the document hear of its first animation
  // (Document::StyleAnimationUse()) before a style attribute with it changes
  // from `old_value`, null for none, to `value`.
  void FindAnimationIn(const QualifiedName& name,
                       const std::u16string* old_value,
                       const std::u16string& value);
  // Blink's StyleAttributeChanged() for a style attribute of no namespace that
  // the parser or a script changes from `old_value` to `value`, each null for
  // none: the element's inline style becomes the value's, unless a policy of
  // its execution context refuses that.
  void StyleAttributeChanged(const QualifiedName& name,
                             const std::u16string* old_value,
                             const std::u16string* value);
  // `reports_violation` is whether a policy that refuses it reports that.
  bool IsStyleAttributeChangeAllowed(const std::u16string& value,
                                     bool reports_violation);
  void SetInlineStyleFromString(const std::u16string& value);
  // The mode that its inline style parses in.
  CssParserMode InlineStyleMode() const;
  // The inline style of a copy of `other`, whose attributes the copy has.
  void CloneInlineStyleFrom(const Element& other);
  void ClearInlineStyle();
  // Brings the style attribute up to date with the inline style.
  void SynchronizeStyleAttribute() const {
    if (style_attribute_is_dirty_) [[unlikely]] {
      SynchronizeStyleAttributeInternal();
    }
  }
  void SynchronizeStyleAttributeInternal() const;
  // removeAttribute() of a style attribute that was never written.
  void RemoveAllInlineStyleProperties();

  void ForgetElementsSetFor(std::u16string_view name);

  QualifiedName tag_name_;
  // Mutable, as a read writes the style attribute.
  mutable std::vector<Attribute> attributes_;
  // Mutable, as a copy makes the declarations those of both.
  mutable scoped_refptr<const CssPropertyValueSet> inline_style_;
  mutable scoped_refptr<const CssPropertyValueSet> hints_with_image_;
  // `inline_style_` if script has read it since the style attribute gave it, or
  // else null.
  mutable raw_ptr<MutableCssPropertyValueSet> mutable_inline_style_ = nullptr;
  // Whether the style attribute has yet to take the text of `inline_style_`.
  mutable bool style_attribute_is_dirty_ = false;
  // Whether an attribute but the style one changed since the presentational
  // hints were read.
  mutable bool has_new_attributes_ = false;
  // Whether the attributes and the inline style are as the parser gave them, or
  // as they were when a copy came of them, like those of Blink's
  // ShareableElementData. Mutable, as a copy makes them so.
  mutable bool has_shareable_data_ = false;
  std::optional<std::u16string> is_value_;
  CustomElementState custom_element_state_ = CustomElementState::kUncustomized;
  cppgc::Member<CustomElementDefinition> custom_element_definition_;
  cppgc::Member<CustomElementReactionQueue> reaction_queue_;
  cppgc::WeakMember<mitto::CustomElementRegistry> upgrade_candidate_of_;
  // The registry that it keeps, and whether it keeps one, null being none.
  cppgc::Member<mitto::CustomElementRegistry> custom_element_registry_;
  bool keeps_custom_element_registry_ = false;
  std::optional<std::u16string> nonce_;
  bool has_duplicate_attribute_ = false;
  bool finished_parsing_children_ = true;
  bool may_be_implicit_anchor_ = false;
  // Those of Blink's UserActionElementSet.
  bool is_focused_ = false;
  bool has_focus_within_ = false;
  bool is_active_ = false;
  bool in_active_chain_ = false;
  bool is_hovered_ = false;
  bool has_undo_stack_ = false;
  bool has_been_explicitly_scrolled_ = false;
  bool is_style_container_ = false;
  // 0 until something asks for it.
  uint32_t snap_area_id_ = 0;
  FocusgroupData focusgroup_data_;
  cppgc::WeakMember<Element> focusgroup_last_focused_;
  // The nodes of the attributes that a page has asked for, as Blink's
  // AttrNodeList.
  HeapVector<Attr> attr_nodes_;
  // Element reflection's elements that a page set for `name`, which a change
  // of an attribute that IsElementReflectionAttribute() lists forgets.
  HeapVector<ExplicitlySetAttrElement> explicitly_set_attr_elements_;
  HeapVector<CachedAttrAssociatedElements> cached_attr_associated_elements_;
  HeapVector<DOMTokenList> token_lists_;
  cppgc::Member<NamedNodeMap> attribute_map_;
  cppgc::Member<DOMTokenList> class_list_;
  cppgc::Member<DOMTokenList> part_;
  cppgc::Member<DOMStringMap> dataset_;
  cppgc::Member<InlineCSSStyleDeclaration> style_;
  cppgc::Member<InlineStylePropertyMap> attribute_style_map_;
  // Null until a page asks for one.
  cppgc::Member<ComputedStyleMaps> computed_style_maps_;
  // What pseudo() gave, but for what is in ::view-transition, which that has.
  WeakHeapVector<CSSPseudoElement> css_pseudo_elements_;
  cppgc::Member<ShadowRoot> shadow_root_;

  scoped_refptr<const ComputedStyle> computed_style_;
  // The StyleEngine::Version() that `computed_style_` is of.
  uint64_t computed_style_version_ = 0;
  StyleMarks style_marks_;
  std::unique_ptr<PseudoElementStyles> pseudo_element_styles_;
  scoped_refptr<const ComputedStyle> box_style_;
  cppgc::Member<PseudoElementData> pseudo_elements_;
  cppgc::Member<ElementAnimations> element_animations_;
  cppgc::Member<ResizeObserverData> resize_observer_data_;
  cppgc::Member<ElementIntersectionObserverData> intersection_observer_data_;
  cppgc::Member<DisplayLockContext> display_lock_context_;
  std::unique_ptr<ContainerSize> container_size_;
  cppgc::Member<OutOfFlowData> out_of_flow_data_;
  cppgc::Member<AnchorPositionScrollData> anchor_position_scroll_data_;
  cppgc::Member<ScrollStateQuerySnapshot> scroll_state_query_snapshot_;
  gfx::Vector2dF saved_layer_scroll_offset_;
  // Null until a random() of the element's own asks for a value.
  std::unique_ptr<std::map<std::u16string, double>> random_base_values_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_H_
