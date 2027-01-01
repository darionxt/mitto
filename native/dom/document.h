// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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
// Copyright 2023 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006, 2007, 2008, 2009, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) Research In Motion Limited 2009. All rights reserved.
// Copyright (C) 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The DOM's Document: the root of a tree, its doctype and element, and the
// factory of its nodes.
//
// A Page's window has one, about:blank's until its Session loads one, and a
// page can make more, which have no window. A document is an HTML document or
// not, as `new Document()` makes one, which decides how its elements' names
// read and which namespace createElement() puts an element in.
//
// Upstream: third_party/blink/renderer/core/dom/document.h
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/css/style_engine.cc
// Upstream: third_party/blink/renderer/core/loader/frame_loader.h
// Upstream: third_party/blink/renderer/modules/storage_access/document_storage_access.cc
// Upstream: third_party/blink/renderer/platform/weborigin/security_origin.cc
// Upstream: services/network/public/cpp/cors/origin_access_entry.cc

#ifndef MITTO_DOM_DOCUMENT_H_
#define MITTO_DOM_DOCUMENT_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/enum_set.h"
#include "base/functional/callback.h"
#include "base/functional/function_ref.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/scoped_refptr.h"
#include "base/time/time.h"
#include "base/unguessable_token.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/content_security_policy.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/dom/animation/animation_clock.h"
#include "mitto/dom/document_parser.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_collection.h"
#include "mitto/dom/inline_style_sheet_cache.h"
#include "mitto/dom/markup_position.h"
#include "mitto/dom/node.h"
#include "mitto/dom/permissions_policy_state.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/style/system_colors.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace cppgc {
class LivenessBroker;
}  // namespace cppgc

namespace mitto {

namespace bindings {
class ObservableArray;
}  // namespace bindings

class AdoptedStyleSheetList;
class Animation;
class AttachedTraversals;
class PluginUpdates;
class Attr;
class BoxTree;
class CDATASection;
class CaretPosition;
class CssImageNames;
class CssParserContext;
class CSSStyleSheet;
class Comment;
class ComputedStyle;
class CacheStorageHost;
class ContentSecurityPolicy;
class IndexedDbHost;
class StorageBucketHost;
class CookieJar;
class DOMImplementation;
class DisplayLockDocumentState;
class DocumentAnimations;
class DocumentFragment;
class ResourceFetcher;
class CustomElementRegistry;
class DocumentLoadTiming;
class DocumentScriptRunner;
class DocumentTimeline;
class DocumentType;
class DocumentViewTransitions;
class Editor;
class Element;
class ElementFragmentAnchor;
class Event;
class EventHandler;
class FontFaceSet;
class FrameScrolling;
class FrameSelection;
class HTMLAllCollection;
class HTMLDialogElement;
class HTMLElement;
class HTMLFrameOwnerElement;
class HTMLHeadElement;
class HTMLImageElement;
class HTMLInputElement;
class HTMLScriptElement;
class HitTestRequest;
class HttpRefreshScheduler;
class IdTargetObserverRegistry;
class LayoutShiftTracker;
class LayoutView;
class LazyLoadMediaObserver;
class Location;
class MediaQueryMatcher;
class NavigationScroll;
class NodeIterator;
class PaintTiming;
class PermissionsPolicy;
class PostLayoutSnapshotClient;
class ProcessingInstruction;
class PropertyRegistry;
class Range;
class RenderBlockingResourceManager;
class ResizeObserver;
class SVGSVGElement;
class SVGUseElement;
class ScopedStyleResolver;
class Selection;
class StyleEngine;
class StyleImages;
class StyleSheetList;
class Text;
class TransformSource;
class TreeWalker;
class TrustedHTMLParserOptions;
class ViewTransition;
class Window;
class XPathExpression;
class XPathResult;
class WindowTasks;
struct MediaValues;
struct PageStart;
struct StreamingSanitizer;

// Why a frame updates the boxes of a document that no script has read since.
// Blink does it in every frame, to paint them. Here only a document with one of
// these does, so that a page pays for nothing that it cannot see. Where a
// reason takes layout too, NeedsLayoutFor() in document.cc says so.
enum class LayoutReason {
  // An object or embed element or an image button, which loads what it names
  // once it has a box.
  kPluginElements,
  // A document whose CSS names an image, which loads once a style with it is
  // that of an element.
  kStyleImages,
  // A document with a face that names a font, which loads once text that is
  // laid out has the face.
  kFontFaces,
  // An element that has the focus, which loses it once it can't have it any
  // more, as each of Blink's layouts checks.
  kFocusedElement,
  // A navigation is to scroll the viewport, to the part that the URL's fragment
  // indicates or to where the entry was, and may do so again until the document
  // has loaded.
  kNavigationScroll,
  // A positioned box with position-try-fallbacks, of which what fits at a frame
  // counts from then on.
  kPositionFallbacks,
  // A document whose CSS has scroll containers snap to what is in them, or
  // start at something, which each layout may do.
  kScrollSnapping,
  // Something goes by a state of the boxes that each frame finds after its
  // layout, such as how far the scrollers around an anchor are scrolled, or
  // some CSS may have it do so.
  kPostLayoutSnapshots,
  // Something is scrolled, which goes back once its content reaches less far.
  kScrollOffsets,
  // A lazy video without a poster, whose box keeps its size when a script sets
  // one later, as that poster only waits.
  kLazyVideos,
  // Someone listens for `resize`, or for the change of a media query that goes
  // by the viewport: that of a frame's window, which goes by the box of the
  // frame's element, or that of a visual viewport, which scrollbars that come
  // or go cause too.
  kResize,
  // The same in a frame of the document, whose layout gives that frame its
  // size, also while the frame's own document does not render yet.
  kSizesOfFrames,
  // A ResizeObserver observes an element of the document.
  kResizeObservers,
  // An IntersectionObserver observes an element of the document or of a frame
  // in it, which a layout or a scroll can move into its root or out.
  kIntersectionObservers,
  // A frame in the document, or one in that, listens for the change of a media
  // query, whose answer can go by the style of the element that holds it, or
  // the document's own queries are to be answered again.
  kMediaQueriesOfFrames,
  // Styles that can start an animation, whose events and times scripts see.
  kAnimations,
  // An image loads, whose request goes on with a higher priority once a layout
  // finds it in the view.
  kLoadingImages,
  // A <use> of an element in another file, which came, and which loads the
  // images of its copy.
  kUseShadowTrees,
  // What a frame paints is to have entries in the performance timeline.
  kPaintTiming,
  // A script has asked for what a frame shifts from where it was in the last.
  kLayoutShift,
  // A document whose CSS has elements skip their contents while nobody sees
  // them, or remember their size.
  kDisplayLocks,
  kMinValue = kPluginElements,
  kMaxValue = kDisplayLocks,
};

// Document::TopLayerReason: what an element is in the top layer as.
enum class TopLayerReason { kDialog, kPopover };

// The types of the events of CSS animations and transitions that some node
// listens to, or did once. No others are made.
enum class AnimationListener {
  kAnimationStart,
  kAnimationEnd,
  kAnimationIteration,
  kAnimationCancel,
  kTransitionRun,
  kTransitionStart,
  kTransitionEnd,
  kTransitionCancel,
  kMinValue = kAnimationStart,
  kMaxValue = kTransitionCancel,
};

class Document : public Node {
 public:
  // The document's mode, which its doctype decides as the HTML Standard says.
  enum class CompatibilityMode {
    kNoQuirks,
    kQuirks,
    kLimitedQuirks,
  };

  // The HTML Standard's current document readiness, which readyState gives.
  enum class Readiness {
    kLoading,
    kInteractive,
    kComplete,
  };

  // Blink's ParsingState: whether a parser loads the document, and whether
  // DOMContentLoaded is being dispatched once it has finished.
  enum class ParsingState {
    kParsing,
    kInDOMContentLoaded,
    kFinishedParsing,
  };

  // Blink's LoadEventProgress: how far the document is through its load event
  // and, once a navigation leaves it, through being unloaded.
  enum class LoadEventProgress {
    kLoadEventNotRun,
    kLoadEventInProgress,
    kLoadEventCompleted,
    kBeforeUnloadEventInProgress,
    kBeforeUnloadEventHandled,
    kPageHideInProgress,
    kUnloadVisibilityChangeInProgress,
    kUnloadEventInProgress,
    kUnloadEventHandled,
  };
  // Blink's PageDismissalType: which of the events of a page that is left is
  // being dispatched, if any.
  enum class PageDismissalType {
    kNoDismissal,
    kBeforeUnloadDismissal,
    kPageHideDismissal,
    kUnloadVisibilityChangeDismissal,
    kUnloadDismissal,
  };

  // new Document(): an XML document, which is not an HTML document.
  static Document* Create();
  // An HTML document at about:blank, an HTMLDocument.
  static Document* CreateHTML();
  // Document.parseHTMLUnsafe() and parseHTML(): an HTML document at
  // about:blank, of the current window's origin and of no window, made of
  // `html` with its declarative shadow roots, as Blink's parseHTMLInternal()
  // makes it, sanitized as the options say (dom_parser.cc).
  static Document* ParseHTMLUnsafe(const bindings::TrustedString& html,
                                   bindings::ExceptionState& exception_state);
  static Document* ParseHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::ParseHTMLUnsafeOptions& options,
      bindings::ExceptionState& exception_state);
  static Document* ParseHTMLUnsafe(const bindings::TrustedString& html,
                                   TrustedHTMLParserOptions* options,
                                   bindings::ExceptionState& exception_state);
  static Document* ParseHTML(const std::u16string& html,
                             const bindings::SetHTMLOptions& options,
                             bindings::ExceptionState& exception_state);

  explicit Document(bool is_html);
  ~Document() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string UrlForBinding() const { return url_; }
  // The same, borrowed, for a caller that may not need a copy.
  const std::u16string& url() const { return url_; }
  // The scheme of the document's URL, read without parsing the rest, which
  // for a data: URL is its whole document.
  std::u16string_view UrlScheme() const;
  // The origin of the document's URL, serialized, which a sandbox's message
  // gives in place of the document's opaque one: worked out once for each
  // URL, as Blink's KURL is parsed once, since a script may refuse itself
  // reads of other windows in a loop, and a URL may hold a whole document.
  const std::u16string& UrlOrigin() const;
  std::u16string CompatMode() const;
  // The name of the document's encoding, which charset and inputEncoding give
  // too.
  std::u16string CharacterSet() const;
  std::u16string ContentType() const { return content_type_; }
  // xmlEncoding, xmlVersion and xmlStandalone, which the XML parser sets from
  // an XML declaration, as Blink's Document holds them: no encoding, and a
  // version that is null for an HTML document and "1.0" for any other. Only
  // "1.0" can be set, as Blink's XMLDocumentParser::SupportsXMLVersion()
  // says.
  const std::optional<std::u16string>& XmlEncoding() const {
    return xml_encoding_;
  }
  const std::optional<std::u16string>& XmlVersion() const {
    return xml_version_;
  }
  void SetXmlVersion(const std::optional<std::u16string>& version,
                     bindings::ExceptionState& exception_state);
  bool XmlStandalone() const {
    return xml_standalone_ == StandaloneStatus::kStandalone;
  }
  void SetXmlStandalone(bool standalone,
                        bindings::ExceptionState& exception_state);
  DocumentType* Doctype() const;
  Element* DocumentElement() const { return FirstElementChild(); }
  // SVG's rootElement: the document's element if it is an svg element of
  // SVG's namespace, as Blink's SVGDocumentExtensions::rootElement() has it.
  SVGSVGElement* RootElement() const;
  std::u16string Title() const;
  void SetTitle(const std::u16string& title);
  // The html element's dir, "" for a document element that is not one.
  std::u16string Dir() const;
  void SetDir(const std::u16string& dir);
  // The body's text, bgcolor, link, vlink and alink attributes, a frameset's
  // too, as Blink's legacy color attributes read and write them.
  std::u16string FgColor() const { return BodyAttribute(u"text"); }
  void SetFgColor(const std::u16string& color) {
    SetBodyAttribute(u"text", color);
  }
  std::u16string BgColor() const { return BodyAttribute(u"bgcolor"); }
  void SetBgColor(const std::u16string& color) {
    SetBodyAttribute(u"bgcolor", color);
  }
  std::u16string LinkColor() const { return BodyAttribute(u"link"); }
  void SetLinkColor(const std::u16string& color) {
    SetBodyAttribute(u"link", color);
  }
  std::u16string VlinkColor() const { return BodyAttribute(u"vlink"); }
  void SetVlinkColor(const std::u16string& color) {
    SetBodyAttribute(u"vlink", color);
  }
  std::u16string AlinkColor() const { return BodyAttribute(u"alink"); }
  void SetAlinkColor(const std::u16string& color) {
    SetBodyAttribute(u"alink", color);
  }
  HTMLElement* Body() const;
  // The first body element in the root element of an HTML document, or null. A
  // frameset is none.
  Element* FirstBodyElement() const;
  // Blink's setBody(): a body or frameset element takes the place of the
  // body, or goes at the end of the document element, with its checks.
  void SetBody(HTMLElement* body, bindings::ExceptionState& exception_state);
  HTMLHeadElement* Head() const;
  Window* DefaultView() const { return window_.Get(); }
  // The window of its execution context, which for a document of no window is
  // the one that made it, or null if none did.
  Window* ContextWindow() const {
    return window_ ? window_.Get() : creator_.Get();
  }
  // The window of its execution context while that is live, as Blink's
  // GetExecutionContext() gives it: its window until the window loses its
  // frame, as Document::Shutdown() clears it, which the standalone program's
  // window, of no frame from the start, never does, and for a document of no
  // window the one that made it.
  Window* ExecutionContextWindow() const;
  // The tasks that the document's elements queue theirs in, as Blink's
  // GetTaskRunner(): its window's, or for a document of no window, such as
  // one that createHTMLDocument() made, the current window's, as such a
  // document of Blink shares the window's execution context. Null outside a
  // window's context.
  WindowTasks* GetTasks() const;
  // A selectionchange event at the document in a task, unless one waits
  // already, as Blink's ScheduleSelectionchangeEvent() queues it for a text
  // control in a shadow tree, whose own does not go out of the tree.
  void ScheduleSelectionchangeEvent();
  // The window's location, and none for a document of no window.
  mitto::Location* Location() const;
  // SecurityOrigin::Domain() of its execution context's origin, as Blink's
  // domain() gives it: the domain that document.domain set, or else the host,
  // and nothing for an opaque origin, or for a document of no live execution
  // context, as one that its frame's next document replaced or whose frame
  // went. A document of no window gives that of the window that made it.
  std::u16string Domain() const;
  // Blink's setDomain(): sets its window's domain to a suffix of its host, for
  // the access checks of its window, which then compare the domains that
  // document.domain set, and no longer the hosts and ports, with those of the
  // others. One of an agent cluster keyed by its origin, or cross-origin
  // isolated, as Chrome keys one by default, ignores it with a warning.
  void SetDomain(const std::u16string& domain,
                 bindings::ExceptionState& exception_state);
  // The domain that document.domain set on its origin, if it did, as
  // SecurityOrigin::DomainWasSetInDOM() and Domain(). Documents that
  // document.open() aliased share theirs, as Blink's windows share the
  // SecurityOrigin then.
  const std::string* DomainSetInDom() const {
    return dom_domain_ && dom_domain_->data ? &*dom_domain_->data : nullptr;
  }
  // Has the document share `owner`'s domain from now on, as a document that
  // takes its owner's origin shares its SecurityOrigin in Blink: a frame's
  // initial empty document its parent's, a srcdoc its parent's, an about:blank
  // its initiator's where that is its parent, and one that document.open()
  // opened the entered window's.
  void AliasOriginOf(Document& owner);
  // Whether the document shares `other`'s origin, as AliasOriginOf() has it.
  bool SharesOriginWith(const Document& other) const {
    return dom_domain_ && dom_domain_ == other.dom_domain_;
  }
  // Has the document keep the domain that `old` set, but share it no more,
  // as Blink commits the result of a javascript: URL or of an XSLT transform
  // with SecurityOrigin::IsolatedCopy() of the document that it replaces.
  void CopyDomainOf(const Document& old);
  // The document's origin: the one that a document made by new Document() or
  // DOMImplementation takes from the document that made it, as Blink's
  // DocumentInit::WithExecutionContext() gives it, or else its URL's. An
  // opaque one stays the same, so the document is of its own origin, as each
  // of Blink's documents has one SecurityOrigin.
  url::Origin GetOrigin() const;
  void SetOrigin(const url::Origin& origin) { origin_ = origin; }
  // What the sandbox of its frame, and of the frames above, withholds from
  // it, as they were when the navigation to it started.
  SandboxFlags GetSandboxFlags() const { return sandbox_flags_; }
  void SetSandboxFlags(SandboxFlags flags) { sandbox_flags_ = flags; }
  // PolicyContainerPolicies::can_navigate_top_without_user_gesture, which the
  // commit of the document decides.
  bool CanNavigateTop() const { return can_navigate_top_; }
  void SetCanNavigateTop(bool can) { can_navigate_top_ = can; }
  bool IsSandboxed(SandboxFlags flag) const {
    return (sandbox_flags_ & flag) != SandboxFlags::kNone;
  }
  // Whether Chrome has it in a process for sandboxed documents, as it has one
  // whose origin a sandbox makes opaque, but for an about:blank, which is in
  // the process of the document that started it.
  bool IsInSandboxedProcess() const { return is_in_sandboxed_process_; }
  void SetInSandboxedProcess(bool sandboxed) {
    is_in_sandboxed_process_ = sandboxed;
  }
  // Whether it keeps the origin that an earlier URL of its said, which its URL
  // does not (SetUrlKeepingOrigin()).
  bool KeepsOriginOfEarlierUrl() const { return keeps_origin_of_earlier_url_; }
  std::u16string DesignMode() const { return design_mode_ ? u"on" : u"off"; }
  bool InDesignMode() const { return design_mode_; }
  void SetDesignMode(const std::u16string& value);

  // The commands of editor_command.h, which only a document of HTML has: one
  // of another type throws. A command that another one runs does nothing.
  bool ExecCommand(const std::u16string& command_name,
                   bool show_ui,
                   const bindings::TrustedString& value,
                   bindings::ExceptionState& exception_state);
  bool QueryCommandEnabled(const std::u16string& command_name,
                           bindings::ExceptionState& exception_state);
  bool QueryCommandIndeterm(const std::u16string& command_name,
                            bindings::ExceptionState& exception_state);
  bool QueryCommandState(const std::u16string& command_name,
                         bindings::ExceptionState& exception_state);
  bool QueryCommandSupported(const std::u16string& command_name,
                             bindings::ExceptionState& exception_state);
  std::u16string QueryCommandValue(const std::u16string& command_name,
                                   bindings::ExceptionState& exception_state);
  Element* ScrollingElement();
  // The same by the styles that the boxes have, as Blink's
  // ScrollingElementNoLayout() gives it.
  Element* ScrollingElementNoLayout() const;
  // DocumentOrShadowRoot's activeElement: the focused element, retargeted
  // into the document, or else the body.
  Element* ActiveElement() const;
  // DocumentOrShadowRoot's elementFromPoint() and elementsFromPoint(): the
  // element at a point of the viewport, and every element there from the
  // topmost, as this tree sees them (element_from_point.cc).
  Element* ElementFromPoint(double x, double y);
  HeapValueVector<cppgc::Member<Element>> ElementsFromPoint(double x, double y);

  // The focus, as Blink's Document has it (document_focus.cc).
  //
  // Blink's GetFrame(): the frame that shows the document, or null.
  Frame* GetFrame() const;
  // The element of the document that has the focus, or null for none, as
  // when the viewport has it.
  Element* FocusedElement() const { return focused_element_.Get(); }
  // Blink's SetFocusedElement(): the HTML Standard's focus update steps, which
  // move the focus to `element`, an element of this document, or take it
  // away for null, with the blur, focusout, focus and focusin events, as
  // `params` say. False if a listener moved the focus somewhere else, or if
  // `element` can't have it.
  bool SetFocusedElement(Element* element, const FocusParams& params);
  // No element has the focus.
  void ClearFocusedElement(
      BlurEventBehavior blur_event_behavior = BlurEventBehavior::kFire);
  // The HTML Standard's focus fixup as `node` is removed, or its children are
  // for `among_children_only`: the focused element in it loses the focus,
  // which moveBefore() keeps. Whether it did, which fires events.
  bool RemoveFocusedElementOfSubtree(Node& node,
                                     bool among_children_only = false);
  // After a layout: a focused element that can't have the focus any more
  // loses it, with a blur event, in a task.
  void ClearFocusedElementIfNeeded();
  // The elements that the mouse is over, which :hover matches, and those that a
  // button of it holds down, which :active does, as Blink's Document has them
  // (document_user_action.cc).
  //
  // Blink's UpdateHoverActiveState(): the mouse is over `inner_element`, as a
  // hit test for `request` found it, or over nothing in the document for null,
  // and goes down on it, comes up or moves. Neither this nor the others here
  // fire an event.
  void UpdateHoverActiveState(const HitTestRequest& request,
                              Element* inner_element);
  // Shutdown(): none has either state any more, as their boxes are gone.
  void ClearHoverAndActive();
  // The boxes of a hovered element have gone with it from the flat tree: the
  // nearest one around it that is left is what the mouse is over, until a task
  // has looked again.
  void HoveredElementDetached(Element& element);
  // The same for the innermost of the elements that a button holds down.
  void ActiveChainNodeDetached(Element& element);
  // That one, or null, which has nothing to do with document.activeElement.
  Element* GetActiveElement() const { return active_element_.Get(); }
  // Element::SetIsInTopLayer() for these elements, around `change`, which takes
  // `element` into the top layer or out of it.
  void ChangeIsInTopLayer(const Element& element,
                          base::FunctionRef<void()> change);
  // EventHandler::MarkHoverStateDirty() of the topmost document around this one
  // in its process: what is under the mouse may be something else since a
  // layout or a scroll, which the next frame finds out.
  void MarkHoverStateDirty();

  // ElementFragmentAnchor::ApplyFocusIfNeeded(): the element gets the focus if
  // it can have it, and otherwise sequential navigation starts from it and no
  // element has the focus. False if what blocks rendering keeps it waiting.
  bool ApplyFragmentAnchorFocus(Node& anchor_node);
  // Blink's TopDocument(): the document of the top-level frame of the frame
  // that shows this one, or this one if no frame shows it.
  Document& TopDocument();
  // The autofocus candidates of a top-level document, its own elements and
  // its frames' that have the autofocus attribute and went into a document,
  // the oldest first, which its window's frames wait for. Once the first that
  // can take the focus has it, or the document's focus or its URL's fragment
  // stopped them, none is a candidate any more (autofocus processed).
  //
  // EnqueueAutofocusCandidate(): `element` goes last, if it can still be one.
  void EnqueueAutofocusCandidate(Element& element);
  bool HasAutofocusCandidates() const { return !autofocus_candidates_.empty(); }
  // Blink's FlushAutofocusCandidates(), in a frame's step 7: the first
  // candidate that can take the focus, or whose focusable area can, gets it,
  // unless a style sheet that blocks scripts or rendering, or an object that
  // still loads around it, keeps the candidates waiting.
  void FlushAutofocusCandidates();
  // FinalizeAutofocus(): no element is a candidate any more, as when a dialog
  // or a popover gave the focus away.
  void FinalizeAutofocus();
  // Steps 4 to 7 of the dialog and popover focusing steps, of the document
  // of the element that they focused: the candidates of the top-level
  // document go, if this document is active and its origin may access the
  // top frame's.
  void FinalizeAutofocusAfterFocusingSteps();
  // Blink's ActiveModalDialog(): the topmost modal dialog of the top layer,
  // which makes the rest of the document inert.
  HTMLDialogElement* ActiveModalDialog() const;
  // hasFocus(): whether a frame inside the one that shows the document, or
  // that one, has the focus.
  bool HasFocus() const;
  // How the focus came last to the element that had it, by the user, which
  // :focus-visible reads, and whether a key was pressed since a click.
  FocusType LastFocusType() const { return last_focus_type_; }
  void SetLastFocusType(FocusType last_focus_type) {
    last_focus_type_ = last_focus_type;
  }
  bool HadKeyboardEvent() const { return had_keyboard_event_; }
  void SetHadKeyboardEvent(bool had_keyboard_event) {
    had_keyboard_event_ = had_keyboard_event;
  }
  // The sequential focus navigation starting point, which Blink keeps as a
  // Range of the node's contents, so that the DOM's changes move it: `node`,
  // an element or text of this document, or none for null or a node of
  // another document, in a document that a window shows. Moving the focus
  // sets it to the element that gets the focus.
  void SetSequentialFocusNavigationStartingPoint(Node* node);
  bool HasSequentialFocusNavigationStartingPoint() const;
  // The element that sequential navigation in the direction of `type` starts
  // after or before: the focused element, or else the element at the
  // starting point, or the one next to its node, or around the place where
  // its node was removed, or null.
  Element* SequentialFocusNavigationStartingPoint(FocusType type) const;
  // What Blink's NodeWillBeRemoved() and NodeChildrenWillBeRemoved() do for the
  // starting point in the shadow trees of what leaves, as `node`, or every
  // child of `container`, is about to be removed, before the document's ranges
  // hear of it: it stays at the place of what left, or moves to the slot that
  // took it.
  void MoveStartingPointOutOf(Node& node);
  void MoveStartingPointOutOfChildrenOf(Node& container);
  // The radio buttons that the groups of its trees remember as the last to get
  // the focus, one for each group of no form that has one, or null for one that
  // is gone. A form keeps those of its own groups.
  WeakHeapVector<HTMLInputElement>& LastFocusedRadioButtons() {
    return last_focused_radio_buttons_;
  }
  // The inputs that wait for their user agent shadow trees, which the next
  // update of the layout tree makes (HTMLInputElement::
  // CreateScheduledShadowTrees()).
  HeapVector<HTMLInputElement>& InputsWaitingForShadowTrees() {
    return inputs_waiting_for_shadow_trees_;
  }
  // Has `element`, a connected one of a select, bring its shadow tree of the
  // user agent's up to date before the document's next styles
  // (Element::UpdateUserAgentShadowTree()), where Blink does it at once.
  // `is_scheduled` is the element's own, and says whether it waits already.
  void ScheduleShadowTreeUpdate(Element& element, bool& is_scheduled);
  // Whether there was any.
  bool UpdateScheduledShadowTrees();
  // The <use> elements whose shadow trees the next update of the layout tree
  // makes again (SVGUseElement::UpdateShadowTrees()).
  HeapVector<SVGUseElement>& UsesWaitingForShadowTrees() {
    return uses_waiting_for_shadow_trees_;
  }
  // Whether the next layout sets the selection of the focused text control
  // again, whose tree is a new one that the frame's selection is not in.
  bool ShouldUpdateSelectionAfterLayout() const {
    return should_update_selection_after_layout_;
  }
  void SetShouldUpdateSelectionAfterLayout(bool flag) {
    should_update_selection_after_layout_ = flag;
  }
  // The options that the focused element got the focus with.
  const bindings::FocusOptions* GetFocusOptions() const {
    return focus_options_ ? &*focus_options_ : nullptr;
  }
  // TreeScope::AdjustedFocusedElement() of `root`, this document or a shadow
  // root in it: the focused element or the element of the frame inside that
  // has the focus, retargeted into the tree of `root`, or null.
  Element* AdjustedFocusedElementIn(const Node& root) const;

  // caretRangeFromPoint() and caretPositionFromPoint(): a range collapsed at
  // the position of a point of the viewport, and that position, or null for
  // none (element_from_point.cc).
  Range* CaretRangeFromPoint(int32_t x, int32_t y);
  CaretPosition* CaretPositionFromPoint(
      float x,
      float y,
      const bindings::CaretPositionFromPointOptions& options);
  // What a page of a tab in front reads, which a document of no window is
  // not, as Blink's documents without a page say, nor one that a navigation
  // unloads, from its visibilitychange on, nor one that the back/forward
  // cache keeps, as Blink's IsPageVisible() says.
  bool Hidden() const {
    return !window_ || page_hidden_ ||
           load_event_progress_ >=
               LoadEventProgress::kUnloadVisibilityChangeInProgress;
  }
  std::u16string VisibilityState() const {
    return Hidden() ? u"hidden" : u"visible";
  }
  std::u16string VisibilityStateAsString() const { return VisibilityState(); }
  // Those of ViewTransitionSupplement's that the document's interface has. An
  // empty function is none.
  ViewTransition* StartViewTransition(
      bindings::ExceptionState& exception_state);
  ViewTransition* StartViewTransition(
      v8::Local<v8::Function> update,
      bindings::ExceptionState& exception_state);
  ViewTransition* StartViewTransition(
      const bindings::ViewTransitionOptions& options,
      bindings::ExceptionState& exception_state);
  ViewTransition* ActiveViewTransition() const;
  // What a document that permissions policy allows them reads, and one of no
  // window does not. It is never in full screen or in picture-in-picture.
  bool FullscreenEnabled() { return IsFeatureEnabled("fullscreen"); }
  bool PictureInPictureEnabled() {
    return IsFeatureEnabledOrReport("picture-in-picture");
  }
  Element* FullscreenElement() const { return nullptr; }
  // Its custom element registry, as Blink's TreeScope::customElementRegistry()
  // gives a document's: one that initialize() or the loss of its window gave
  // it, or else its window's, and none for a document of no window.
  mitto::CustomElementRegistry* CustomElementRegistry() const;
  // When the response says it last changed, or else now, in the local time of
  // the Page's time zone.
  std::u16string LastModified() const;
  // The document's collections, each the same object on every read, as Blink
  // caches them, plugins being embeds.
  HTMLCollection* Images();
  HTMLCollection* Embeds();
  HTMLCollection* Links();
  HTMLCollection* Forms();
  HTMLCollection* Scripts();
  HTMLCollection* Anchors();
  HTMLCollection* Applets();
  HTMLAllCollection* All();
  StyleSheetList* StyleSheets();
  // The rules of the sheets of its tree, as TreeScope has them.
  ScopedStyleResolver& EnsureScopedStyleResolver();
  // Document::GetStyleEngine(), or null before EnsureStyleEngine(), which the
  // first that asks for a style calls.
  StyleEngine* GetStyleEngine() const { return style_engine_.Get(); }
  // The color that the body's style has, and those that the attributes of the
  // last body element to get them name, which need not be in the document.
  TextLinkColors& GetTextLinkColors() { return text_link_colors_; }
  // `start` and `media` count in the first call alone.
  StyleEngine& EnsureStyleEngine(const PageStart& start,
                                 const MediaValues& media);
  // The engine for the window that shows the document.
  StyleEngine& EnsureStyleEngineOfWindow();
  // Null before the first that asks for a box.
  BoxTree* GetBoxTree() const { return box_tree_.Get(); }
  // document.fonts, and the same or null before the first call.
  FontFaceSet* Fonts();
  const FontFaceSet* FontsIfAny() const { return fonts_.Get(); }
  // Document::UpdateStyleAndLayoutTree(): brings the styles and the boxes up to
  // date, if its window shows the document.
  void UpdateStyleAndLayoutTree();
  // Document::UpdateStyleAndLayout(): the same, and lays out the boxes that
  // need it, so that their geometry can be read.
  void UpdateStyleAndLayout();
  // The same for a script that reads something of the whole document. Blink
  // lays out a document whose frame is in hidden content too, as it still has
  // its boxes, which here have to come back for it.
  void UpdateStyleAndLayoutInAnyFrame();
  // Document::UpdateStyleAndLayoutForNode() and ...ForRange(): the same, and
  // for the content that `content-visibility: hidden` hides and that holds
  // `node`, or something in `range`, with the frames that the document is in.
  // A script reads its geometry, but nothing of it shows. `includes_self` has
  // the content of `node` itself count.
  void UpdateStyleAndLayoutForNode(const Node& node,
                                   bool includes_self = false);
  void UpdateStyleAndLayoutForRange(const Range& range);
  // Document::UpdateStyleAndLayoutTreeForElement(): as
  // UpdateStyleAndLayoutTree(), and for the skipped contents with `node` in
  // them. `only_auto` has those stay shut that `content-visibility: hidden`
  // hides, and what `auto` skips in there.
  void UpdateStyleAndLayoutTreeForNode(const Node& node,
                                       bool only_auto = false);
  // Document::LayoutViewportWasResized(): the viewport of a frame's document
  // has another size than before, by a layout around it.
  enum class ViewportChange {
    kSize,
    // The first one that it gets since the document came.
    kFirstSize,
    // The same, but a layout of Blink's had given it before, so that the page
    // hears nothing of it.
    kLateFirstSize,
  };
  void LayoutViewportWasResized(ViewportChange change);
  // LocalFrame::SetZoomFactors(), of a frame's document: its window has another
  // LayoutZoomFactor().
  void LayoutZoomFactorChanged();
  // LocalFrameView::DidFirstLayout(): whether the last has run while the window
  // showed the document, which a frame that loses its box does not change.
  bool DidFirstLayout() const { return did_first_layout_; }
  // Whether the boxes are where the window's last frame had them, whatever has
  // changed since: they were laid out for it or later, but before that change.
  bool HasLayoutOfLastFrame() const;
  // When the boxes were last laid out, or found to need no layout.
  const AnimationClock::Moment& LastLayout() const { return last_layout_; }
  // Whether the document has had a layout view, and so its frame a size, which
  // a frame that loses its box keeps.
  bool HasHadLayoutView() const { return has_had_layout_view_; }
  // LocalFrameView::PerformLayout(): whether the layout that asks is the first
  // one with a body. A frame that loses its box has no other first one.
  bool IsFirstLayoutWithBody();
  // Has the next frame update the boxes for `reason`, after its animation frame
  // callbacks, as Blink's frame runs style and layout after them. The frame
  // that runs now does it if its ResizeObservers have it lay out once more.
  void RequestLayoutInFrame(LayoutReason reason);
  // The same for an observer that has something new to look at, for which
  // LocalFrameView::ScheduleAnimation() asks for a frame also while one is
  // being made, whatever else waits for that one.
  void RequestLayoutForObserver(LayoutReason reason);
  // Holds the load event back until the shadow trees of the <use> elements that
  // wait are there, as Blink's attach_load_event_delayer_ does, for what these
  // load, which the next frame builds, if nothing else asks for them before.
  void DelayLoadUntilUseShadowTrees();
  void DidUpdateUseShadowTrees();
  // Whether a frame is still to do so.
  bool WaitsForLayoutInFrame(LayoutReason reason) const {
    return layout_reasons_.Has(reason);
  }
  // The same once something changes that can change a style or the flat tree,
  // for what waits for a change that gives an element a box. A change within a
  // frame is for that one, and asks for no other, as in
  // PageAnimator::ScheduleVisualUpdate().
  void RequestLayoutAtNextChange(LayoutReason reason);
  // An animation has put a style of the document out of date, which is no such
  // change, as most documents need no style for it. But it may be the size of a
  // frame that it changes, whose `resize` has to come, or move what an
  // IntersectionObserver looks at.
  void DidAnimateStyle();
  // In a frame, after RequestLayoutInFrame()'s update: what fits of the
  // positioned boxes with position-try-fallbacks counts from now on. Gives
  // whether that asks for another layout, which it has requested.
  bool UpdatePositionFallbacksInFrame();
  // LocalFrame::AddPostLayoutSnapshotClient(): each frame that lays the boxes
  // out has `client` take its snapshot from now on.
  void AddPostLayoutSnapshotClient(PostLayoutSnapshotClient& client);
  void RemovePostLayoutSnapshotClient(const PostLayoutSnapshotClient& client);
  // LocalFrame::UpdatePostLayoutSnapshotClients(): in a frame, after
  // RequestLayoutInFrame()'s update. Gives whether that asks for another style
  // and layout, which it has requested.
  bool UpdatePostLayoutSnapshotsInFrame();
  // Whether the snapshots are to be those of Chrome's last frame, and that had
  // not laid out `element`, or what it hides, which a read has opened since
  // then. If so, the next frame is asked for, and is the one to take them.
  bool LeavesSnapshotToNextFrame(Element& element);
  // LocalFrame::ScheduleNextServiceForPostLayoutSnapshotClients(): at the end
  // of that frame.
  void ScheduleNextPostLayoutSnapshots();
  // Brings the boxes up to date for a ResizeObserver of one of its elements, as
  // Blink's frame has every document's then, but for one whose rendering waits.
  // The next change brings a frame.
  void UpdateLayoutForResizeObservers();
  // Something in the document is at another scroll offset, which moves what is
  // in it for an IntersectionObserver, and what is anchored to that.
  void DidScroll();
  // Has the reasons that go by where things are in the view hear in the next
  // frame, though nothing has another style or layout.
  void RequestLayoutForReasonsOfPlaces();
  // LocalFrameView::SetIntersectionObservationState() with kRequired: the next
  // frame updates the boxes for the IntersectionObservers, also while the
  // rendering of this document waits, as ShouldThrottleRendering() has it.
  void RequireIntersectionUpdate();
  // Updates them if one is required and the rendering waits. A document that
  // renders has had them updated by its frame.
  void UpdateLayoutForRequiredIntersections();
  // Whether a frame has updated the boxes for
  // LayoutReason::kIntersectionObservers since the last call, as Blink's
  // LocalFrameView notes in its intersection_observation_state_.
  bool TakeNeedsIntersectionUpdate();
  // The same for the elements that skip their contents while they are far from
  // the viewport.
  bool TakeNeedsDisplayLockUpdate();
  // What hears of each image that CSS of the document names, or that an
  // attribute stands for.
  scoped_refptr<CssImageNames> StyleImageNames();
  // Whether there was one yet.
  bool NamesStyleImages() const;
  // An @font-face rule or a script's FontFace has a url() or a local(), whose
  // font text may need from the next layout on. That may be while text is
  // parsed.
  void DidNameFontSource();
  // The same for a parser.
  base::RepeatingClosure FontSourceCallback();
  // Whether there was one yet.
  bool NamesFontSources() const { return names_font_sources_; }
  // Some CSS has a `scroll-snap-type` or a `scroll-initial-target`. That may be
  // while text is parsed.
  void DidNameScrollSnapping();
  // The same for a parser.
  base::RepeatingClosure ScrollSnappingCallback();
  // Whether there was some yet. Until then no layout snaps.
  bool MayScrollSnap() const { return may_scroll_snap_; }
  // Some CSS asks for the scroll-state() of containers, so that from now on
  // each frame lays out what a change before it has left, as Blink's do. That
  // may be while text is parsed.
  void DidNameScrollState();
  // The same for a parser.
  base::RepeatingClosure ScrollStateCallback();
  // Some CSS has a value for which MayLockDisplay() in css_property_parser.h
  // holds. That may be while text is parsed.
  void DidNameDisplayLock();
  // The same for a parser.
  base::RepeatingClosure DisplayLockCallback();
  // Whether there was some yet. Until then no element has a DisplayLockContext,
  // and no style is looked at for it.
  bool MayLockDisplay() const { return may_lock_display_; }
  // Null while no element has one.
  DisplayLockDocumentState* GetDisplayLockDocumentState() const {
    return display_lock_document_state_.Get();
  }
  DisplayLockDocumentState& EnsureDisplayLockDocumentState();
  // Whether some box has, or had, a `scroll-initial-target`, so that a scroll
  // container has to look for one in it.
  bool MayHaveScrollInitialTarget() const {
    return may_have_scroll_initial_target_;
  }
  void SetMayHaveScrollInitialTarget() {
    may_have_scroll_initial_target_ = true;
  }
  // Whether a box has one of the two as well, by the styles that are there.
  bool HasScrollSnapping() const;
  // Whether a layout may begin the load of a font now, or give text one that
  // stands in for a font and stays.
  bool NeedsLayoutForFonts() const;
  // Whether BeginLifecycleUpdatesIfRenderingReady() has let the window render.
  bool RenderingHasBegun() const { return rendering_has_begun_; }
  // Those images.
  StyleImages& EnsureStyleImages();
  // What hears of each animation that CSS of the document may start, or that a
  // script makes, before it changes anything.
  scoped_refptr<CssAnimationUse> StyleAnimationUse();
  // Whether there was one yet. Only then do the frames keep the styles up to
  // date, and does reading one style bring all of them up to date, as Blink
  // does in every document.
  bool MayAnimateStyles() const;
  // Whether nothing held rendering back any more when the styles last changed.
  // No transition starts from a style that no frame could have shown.
  bool RenderingHadBegunForLastStyleUpdate() const {
    return rendering_had_begun_for_last_style_update_;
  }
  // Document::AddListenerTypeIfNeeded(): a listener for events of `type` was
  // added in the document.
  void AddListenerTypeIfNeeded(std::u16string_view type);
  bool HasAnimationListener(AnimationListener listener) const {
    return animation_listeners_.Has(listener);
  }
  // EventHandlerRegistry::UpdateEventHandlerTargets() of
  // kPointerRawUpdateEvent: `node` has got or lost a listener for
  // pointerrawupdate, or has come to the document or left it.
  void UpdatePointerRawUpdateNode(Node& node);
  // Whether a node of the document listens for that event.
  bool HasPointerRawUpdateNodes() const {
    return !pointer_raw_update_nodes_.empty();
  }
  // A node with the listeners of `old_document` may be here now.
  void AddAnimationListenersOf(const Document& old_document);
  // Document::FinishedParsing()'s layout tree update and that after the load
  // event, for the images of the document's styles, its faces and its display
  // locks alone. The boxes of frames' elements and their zoom only count as
  // updated.
  void UpdateStylesForLoads();
  // Whether both of these updates come at all, as they do with no style sheet
  // that blocks rendering left, in the top-level frame or one that had loaded
  // another document.
  bool MayUpdateLayoutTreeAtLoad() const;
  // LayoutView::CanHaveChildren() is false: the element of the document's
  // frame, or of one around it, has no box, as in display: none or in hidden
  // content (IsInHiddenContent()), so that Blink gives the document no styles
  // and no boxes. If it is false, the styles of those elements are up to date,
  // which UpdateStyleAndLayoutTree() counts on.
  bool IsInFrameWithoutBox() const;
  // Only hidden content took that box, so that Blink keeps it, and all that the
  // document had in it. As above, it goes by those styles.
  bool IsInHiddenFrame() const;
  // The box of the viewport, or null before the first of these updates and
  // while IsInFrameWithoutBox().
  LayoutView* GetLayoutView() const;
  // LocalFrameView::HasRunningAnchorTransformAnimation(), as of the last
  // layout: whether a box goes by an anchor that an animation of a transform
  // moves, or would if it played.
  bool HasRunningAnchorTransformAnimation() const;
  // Null while nothing of the document has scrolled, nor waits for a resize of
  // the visual viewport.
  FrameScrolling* ExistingFrameScrolling() const {
    return frame_scrolling_.Get();
  }
  FrameScrolling& EnsureFrameScrolling();
  // Null while no element of the page has waited to come near its viewport.
  // Only a top-level document has it.
  LazyLoadMediaObserver* GetLazyLoadMediaObserver() const {
    return lazy_load_media_observer_.Get();
  }
  LazyLoadMediaObserver& EnsureLazyLoadMediaObserver();
  // Null while no script has made a MediaQueryList of the document.
  MediaQueryMatcher* GetMediaQueryMatcher() const {
    return media_query_matcher_.Get();
  }
  MediaQueryMatcher& EnsureMediaQueryMatcher();
  // A lazy image whose source goes by the width of its own box hears of each
  // new size of it.
  void ObserveForLazyLoadedAutoSizedImg(HTMLImageElement& image);
  void UnobserveForLazyLoadedAutoSizedImg(HTMLImageElement& image);
  // The color scheme that the document prefers changed, and with it every style
  // of the document, or its viewport did while styles waited. Its media query
  // lists hear of that with the next update of the styles, before which a
  // script may read the new answer of one, which then fires no `change`.
  void MediaQueryAffectingValueChanged();
  // Null until the document renders, and for one that no window shows.
  PaintTiming* GetPaintTiming() const { return paint_timing_.Get(); }
  // PaintTiming::NotifyInputEvent(), which counts before the document renders
  // too.
  void DidGetInput();
  // Null before the first view transition.
  DocumentViewTransitions* GetViewTransitions() const {
    return view_transitions_.Get();
  }
  DocumentViewTransitions& EnsureViewTransitions();
  // Whether UpdateStyleAndLayout() would do something.
  bool NeedsStyleOrLayoutUpdate() const;
  LayoutShiftTracker* GetLayoutShiftTracker() const {
    return layout_shift_tracker_.Get();
  }
  LayoutShiftTracker& EnsureLayoutShiftTracker();
  // Null while no navigation has scrolled the document, nor anything else.
  NavigationScroll* ExistingNavigationScroll() const {
    return navigation_scroll_.Get();
  }
  NavigationScroll& EnsureNavigationScroll();
  // The element whose `overflow` is the viewport's, by the styles that the
  // boxes have: <html>, or <body> where that has none of its own.
  Element* ViewportDefiningElement() const;
  // The same for `element` alone, with its ancestors, unless an image of the
  // styles has to load now.
  void UpdateStyleAndLayoutTreeForElement(
      Element& element,
      PseudoId pseudo_id = kPseudoIdNone,
      std::u16string_view argument = std::u16string_view());
  // Its animations, and the timeline and the clock that they go by.
  DocumentAnimations& GetDocumentAnimations();
  // The same, or null until something has asked for them.
  DocumentAnimations* GetDocumentAnimationsIfExists() const {
    return document_animations_.Get();
  }
  DocumentTimeline* Timeline();
  // DocumentOrShadowRoot's getAnimations().
  HeapValueVector<cppgc::Member<Animation>> GetAnimations();
  // Whether a meta element of its tree may have named color schemes.
  bool MayHaveColorSchemeMeta() const { return may_have_color_scheme_meta_; }
  void SetMayHaveColorSchemeMeta();
  // A meta element before the body lets the element of the document's frame
  // take the document's size.
  void SetResponsiveEmbeddedSizing() { responsive_embedded_sizing_ = true; }
  // Throws unless a meta element does. The frame keeps its size, a Known Gap.
  void RequestResizeResponsiveIframe(bindings::ExceptionState& exception_state);
  // What text of CSS in the document is read in, but for a style sheet's:
  // ElementSheet()'s parser context.
  scoped_refptr<const CssParserContext> MakeCssParserContext(
      CssParserMode mode) const;
  // DocumentOrShadowRoot's adoptedStyleSheets.
  bindings::ObservableArray* AdoptedStyleSheets();
  void SetAdoptedStyleSheets(const std::vector<CSSStyleSheet*>& sheets,
                             bindings::ExceptionState& exception_state);
  // A document that is not its window's current one, as one that a frame's
  // next document replaced or whose frame went, has no browsing context, so
  // its cookie reads empty and sets nothing, as in Chrome.
  std::u16string Cookie(bindings::ExceptionState& exception_state) const;
  void SetCookie(const std::u16string& value,
                 bindings::ExceptionState& exception_state);
  std::u16string ReadyState() const;
  // DocumentStorageAccess: a top-level document has the access to its cookies
  // that a profile allows, which a new profile does, on a secure page, and
  // none elsewhere.
  v8::Local<v8::Promise> HasStorageAccess() const;
  // The same object each time, made the first time a page asks, and none for
  // a document without a window, as Blink has no execution context to make it
  // from.
  PermissionsPolicy* FeaturePolicy();
  // What its permissions policy allows, which a frame's document inherits of
  // its parent's with its frame's element's, and which its response's headers
  // declare, as SecurityContextInit::ApplyPermissionsPolicy() makes it.
  const PermissionsPolicyState& GetPermissionsPolicyState();
  // SecurityContextInit::InitPermissionsPolicyFrom(): `other`'s, as the
  // result of `other`'s XSLT transform takes it.
  void InheritPermissionsPolicyFrom(Document& other);
  void ApplyPermissionsPolicy(mitto::Document* parent,
                              const ParsedPolicy& container_policy,
                              const DeprecatedUnload& deprecated_unload,
                              bool is_headerless,
                              ParsedPolicy declared);
  // ExecutionContext::IsFeatureEnabled().
  bool IsFeatureEnabled(std::string_view feature);
  // The same, and the console reports the violation if not, with `message`
  // unless it is empty, while the document's window remains.
  bool IsFeatureEnabledOrReport(std::string_view feature,
                                std::string_view message = {});
  // The document's own, the same object on every read.
  DOMImplementation* Implementation();
  Attr* CreateAttribute(const std::u16string& local_name,
                        bindings::ExceptionState& exception_state);
  Attr* CreateAttributeNS(const std::optional<std::u16string>& namespace_uri,
                          const std::u16string& qualified_name,
                          bindings::ExceptionState& exception_state);
  Comment* CreateComment(const std::u16string& data);
  // Blink's checks: a target that is an XML name and data without "?>".
  ProcessingInstruction* CreateProcessingInstruction(
      const std::u16string& target,
      const std::u16string& data,
      bindings::ExceptionState& exception_state);
  // Throws for an HTML document, and for data with "]]>".
  CDATASection* CreateCDATASection(const std::u16string& data,
                                   bindings::ExceptionState& exception_state);
  DocumentFragment* CreateDocumentFragment();
  // Blink's Document::createEvent(): an event of the interface that
  // `event_type` names, not initialized, from event_factory.h, or Chrome's
  // NotSupportedError for a name that no factory takes, and for TouchEvent
  // while touch events are not exposed.
  Event* CreateEvent(const std::u16string& event_type,
                     bindings::ExceptionState& exception_state);
  Element* CreateElementForBinding(const std::u16string& local_name,
                                   bindings::ExceptionState& exception_state);
  Element* CreateElementForBinding(
      const std::u16string& local_name,
      const bindings::DOMStringOrElementCreationOptions& options,
      bindings::ExceptionState& exception_state);
  Element* CreateElementNS(const std::optional<std::u16string>& namespace_uri,
                           const std::u16string& qualified_name,
                           bindings::ExceptionState& exception_state);
  Element* CreateElementNS(
      const std::optional<std::u16string>& namespace_uri,
      const std::u16string& qualified_name,
      const bindings::DOMStringOrElementCreationOptions& options,
      bindings::ExceptionState& exception_state);
  Text* CreateTextNode(const std::u16string& data);
  Element* GetElementById(const std::u16string& id) const;
  // The HTML Standard's dynamic markup insertion, as Blink's Document runs

  // HTMLDocument's named items, which the elements of an HTML document's tree
  // add and remove as Blink's AddNamedItem() and RemoveNamedItem() count them:
  // the names and IDs that document[name] finds. A window's document's
  // wrapper has a property of each, as Blink's LocalWindowProxy gives it one
  // when an element adds the name and takes it away when no element has it.
  void AddNamedItem(const std::u16string& name);
  void RemoveNamedItem(const std::u16string& name);
  bool HasNamedItem(const std::u16string& name) const;
  // The named items, each once, in the order in which they came.
  const std::vector<std::u16string>& NamedItems() const { return named_items_; }
  // The IDs of the elements in the document's tree, counted, as Blink's
  // TreeScope maps them, which the window's named properties object reads.
  void AddElementById(const std::u16string& id);
  void RemoveElementById(const std::u16string& id);
  bool HasElementWithId(const std::u16string& id) const;
  bool ContainsMultipleElementsWithId(const std::u16string& id) const;
  // Whether a MutationObserver has observed a node of it, or a node that a
  // registration came with, ever since, as Blink's MayHaveMutationObservers()
  // and AddMutationObserverTypes() keep it, which never forgets.
  bool MayHaveMutationObservers() const { return may_have_mutation_observers_; }
  void AddMutationObserver() { may_have_mutation_observers_ = true; }
  // What observes the IDs of its tree and of its shadow trees, as Blink's
  // TreeScope::EnsureIdTargetObserverRegistry() gives each tree's
  // (id_target_observer.h), made once something observes.
  IdTargetObserverRegistry& EnsureIdTargetObserverRegistry();
  IdTargetObserverRegistry* GetIdTargetObserverRegistry() const {
    return id_target_observer_registry_.Get();
  }
  // The elements of `name` that the window's named properties object finds,
  // and that document[name] finds, each the same collection for the same
  // name, as Blink's WindowNamedItems() and DocumentNamedItems() cache them.
  HTMLCollection* WindowNamedItems(const std::u16string& name);
  HTMLCollection* DocumentNamedItems(const std::u16string& name);
  // it: open() with no more than two arguments opens the document anew, with
  // a script-created parser, and returns it, and with three opens a window,
  // as window.open() does. write() and writeln() insert markup at the
  // parser's insertion point, or open the document first if it has none.
  // close() ends the input of a script-created parser.
  Document* Open(const std::u16string& type,
                 const std::u16string& replace,
                 bindings::ExceptionState& exception_state);
  Window* Open(const std::u16string& url,
               const std::u16string& name,
               const std::u16string& features,
               bindings::ExceptionState& exception_state);
  void Close(bindings::ExceptionState& exception_state);
  void Write(const std::vector<bindings::TrustedString>& text,
             bindings::ExceptionState& exception_state);
  void Writeln(const std::vector<bindings::TrustedString>& text,
               bindings::ExceptionState& exception_state);
  // The script element whose classic script runs, and null outside one: an
  // HTMLOrSVGScriptElement, as the bindings return a union of interfaces.
  bindings::ScriptWrappable* CurrentScriptForBinding() const;
  Node* ImportNode(Node* node,
                   const bindings::BooleanOrImportNodeOptions& options,
                   bindings::ExceptionState& exception_state);
  Node* AdoptNode(Node* node, bindings::ExceptionState& exception_state);
  // The live list of the HTML elements whose name attribute is `name`.
  NodeList* GetElementsByName(const std::u16string& name);
  Range* CreateRange();
  NodeIterator* CreateNodeIterator(Node* root,
                                   uint32_t what_to_show,
                                   v8::Local<v8::Object> filter);
  TreeWalker* CreateTreeWalker(Node* root,
                               uint32_t what_to_show,
                               v8::Local<v8::Object> filter);
  // DocumentOrShadowRoot's getSelection(): the document's Selection while
  // its window's frame shows it, and null otherwise, as Blink's
  // TreeScope::GetSelection() gives it.
  Selection* GetSelection();
  // XPath's members, in xpath_evaluator.cc.
  XPathExpression* CreateExpression(const std::u16string& expression,
                                    v8::Local<v8::Object> resolver,
                                    bindings::ExceptionState& exception_state);
  Node* CreateNSResolver(Node* node_resolver);
  XPathResult* Evaluate(const std::u16string& expression,
                        Node* context_node,
                        v8::Local<v8::Object> resolver,
                        uint16_t type,
                        v8::Local<v8::Object> in_result,
                        bindings::ExceptionState& exception_state);

  // Node's.
  uint16_t GetNodeType() const override;
  std::u16string NodeName() const override;

  // What the DOM and the parser use.
  bool IsHTMLDocument() const { return is_html_; }
  // Whether it is one that an image/svg+xml response made.
  bool IsSVGDocument() const;
  // A number that changes with each change to a child list, an attribute or
  // a character data node of the document's nodes, as Blink's per document,
  // which an XPathResult's iterator compares.
  uint64_t DomTreeVersion() const { return dom_tree_version_; }
  void IncDOMTreeVersion() { ++dom_tree_version_; }
  // A number that changes with each change that may move one of the
  // document's nodes in flat tree order: to a child list, to a shadow host or
  // to what a slot takes, which the plugin elements that a layout pass
  // attaches compare, as a script that one's attach runs may move another.
  uint64_t FlatTreeVersion() const { return flat_tree_version_; }
  // Whether that was in the task that runs, so that an element may be new which
  // Chrome's frames have given no style yet.
  bool FlatTreeChangedInTask() const;
  // Runs what waits for the next change, as a slot that takes another node
  // changes no tree.
  void IncFlatTreeVersion();
  // Whether an XML declaration said standalone, as Blink's StandaloneStatus.
  enum class StandaloneStatus {
    kStandaloneUnspecified,
    kStandalone,
    kNotStandalone,
  };
  StandaloneStatus XmlStandaloneStatus() const { return xml_standalone_; }
  // Whether the XML parser read an XML declaration, which XMLSerializer
  // writes again for the document, and what it said.
  bool HasXMLDeclaration() const { return has_xml_declaration_; }
  void SetHasXMLDeclaration(bool has) { has_xml_declaration_ = has; }
  void SetXmlEncoding(const std::optional<std::u16string>& encoding) {
    xml_encoding_ = encoding;
  }
  // Whether the parser attaches the declarative shadow roots of its
  // templates, which a document that DOMParser makes does not, as Blink's
  // DeclarativeShadowRootAllowState.
  bool AllowsDeclarativeShadowRoots() const {
    return allow_declarative_shadow_roots_;
  }
  void SetAllowDeclarativeShadowRoots(bool allow) {
    allow_declarative_shadow_roots_ = allow;
  }
  // Blink's Document::SetContent(): the document opened, `content` parsed
  // with a script-created parser, and closed, as DOMParser fills an HTML
  // document. With `sanitizer`, which parseHTML() and its kin give, the parser
  // sanitizes each node as it inserts it, and the root element after.
  void SetContent(const std::u16string& content,
                  const StreamingSanitizer* sanitizer = nullptr);
  // The sanitizer of the SetContent() that is parsing, which the parser that
  // it opens takes, as Blink's document holds it.
  const StreamingSanitizer* ContentSanitizer() const {
    return content_sanitizer_;
  }
  CompatibilityMode GetCompatibilityMode() const { return compat_mode_; }
  // Sets the mode unless it is locked, as a text, JSON, image or media
  // document's no-quirks mode is.
  void SetCompatibilityMode(CompatibilityMode mode);
  void LockCompatibilityMode() { compat_mode_locked_ = true; }
  // Whether it shows a JSON response, which has a sheet of the user agent.
  bool IsJsonDocument() const { return is_json_document_; }
  void SetIsJsonDocument() { is_json_document_ = true; }
  bool InQuirksMode() const {
    return compat_mode_ == CompatibilityMode::kQuirks;
  }
  bool InNoQuirksMode() const {
    return compat_mode_ == CompatibilityMode::kNoQuirks;
  }
  // The window whose document this is, which defaultView gives. A document
  // that its window leaves keeps the window's registry, as Blink's
  // Document::Shutdown() keeps it.
  void SetWindow(Window* window);
  // The window of the execution context that a document of no window is made
  // in, which by default is that of the script that makes it.
  void SetCreator(Window* window) { creator_ = window; }
  // Makes it the document of an SVG file whose elements the <use> elements of
  // `user` copy (svg_resource_document.h): it has no window at all, but its
  // own style sheets and style attributes count, as they do in the page that
  // Blink makes for one, and what they name `user` hears of.
  void SetIsSvgResourceOf(Document& user);
  bool IsSvgResource() const { return is_svg_resource_; }
  // The URL of the document, serialized, which URL and documentURI give.
  void SetUrl(std::u16string url);
  // The same for a URL that document.open() or a navigation within it gives
  // the document, which keeps its origin, as Blink's window keeps its security
  // origin, though about:blank does not say it.
  void SetUrlKeepingOrigin(std::u16string url);
  // Whether the document has no URL, as Blink's Document::Url() is null for a
  // top-level document that commits with an empty one, which
  // DocumentInit::ShouldSetURL() leaves unset: the initial empty document that
  // FrameLoader::Init() commits, until Document::SetURL() gives it one, which
  // is about:blank at least. URL and documentURI give about:blank all the
  // same, as Document::urlForBinding() does.
  bool UrlIsNull() const { return url_is_null_; }
  // Makes it so for the tab's initial empty document, unless SetUrl() or
  // document.open() gave it a URL since it was made.
  void SetUrlIsNull() { url_is_null_ = !url_given_; }
  // The canonical name of the encoding that the document's body decodes with,
  // as text_encoding_registry.h has it: UTF-8 for a document that no body
  // has decoded into yet, as Blink's DocumentEncodingData starts.
  const std::string& Encoding() const { return encoding_; }
  bool EncodingWasDetectedHeuristically() const {
    return encoding_detected_heuristically_;
  }
  // Whether the decoder of the document's body met a byte that its encoding
  // cannot decode, which stops the decoder of XML.
  bool SawDecodingError() const { return saw_decoding_error_; }
  // Sets the encoding as the decoder of the document's body has it after each
  // piece, and whether it met an error, as Blink's Document::SetEncodingData()
  // does. When a <meta> found late changes windows-1252 to another, the text
  // of the document's <title>, decoded as windows-1252 already, decodes again
  // with the new one.
  void SetEncoding(std::string_view encoding,
                   bool detected_heuristically,
                   bool saw_decoding_error);
  // The time of its response's Last-Modified, which lastModified gives.
  void SetLastModified(base::Time time) { last_modified_ = time; }
  // Whether the document's parse met no error, as Blink's WellFormed() says:
  // only an XML one meets any.
  bool WellFormed() const { return well_formed_; }
  void SetWellFormed(bool value) { well_formed_ = value; }
  // The referrer of the navigation that loaded the document, which referrer
  // gives: none for one that the browser started, and for one that a document
  // started, what its request sent as Referer.
  const std::u16string& Referrer() const { return referrer_; }
  void SetReferrer(std::u16string referrer) { referrer_ = std::move(referrer); }
  // The HTTP status of the response that the document committed with, which
  // its Content-Security-Policies' violation events give, as Blink's
  // DocumentLoader's response; 0 for a document that none gave.
  int32_t HttpStatusCode() const { return http_status_code_; }
  void SetHttpStatusCode(int32_t status) { http_status_code_ = status; }
  // Where document.cookie reaches the cookies of the document's Session. A
  // document that has a window and no jar has an opaque origin, as about:blank
  // has in a new tab, and its cookie attribute throws, but for one whose
  // cookie URL no cookie matches, a blob: URL's, which reads none and writes
  // none, as Chrome's cookie store keeps none for its scheme.
  void SetCookieJar(CookieJar* cookie_jar) { cookie_jar_ = cookie_jar; }
  CookieJar* GetCookieJar() const { return cookie_jar_; }
  void SetCookieUrlOfNoCookies() { cookie_url_of_no_cookies_ = true; }
  // Where the document's Cache API reaches its Session's caches, which only a
  // document that the Session loaded over HTTP or HTTPS has.
  void SetCacheStorageHost(CacheStorageHost* host) {
    cache_storage_host_ = host;
  }
  CacheStorageHost* GetCacheStorageHost() const { return cache_storage_host_; }
  // Where the document reaches its Session's IndexedDB, or null if its
  // origin may not.
  void SetIndexedDbHost(IndexedDbHost* host) { indexed_db_host_ = host; }
  IndexedDbHost* GetIndexedDbHost() const { return indexed_db_host_; }
  // Where the document's Storage Buckets API reaches its Session's buckets,
  // which only a document that the Session loaded over HTTP or HTTPS has.
  void SetStorageBucketHost(StorageBucketHost* host) {
    storage_bucket_host_ = host;
  }
  StorageBucketHost* GetStorageBucketHost() const {
    return storage_bucket_host_;
  }
  Readiness GetReadiness() const { return readiness_; }
  // Sets the readiness, marks when it changed the first time in the load
  // timing, and fires readystatechange at the document, as Blink's
  // Document::SetReadyState() does.
  void SetReadiness(Readiness readiness);
  // An element of the class that its namespace and name call for, as Blink's
  // Document::CreateRawElement() makes it: for the HTML namespace, the HTML
  // Standard's interface for the name, or HTMLElement while the Runtime lacks
  // that interface; for the SVG namespace, the interface of SVG for the name,
  // or SVGElement for a name it does not know; for MathML, MathMLElement;
  // and otherwise an Element. The tree builder and createElementNS() make
  // every element through it.
  Element* CreateElement(const std::optional<std::u16string>& namespace_uri,
                         const std::optional<std::u16string>& prefix,
                         const std::u16string& local_name);
  // The same with the is value of the element that cloning copies, which an
  // HTML element takes, but for one that an autonomous definition takes.
  Element* CreateElement(const std::optional<std::u16string>& namespace_uri,
                         const std::optional<std::u16string>& prefix,
                         const std::u16string& local_name,
                         const std::optional<std::u16string>& is);
  // The same with the registry that the definition is looked up in and that
  // the element keeps, null for none, which the element then waits for, as
  // Blink's CreateElement() with a registry. The others take the document's
  // registry, Blink's DefaultRegistry().
  Element* CreateElement(const std::optional<std::u16string>& namespace_uri,
                         const std::optional<std::u16string>& prefix,
                         const std::u16string& local_name,
                         const std::optional<std::u16string>& is,
                         mitto::CustomElementRegistry* registry);

  // Scoped custom element registries (custom_element_registry.h).
  // Its window's registry, which a tree that inherits its registry has.
  mitto::CustomElementRegistry* WindowCustomElementRegistry() const;
  // Gives it `registry`, or with null, none while it waits for a scoped one,
  // as initialize() does through Blink's TreeScope::SetCustomElementRegistry().
  void SetCustomElementRegistry(mitto::CustomElementRegistry* registry);
  // The DOM Standard's effective global custom element registry: its
  // registry if that is a window's, and else null.
  mitto::CustomElementRegistry* EffectiveGlobalCustomElementRegistry() const;
  // Whether a scoped registry has been used with it, before which no element
  // of it keeps a registry of its own, as Blink's
  // ScopedCustomElementRegistryUsed().
  bool ScopedCustomElementRegistryUsed() const {
    return scoped_custom_element_registry_used_;
  }
  void SetScopedCustomElementRegistryUsed() {
    scoped_custom_element_registry_used_ = true;
  }
  // The document that owns the contents of this document's template
  // elements: a new document of the same kind with no window, made the first
  // time one asks, and the document itself for such a document, as Blink's
  // EnsureTemplateDocument().
  Document& EnsureTemplateDocument();
  // Whether it is another document's template document.
  bool IsTemplateDocument() const { return template_document_host_; }
  // The document whose template document this is, or null.
  Document* TemplateDocumentHost() const {
    return template_document_host_.Get();
  }

  // The URLs a document resolves, as Blink's Document has them.
  //
  // The HTML Standard's document base URL: the frozen base URL of the first
  // base element with an href in tree order, else the fallback base URL. A
  // base URL that is not valid is none, and about:blank for those who read
  // it.
  const GURL& BaseUrl() const;
  // Blink's Document::CompleteURL(): `url` resolved against the base URL,
  // with the query in the document's encoding, which every URL that the
  // document resolves goes through. An invalid GURL if it does not resolve.
  GURL CompleteUrl(std::u16string_view url) const;
  // The same, but an invalid GURL keeps the text that Blink's KURL keeps.
  GURL CompleteUrlKeepingFailure(std::u16string_view url) const;
  // The text that Blink's KURL keeps of a `url` that does not resolve, empty
  // for one that does.
  std::string UnresolvedUrlSpec(std::u16string_view url) const;
  // The HTML Standard's fallback base URL: the about base URL of a srcdoc
  // document, or of one whose URL matches about:blank, that has one, else the
  // document's URL.
  GURL FallbackBaseUrl() const;
  // The HTML Standard's about base URL, which a frame's about:blank document
  // takes from its creator or from the navigation's initiator, and a srcdoc
  // document from its parent, as Blink's fallback base URL is.
  void SetAboutBaseUrl(GURL url);
  // What an element's inline style parses in, but for its mode, as Blink's
  // Document::ElementSheet() gives it.
  scoped_refptr<const CssParserContext> ElementSheetParserContext();
  // The custom properties that the document has registered, or null for none
  // ever. Its Version() tells what depends on them of a change.
  const PropertyRegistry* GetPropertyRegistry() const {
    return property_registry_.get();
  }
  PropertyRegistry& EnsurePropertyRegistry();
  const GURL& AboutBaseUrl() const { return about_base_url_; }
  // Blink's Document::CookieURL(): the URL whose cookies the document's
  // CookieStore reads and writes, the document's own unless it took another,
  // as a frame's about:blank takes its creator's.
  GURL CookieUrl() const;
  void SetCookieUrl(GURL url) { cookie_url_ = std::move(url); }
  // Blink's ValidBaseElementURL(): the URL that the first base element with
  // an href gives, if it is valid.
  GURL ValidBaseElementUrl() const {
    return base_element_url_.is_valid() ? base_element_url_ : GURL();
  }
  // Blink's Document::ProcessBaseElement(), once a base element comes, goes,
  // or changes its href.
  void ProcessBaseElement();
  // When the document was made, as Blink's Document::GetStartTime().
  base::TimeTicks StartTime() const { return start_time_; }

  // What the document's scripts use.
  //
  // The async and in-order scripts, which it makes the first time.
  DocumentScriptRunner& GetScriptRunner();
  // Where a referrer policy comes from, as Blink's ReferrerPolicySource.
  enum class ReferrerPolicySource {
    kHttpHeader,
    kMetaTag,
  };
  // The document's referrer policy, which a request that leaves its own to
  // the document goes with: kDefault, Chrome's, unless the response's
  // Referrer-Policy or a meta element named referrer set one.
  FetchReferrerPolicy GetReferrerPolicy() const { return referrer_policy_; }
  // ExecutionContext::OutgoingReferrer(): the URL that the document's requests
  // go with now, or empty for none.
  std::string OutgoingReferrer() const;
  // ExecutionContext::ParseAndSetReferrerPolicy(): a header's last policy
  // that it names, or a meta element's one, with the legacy keywords, and
  // Chrome's console error for one that names none.
  void ParseAndSetReferrerPolicy(std::u16string_view policy,
                                 ReferrerPolicySource source);
  // The policy that a frame's about:blank or srcdoc document takes with the
  // policy container of its creator, its parent or its navigation's
  // initiator, as Chrome's browser hands it over.
  void SetReferrerPolicy(FetchReferrerPolicy policy) {
    referrer_policy_ = policy;
    policy_container_referrer_policy_ = policy;
  }
  // Whether the document's Cross-Origin-Embedder-Policy is compatible with
  // cross-origin isolation, network::CompatibleWithCrossOriginIsolated(): the
  // response's, or that of the policy container that it took.
  bool EmbedderPolicyIsolates() const { return embedder_policy_isolates_; }
  void SetEmbedderPolicyIsolates(bool isolates) {
    embedder_policy_isolates_ = isolates;
  }
  // For a top-level document: whether its Cross-Origin-Opener-Policy, as its
  // policy container holds it, is "same-origin", with COEP or not, under which
  // Chrome's browser opens a window that a document of another origin of its
  // page opens with no opener (CoopSuppressOpener()): its response's, as the
  // Session said with message 300, for a window's initial about:blank its
  // opener's, and for a blob: URL's document its initiator's.
  bool CoopSuppressesOpeners() const { return coop_suppresses_openers_; }
  void SetCoopSuppressesOpeners(bool suppresses) {
    coop_suppresses_openers_ = suppresses;
  }
  // Whether the Document-Policy of the document's own response says
  // expect-no-linked-resources: it takes none from another document, as
  // DocumentLoader::CreateDocumentPolicy() has it.
  bool ExpectsNoLinkedResources() const { return expects_no_linked_resources_; }
  void SetExpectsNoLinkedResources(bool expects) {
    expects_no_linked_resources_ = expects;
  }
  // Whether the document is credentialless, as its policy container's
  // is_credentialless says, which Chrome's browser fixes as its navigation
  // starts: its frame's element is credentialless, or its parent's document
  // is. window.credentialless says so.
  bool IsCredentialless() const { return credentialless_; }
  void SetCredentialless(bool credentialless) {
    credentialless_ = credentialless;
  }
  // Whether the nonce of the top-level document's credentialless frames keys
  // its storage and requests, as Chrome's browser has
  // RenderFrameHostImpl::IsCredentialless(): as credentialless, but for a
  // frame's initial about:blank, which keeps its parent's, as the browser hears
  // of the frame's element only after the frame is made.
  bool InCredentiallessPartition() const { return credentialless_partition_; }
  void SetInCredentiallessPartition(bool in_partition) {
    credentialless_partition_ = in_partition;
  }
  // For a top-level document: the nonce of the credentialless frames under
  // it, as Chrome's PageImpl keeps one for each main document, made at the
  // first ask.
  const base::UnguessableToken& CredentiallessNonce() const;
  // Whether a new entry of the document in the session history keeps its URL
  // from other documents' Navigation API entries, as Chrome's browser takes
  // it from the policy container: for a policy of no-referrer or origin that
  // the response gave.
  bool ProtectsUrlInNavigationApi() const;

  // What fetches the document's subresources, such as its images.
  ResourceFetcher& Fetcher();
  bool HasFetcher() const { return fetcher_.Get() != nullptr; }
  // The fetcher if the document has made one, as a const document reads it.
  ResourceFetcher* ExistingFetcher() const { return fetcher_.Get(); }
  // The HTML Standard's currentScript, as Blink keeps it for scripts that
  // run inside others.
  void PushCurrentScript(Element* element);
  void PopCurrentScript(Element* element);
  // Whether no style sheet blocks scripts.
  bool IsScriptExecutionReady() const {
    return pending_script_blocking_stylesheets_ <= 0;
  }
  // Blink's PendingSheetType: what a style sheet that loads holds back.
  enum class PendingSheetType {
    kNone,
    // Nothing: one whose media does not match, or an alternate one.
    kNonBlocking,
    // Rendering, but not scripts: one that a script inserted.
    kDynamicRenderBlocking,
    // Scripts, and rendering before the body or the parser in it: one that
    // the parser inserted.
    kBlocking,
  };
  // StyleEngine::AddPendingBlockingSheet() and RemovePendingBlockingSheet()
  // of a sheet that `owner`, a link, a style element or a processing
  // instruction, loads: one of type kBlocking blocks scripts, and before the
  // body rendering, or in it the parser. Removing the last that blocks scripts
  // lets the scripts that wait for them run, from a task, as
  // Document::DidLoadAllScriptBlockingResources() posts it.
  void AddPendingBlockingSheet(Node& owner, PendingSheetType type);
  void RemovePendingBlockingSheet(Node& owner, PendingSheetType type);
  // What holds the load event back, such as an async script that has not
  // run. Once nothing does, CheckCompleted() runs from a task, as Blink's
  // load event delay timer runs it.
  void IncrementLoadEventDelayCount() { ++load_event_delay_count_; }
  void DecrementLoadEventDelayCount();
  // Blink's CheckLoadEventSoon(): CheckCompleted() from a task of the DOM
  // manipulation task source, unless one waits.
  void CheckLoadEventSoon();
  // The same, but checks the load event at once, from a task that a delay
  // held, such as an image's load event.
  void DecrementLoadEventDelayCountAndCheckLoadEvent();
  bool IsDelayingLoadEvent() const { return load_event_delay_count_ > 0; }

  // How the document loads, as Blink's Document and its frame's loader see
  // it.
  //
  // The parser that loads the document, its response's or the
  // script-created one of open(), until the document has loaded, and null
  // otherwise.
  DocumentParser* Parser() const { return parser_.Get(); }
  // ScriptController::EventHandlerPosition(): where the document's parser is,
  // while it has one, for the handlers that content attributes set, and the
  // start of the markup otherwise.
  MarkupPosition EventHandlerPosition() const;
  // Where the document's scriptable parser is while it has one and no write()
  // runs, as Blink's StyleElement and IsStyleAttributeChangeAllowed() take
  // GetScriptableDocumentParser()->GetTextPosition() for the place of a style
  // element or a style attribute, and nothing otherwise.
  std::optional<MarkupPosition> ParserPositionOutsideWrite() const;
  // The place that Blink's CaptureSourceLocation() gives a window's document
  // while no script runs: where its scriptable parser is while it parses at a
  // line, outside a write(), and nothing otherwise.
  std::optional<MarkupPosition> ParsingLinePosition() const;
  // Document::OpenForNavigation(): a parser for the document's response,
  // which `client` feeds, with the document loading.
  DocumentParser& OpenForNavigation(
      DocumentParser::Client& client,
      DocumentParser::Kind kind = DocumentParser::Kind::kHtml);
  // Document::CancelParsing(), as stopping the document's loading does: the
  // parser goes, the document is complete, and open() and write() do nothing
  // from then on if a parser was parsing.
  void CancelParsing();
  ParsingState GetParsingState() const { return parsing_state_; }
  // Document::FinishedParsing(), once the parser is done: DOMContentLoaded,
  // a microtask checkpoint, then CheckCompleted() for a document of a window.
  void FinishedParsing();
  // Document::WillInsertBody(), as the parser inserts the body, or a frameset
  // comes in its place: the fetches that waited for it start, and a document
  // with something to show begins rendering, once nothing blocks it.
  void WillInsertBody();
  // The render-blocking element set of an HTML document of a window, as
  // Blink's RenderBlockingResourceManager keeps it, and null for any other
  // document, which nothing blocks the rendering of.
  RenderBlockingResourceManager* GetRenderBlockingResourceManager() const {
    return render_blocking_resource_manager_.Get();
  }
  // Document::RenderBlockingResourceUnblocked(), as an element leaves the
  // set: the document begins rendering if its body is there and nothing else
  // blocks it.
  void RenderBlockingResourceUnblocked();
  // Whether a link of rel=expect waits for an element to be parsed, which the
  // render-blocking element set says, as Blink's
  // HasPendingExpectLinkElements() reads it before it asks the set.
  bool HasPendingExpectLinkElements() const {
    return has_render_blocking_expect_link_elements_;
  }
  void SetHasRenderBlockingExpectLinkElements(bool flag) {
    has_render_blocking_expect_link_elements_ = flag;
  }
  // Document::OnPrepareToStopParsing(), as the HTML parser is about to stop,
  // once the document is interactive: the links of rel=expect that still
  // wait wait no more.
  void OnPrepareToStopParsing();
  // Document::CheckCompleted(): complete, and the window's load event, once
  // parsing has finished and nothing holds the load event back.
  void CheckCompleted();
  // The load timing of the window's navigation, which the readiness, the
  // parser's end and the load event mark, each the first time.
  void SetLoadTiming(DocumentLoadTiming* timing);
  // What runs each time the window's load event has been dispatched.
  void SetDidDispatchLoadEvent(base::RepeatingClosure did_dispatch) {
    did_dispatch_load_event_ = std::move(did_dispatch);
  }
  // What tells Chrome's browser of the document's icons, as
  // LocalFrame::UpdateFaviconURL() sends them, which the Page program gives
  // the top-level frame's document alone.
  void SetUpdateFaviconURL(base::RepeatingClosure update) {
    update_favicon_url_ = std::move(update);
  }
  // LocalFrame::UpdateFaviconURL(): runs that once the load event is done,
  // as an icon link that changes and the end of a navigation within the
  // document ask.
  void UpdateFaviconURL();
  // What runs once, just before the window's next load event, as the XML
  // tree viewer's isolated world's onload does in Blink.
  void RunBeforeLoadEvent(base::OnceClosure closure) {
    run_before_load_event_ = std::move(closure);
  }
  // Whether the document has made an element of the HTML, SVG or MathML
  // namespace, as Blink's SawElementsInKnownNamespaces() says.
  bool SawElementsInKnownNamespaces() const {
    return saw_elements_in_known_namespaces_;
  }
  // Whether write() or writeln() runs.
  bool IsInDocumentWrite() const { return write_recursion_depth_ > 0; }

  // What a navigation does to the document, as Blink's Document has it.
  LoadEventProgress GetLoadEventProgress() const {
    return load_event_progress_;
  }
  void SetLoadEventProgress(LoadEventProgress progress) {
    load_event_progress_ = progress;
  }
  // Whether no frame under the document's still loads, which its load event
  // waits for, as Blink's AllDescendantsAreComplete() says.
  bool AllDescendantsAreComplete() const;
  bool LoadEventFinished() const {
    return load_event_progress_ >= LoadEventProgress::kLoadEventCompleted;
  }
  bool LoadEventStillNeeded() const {
    return load_event_progress_ == LoadEventProgress::kLoadEventNotRun;
  }
  // How the navigation that loads the document goes in the session history, as
  // Blink's DocumentLoader::LoadType() says until
  // FrameLoader::DidFinishNavigation() makes it kStandard. Its frame's load
  // timing cannot keep it: the next navigation restarts that as it starts.
  FrameLoadType LoadType() const { return load_type_; }
  void SetLoadType(FrameLoadType type) { load_type_ = type; }
  // Document::CheckCompletedInternal() once the load event has run: the
  // frame has finished loading, as Blink's DocumentLoader::SentDidFinishLoad()
  // says, once the frames that the load event's listeners started have loaded
  // too, and FrameLoader::DidFinishNavigation() follows. A frame that goes has
  // its parent check at once, as Blink's FrameLoader::DidFinishNavigation()
  // does for a frame that LocalFrame::Detach() takes away, before
  // document.open(), which removes the frame, starts its parser again.
  void CheckDidFinishLoad();
  bool SentDidFinishLoad() const { return sent_did_finish_load_; }
  // FrameLoader::RestoreScrollPositionAndViewState(), once the document has its
  // load type and its window the entry.
  void RestoreScrollPosition();
  // FrameLoader::DidFinishNavigation() for the load type: it is kStandard once
  // the frame has finished loading and no intercepted navigation is ongoing. A
  // document that a traversal loads keeps it until it finishes, though
  // document.open() has had the document load again since.
  void DidFinishNavigation();
  // Whether the Session has heard that the document stopped loading, as
  // Chrome's browser hears DidStopLoading(): from its load event, which has
  // started, from window.stop() before it, or from a navigation that the
  // browser dropped, while a parse that a planned form submission or a
  // navigation's start cancelled leaves it loading. A parser that starts, as
  // document.open() makes one, has it load anew.
  bool HasStoppedLoading() const { return stopped_loading_; }
  void SetStoppedLoading() { stopped_loading_ = true; }
  // Document::ProcessJavaScriptUrl()'s list: the sources of the javascript:
  // URLs that wait for the task that runs them, which document.open() and
  // CancelParsing() cancel, with that task. Adding returns the number of the
  // task that the caller posts, where none waits for the list yet, and the
  // task takes the list only while it is the one that the list waits for:
  // one that a cancel left behind gets nothing, as Blink's never runs.
  std::optional<uint64_t> AddPendingJavaScriptUrl(std::u16string source);
  std::optional<std::vector<std::u16string>> TakePendingJavaScriptUrls(
      uint64_t task);
  bool HasPendingJavaScriptUrls() const {
    return !pending_javascript_urls_.empty();
  }
  // CancelPendingJavaScriptUrls(): the list goes, with its task, as a form's
  // submission to the frame cancels it too.
  void CancelPendingJavaScriptUrls();
  // Blink's IsFrameSet(): an HTML document whose body is a frameset.
  bool IsFrameSet() const;
  // The load of the window's frame's element that a fragment navigation of
  // another origin's document makes, which the next takes the place of.
  uint64_t TakeOwnerLoad() { return ++owner_load_; }
  uint64_t OwnerLoad() const { return owner_load_; }
  // Whether beforeunload, pagehide, the visibilitychange of unloading or
  // unload is being dispatched, while which no navigation starts, and which.
  bool PageDismissalEventBeingDispatched() const {
    return PageDismissal() != PageDismissalType::kNoDismissal;
  }
  PageDismissalType PageDismissal() const;
  // Whether it is the Page's initial about:blank, whose load finished as it
  // was made, as Blink's initial empty document's does.
  bool IsInitialEmptyDocument() const { return initial_empty_; }
  void SetInitialEmptyDocument();
  // Whether Blink's DocumentLoader::GetHistoryItem() would give one for it,
  // which LocalFrame::Reload() needs: not for the initial about:blank, which
  // FrameLoader::Init() commits with none, until a navigation within it gives
  // it one, as UpdateForSameDocumentNavigation() does, which document.open()
  // does not.
  bool LoaderHasHistoryItem() const { return loader_has_history_item_; }
  void SetLoaderHasHistoryItem() { loader_has_history_item_ = true; }
  // Blink's DocumentLoader's http_body_ and http_content_type_ while its
  // http_method_ is POST: the form's POST that the document's navigation sent
  // last, which each entry of the document takes for a reload to send again
  // (SetHistoryItemStateForCommit()), and which pushState(), replaceState()
  // and an intercepted navigation end, as they make the method GET. Chrome's
  // back/forward cache keeps no document whose method is not GET.
  const scoped_refptr<const base::RefCountedString>& LoaderPostBody() const {
    return loader_post_body_;
  }
  const std::string& LoaderPostContentType() const {
    return loader_post_content_type_;
  }
  void SetLoaderPost(scoped_refptr<const base::RefCountedString> body,
                     std::string content_type) {
    loader_post_body_ = std::move(body);
    loader_post_content_type_ = std::move(content_type);
  }
  // Blink's Document::SetTransformSource(): the tree that the document's
  // xml-stylesheet transform reads, its source as the parser received it,
  // which the parser leaves it at its end (document_xslt.h).
  void SetTransformSource(std::unique_ptr<TransformSource> source);
  TransformSource* GetTransformSource() const {
    return transform_source_.get();
  }
  // DocumentXSLT::HasTransformSourceDocument(): whether it is the result of
  // such a transform, which no transform of its own then replaces.
  bool IsXsltResult() const { return is_xslt_result_; }
  void SetIsXsltResult() { is_xslt_result_ = true; }
  // IsCAPAlert(): whether its parser's first element, or the root element of
  // a tree that a transform of it read, was an `alert` of the Common Alerting
  // Protocol's namespace, which XSLT's deprecation banner tells apart.
  bool IsCapAlert() const { return is_cap_alert_; }
  void SetIsCapAlert() { is_cap_alert_ = true; }
  // Node::RemoveAllEventListenersRecursively() and the window's, as
  // document.open() erases them and LocalDOMWindow::FrameDestroyed() as its
  // frame goes or navigates to another window.
  void RemoveAllEventListenersRecursively();
  // Whether its frame had loaded nothing but its initial about:blank, or the
  // about:blank that the first navigation commits at once, when it was made:
  // the opposite of Blink's FrameLoader::HasLoadedNonInitialEmptyDocument(),
  // which document.open() leaves as it was, though it ends the document's
  // being the initial empty one.
  bool IsInitialOrSynchronousAboutBlank() const {
    return initial_or_synchronous_about_blank_;
  }
  void SetSynchronousAboutBlank() {
    initial_or_synchronous_about_blank_ = true;
  }
  // Whether document.open() has opened it, which ends its frame's initial
  // status in Chrome's browser (RenderFrameHostImpl's
  // DidOpenDocumentInputStream()).
  bool WasOpened() const { return opened_; }
  // Blink's FrameLoader::IsOnInitialEmptyDocument(), the HTML Standard's "is
  // initial about:blank": whether it is its frame's initial about:blank, or
  // the about:blank that the first navigation commits at once, which
  // document.open() has not opened.
  bool IsOnInitialEmptyDocument() const {
    return initial_or_synchronous_about_blank_ && !opened_;
  }
  // Document::DispatchBeforeUnloadEvent(): fires beforeunload at the window,
  // with the document as its target, if the document has a body. Returns
  // whether the navigation goes on, which it does even when the page cancels
  // the event. Chrome says in the console that it asks no user who has never
  // activated the frame, and asks any other once for a navigation, which
  // `did_allow_navigation` keeps across the frames; a Page answers for the user
  // that they leave.
  bool DispatchBeforeUnloadEvent(bool& did_allow_navigation);
  // Document::BeforeUnloadDoneWillUnload(): once no document has kept the
  // navigation from going on, it will unload, so its load event never fires.
  void BeforeUnloadDoneWillUnload();
  // Document::Abort(): CancelParsing(), so that nothing more of the body is
  // parsed, and the document is complete, with readystatechange, whose load
  // event then never fires, as a navigation that starts while it loads has
  // it.
  void Abort();
  // Document::DispatchUnloadEvents(): the parser stops for good, then
  // pagehide at the window, visibilitychange at the document while the page
  // is visible, and unload at the window, once a navigation's document is
  // about to take its place.
  void DispatchUnloadEvents();
  // What the back/forward cache does to the document of the window that it
  // keeps, as Blink's WebViewImpl::SetPageLifecycleStateInternal() has it:
  //
  // DispatchPagehide() with persisted true at the window, then the page goes
  // hidden, with visibilitychange at the document if it was visible.
  void HideForBackForwardCache();
  // The page goes hidden as its window closes, as Chrome's browser hides a
  // WebContents before it closes it: visibilitychange at the document if it
  // was visible, so that its unload events that follow have none.
  void HideForClose();
  // Document::DispatchFreezeEvent(): freeze at the document.
  void DispatchFreezeEvent();
  // FrameFetchContext::CanRequest(): whether the document's freeze event runs,
  // in which no request but a keepalive one starts, as the console then says
  // of the one for `url`.
  bool RefusesRequestWhileFreezing(const GURL& url);
  // Whether RefusesRequestWhileFreezing() refuses a request, which it then
  // tells the console.
  bool FreezingInProgress() const { return freezing_in_progress_ && window_; }
  // LocalFrame::DidResume()'s resume at the document, once the page thaws.
  void DispatchResumeEvent();
  // The page shows again, with visibilitychange at the document, as Page's
  // visibility goes back to visible.
  void ShowFromBackForwardCache();
  // DispatchPersistedPageshowEvent(): pageshow with persisted true at the
  // window, whose timeStamp is `navigation_start`, the restore's.
  void DispatchPersistedPageshowEvent(base::TimeTicks navigation_start);
  // Whether CancelParsing() stopped a parser that was parsing, as Blink's
  // sticky kParserAborted says, which keeps the page out of the back/forward
  // cache.
  bool ParserAborted() const { return parser_aborted_; }

  // When its unload event started and ended, null until it has.
  base::TimeTicks UnloadEventStart() const { return unload_event_start_; }
  base::TimeTicks UnloadEventEnd() const { return unload_event_end_; }
  // The refresh that the document's response or a meta element asks for,
  // made the first time.
  HttpRefreshScheduler& GetHttpRefreshScheduler();

  // The element that :target matches, which the fragment of the document's
  // URL indicates, as Blink's CSS target.
  Element* CssTarget() const { return css_target_.Get(); }
  // ElementFragmentAnchor::TryCreate(): the CSS target becomes the element that
  // the fragment of `url` indicates, or none, once the document has finished
  // parsing and after each navigation within it. If `should_scroll`, the
  // indicated part is revealed: each closed details element around it opens,
  // and each ancestor hidden "until-found" gets beforematch and shows. Then the
  // anchor scrolls to it and gives it the focus. Returns null if there is
  // nothing to scroll to.
  ElementFragmentAnchor* TryCreateFragmentAnchor(const GURL& url,
                                                 bool should_scroll);

  // The language that the response's Content-Language and a content-language
  // meta give the document, as Blink's Document::SetContentLanguage() keeps
  // it: the last that was set, which removing the meta leaves.
  const std::optional<std::u16string>& ContentLanguage() const {
    return content_language_;
  }
  void SetContentLanguage(std::u16string language);

  // Document::IsActive(): a window whose context still runs shows it.
  bool IsCurrentDocumentOfItsWindow() const;

  // StyleEngine::SetNeedsActiveStyleUpdate(): the style sheets of the tree of
  // `tree_root`, the document or one of its shadow roots, are others, or one of
  // them has other rules, media or titles, or is disabled or no longer is.
  void DidChangeStyleSheets(Node& tree_root);
  // The sheets that the tree of `tree_root`, a document or a shadow root,
  // adopts.
  static std::vector<CSSStyleSheet*> AdoptedStyleSheetsOf(Node& tree_root);
  // StyleEngine::AddStyleSheetCandidateNode() and
  // RemoveStyleSheetCandidateNode(): an element that can have a style sheet
  // came to the tree of `tree_root`, or left it, which is a change of its
  // sheets too.
  void DidChangeStyleSheetCandidates(Node& tree_root);
  // StyleEngine::dirty_tree_scopes_: the tree of `shadow_root`, which is
  // connected, has sheets that no style may have asked for yet. Only the
  // document of a frame whose element is in this process counts them.
  void MarkStyleSheetsDirty(ShadowRoot& shadow_root);
  // An import came into a copy of a sheet of the tree of `tree_root`, which
  // tells its owner nothing, as in Chrome: the rules apply, and the list of the
  // sheets stays as it was.
  void DidLoadImportOfCopy(Node& tree_root);
  // The sheets that its `style` elements share.
  InlineStyleSheetCache& GetInlineStyleSheetCache() {
    return inline_style_sheet_cache_;
  }
  // The name of the preferred set of style sheets, whose titled sheets apply
  // where those of other titles do not: the first that a sheet's title or the
  // default-style meta gives, and "" before that.
  // https://drafts.csswg.org/cssom/#preferred-css-style-sheet-set-name
  const std::u16string& PreferredStyleSheetSetName() const {
    return preferred_style_sheet_set_name_;
  }
  void SetPreferredStyleSheetSetNameIfNotSet(std::u16string_view name);

  // The live ranges and node iterators of the document, which the DOM tells
  // as its trees change, made when one is first attached.
  AttachedTraversals& Traversals();
  // Null while none was ever attached, so that a change costs nothing then.
  AttachedTraversals* ExistingTraversals() const { return traversals_.Get(); }
  // LocalFrame::GetEventHandler(), which Blink clears for each document of its
  // frame, made when the mouse first comes, and the same or null before.
  EventHandler& EnsureEventHandler();
  EventHandler* ExistingEventHandler() const { return event_handler_.Get(); }
  // The selection of the document while its window's frame shows it
  // (frame_selection.h), made when getSelection() first asks for one, which
  // the DOM tells of its changes from then on.
  FrameSelection& EnsureFrameSelection();
  FrameSelection* ExistingFrameSelection() const {
    return frame_selection_.Get();
  }
  // What its edits leave to undo (editor.h), made when one first asks.
  Editor& EnsureEditor();
  Editor* ExistingEditor() const { return editor_.Get(); }
  // Whether a script's execCommand() runs.
  bool IsRunningExecCommand() const { return is_running_exec_command_; }

  // The plugin updates of the document's object and embed elements, as
  // Blink's Document and LocalFrameView keep them (html_plugin_element.h),
  // made when one is first inserted into a document of a window.
  PluginUpdates& GetPluginUpdates();
  // Document::HaveRenderBlockingStylesheetsLoaded(): no style sheet that
  // blocks rendering is left to load.
  bool HaveRenderBlockingStylesheetsLoaded() const;
  // Document::HaveRenderBlockingResourcesLoaded(): nothing that blocks
  // rendering is left.
  bool HaveRenderBlockingResourcesLoaded() const;

  // The open popovers of the auto and hint types, the topmost last, as
  // Blink's PopoverAutoStack() and PopoverHintStack() keep them, and the
  // popover that the hint stack opened from, if any.
  HeapVector<HTMLElement>& PopoverAutoStack() { return popover_auto_stack_; }
  HeapVector<HTMLElement>& PopoverHintStack() { return popover_hint_stack_; }
  // The dialogs that are open in the document, the last to open last.
  HeapVector<HTMLDialogElement>& AllOpenDialogs() { return all_open_dialogs_; }
  // The modal dialogs, the open popovers and those that are leaving, the
  // topmost last. The backdrop of each, which Blink has here too, is right
  // below it.
  const HeapVector<Element>& TopLayerElements() const {
    return top_layer_elements_;
  }
  void AddToTopLayer(Element& element);
  // `element`, which has closed, leaves once a style gives it `overlay: none`,
  // which a transition can put off.
  void ScheduleForTopLayerRemoval(Element& element, TopLayerReason reason);
  // IsScheduledForTopLayerRemoval() for this reason, or for any.
  bool IsLeavingTopLayer(const Element& element, TopLayerReason reason) const;
  bool IsLeavingTopLayer(const Element& element) const;
  // RemoveFromTopLayerImmediately()
  void RemoveFromTopLayer(Element& element);
  HTMLElement* PopoverHintStackParent() const {
    return popover_hint_stack_parent_.Get();
  }
  void SetPopoverHintStackParent(HTMLElement* parent);
  // The open popover that each invoker points to, as Blink's InvokerData has
  // one for it, for Element::GetOpenPopoverTarget().
  HeapVector<HTMLElement>& InvokedPopovers() { return invoked_popovers_; }
  // Whether a popover is being shown, and how many are being hidden, as
  // Blink's PopoverShowing() and PopoverHidingNestingCount() keep it.
  bool PopoverShowing() const { return popover_showing_; }
  void SetPopoverShowing(bool showing) { popover_showing_ = showing; }
  int PopoverHidingNestingCount() const {
    return popover_hiding_nesting_count_;
  }
  void IncrementPopoverHidingNestingCount() { ++popover_hiding_nesting_count_; }
  void DecrementPopoverHidingNestingCount() { --popover_hiding_nesting_count_; }
  // The root of a subtree that left the document while its popovers hide,
  // whose nodes count as connected meanwhile, as Blink's nodes are until
  // their own RemovedFrom().
  Node* PopoverRemovalRoot() const { return popover_removal_root_.Get(); }
  // The document's Content-Security-Policies, which its window's
  // ExecutionContext gives, as Blink's DocumentLoader makes one for each
  // document that a window shows.
  ContentSecurityPolicy* GetContentSecurityPolicy();
  // Gives the document the Content-Security-Policies that its policy container
  // holds as it commits, as Blink's DocumentLoader::CreateCSP() does: its
  // response's, or for a local URL's document its creator's or initiator's,
  // which GetContentSecurityPolicy()->GetParsedPolicies() of that document
  // gives. Every document that commits takes them here, and its console hears
  // what their parser found wrong.
  void InitContentSecurityPolicies(
      std::vector<network::ContentSecurityPolicy> policies);
  // Whether the document's response delivered a Content Security Policy in a
  // header, enforced or report-only, as Blink's HasHeaderDeliveredPolicy()
  // says, or its creator's that it took did.
  bool HasHeaderDeliveredContentSecurityPolicy();
  // Whether moveBefore() is moving a node, whose removal and insertion keep
  // its state, as Blink's StatePreservingAtomicMoveInProgress() says.
  bool StatePreservingAtomicMoveInProgress() const {
    return state_preserving_atomic_move_in_progress_;
  }
  void SetStatePreservingAtomicMoveInProgress(bool value) {
    state_preserving_atomic_move_in_progress_ = value;
  }
  void SetPopoverRemovalRoot(Node* root) { popover_removal_root_ = root; }
  // The MIME type that contentType gives, which an XML document and the loader
  // of a response set as Blink's SetMimeType() does.
  void SetContentType(std::u16string content_type) {
    content_type_ = std::move(content_type);
  }

 protected:
  Node* CloneWithoutChildren(Document& document) const override;
  // A new document of the same class, which a copy starts from, as Blink's
  // CloneDocumentWithoutChildren() makes it.
  virtual Document* CloneDocumentWithoutChildren() const;

 private:
  using LayoutReasons = base::
      EnumSet<LayoutReason, LayoutReason::kMinValue, LayoutReason::kMaxValue>;

  // The collector's weak callback for pointer_raw_update_nodes_.
  void ProcessPointerRawUpdateNodes(const cppgc::LivenessBroker& broker);
  // Its window's frames wait for its autofocus candidates, if any, while it
  // is the window's document.
  void AutofocusCandidatesChanged();
  enum class LayoutTreeUpdate {
    kForAllElements,
    // For one whose style a script reads. This lays out only for images that
    // wait for the size of a container, as the script can tell from an anchored
    // box whether it was laid out.
    kForOneElement,
    // For all, with the documents around laid out, or in a layout of the next.
    kAfterDocumentsAround,
  };
  // UpdateStyleAndLayoutTree() for the document alone, whose element around it
  // has its style.
  void UpdateLayoutTreeAndImages(LayoutTreeUpdate update);
  // UpdateStyleAndLayout() for the documents around a frame's, whose layout
  // gives its viewport its size. False if there is none that is to be laid out.
  bool LayOutDocumentsAround();
  // UpdateStyleAndLayout() for that of `owner`, which holds the document's
  // frame. While this document is updated for hidden content, that is too if
  // `owner` had a box before.
  void UpdateDocumentOf(HTMLFrameOwnerElement& owner);
  // Opens the hidden content that this update is for, once the boxes are up to
  // date. Returns whether some of it was shut.
  bool OpenHiddenContent();
  // LayOutBoxTree(), and again for what that has hidden and this update is for.
  void LayOutBoxTreeAndHiddenContent();
  // Whether the element that holds the frame takes its size from the document.
  bool SizesElementOfFrame() const;
  // Takes what has closed out of the top layer if its last style leaves it no
  // place there. Returns whether there was any.
  bool RemoveFinishedTopLayerElements();
  // Something is about to use the first animation of the document.
  void WillAnimateStyles();
  // LocalFrameView::UpdateStyleAndLayoutInternal() from its layout on.
  void LayOutBoxTree();
  // Whether Chrome's last frame has laid out what is there now, though a frame
  // here may not have, so that what it found after that counts by now.
  bool HasStateOfLastFrame() const;
  // What Chrome's last frame did after that layout, once DidLayout() has: the
  // snapshots, and what fitted at the scroll offsets that it used. Asks for a
  // frame instead if none has come since the last change.
  void CatchUpWithLastFrame();
  // Brings the boxes of the SVG documents in its objects and embeds up to
  // date, whose size those take. Chrome's last frame has done so.
  void UpdateSVGDocumentsInFrames();
  // Has each client take its snapshot. Returns whether one no longer holds.
  bool UpdatePostLayoutSnapshots();
  // Has the next frame take them if one would no longer be the same.
  void RequestNextPostLayoutSnapshots();
  // Which of the window's requests, RequestLayoutInFrame() or
  // RequestLayoutForChange(), has a frame update the boxes for `reason`.
  enum class LayoutRequest { kInFrame, kForChange };
  void RequestLayout(LayoutReason reason, LayoutRequest request);
  // What RequestLayoutInFrame() asked for.
  void UpdateLayoutInFrame();
  // Whether `reason` takes the geometry of the boxes, which are up to date, and
  // not the boxes alone.
  bool NeedsLayoutFor(LayoutReason reason) const;
  // The next frame looks for `reasons` at the documents in this one's frames,
  // at any depth, that wait for a change with one of them.
  void RequestLooksInFrames(LayoutReasons reasons);
  // DidFinishNavigation() where there is nothing more that the frame waits for.
  void DidFinishLoadType();
  // What a layout does at its end, after which the viewport may show less or
  // more of its content.
  void DidLayout();
  // Whether `element` or one around it has got a style since the last update
  // that `asks_for_load` is true for.
  bool HasNewStyle(
      const Element& element,
      base::FunctionRef<bool(const ComputedStyle&)> asks_for_load) const;
  // Brings the style of the element that holds the document's frame up to date,
  // if there is one, as the document's own styles go by it.
  void UpdateStyleOfFrameOwner();
  // Blink's update of the styles at the end of FinishedParsing() lays out the
  // document around a frame's if the styles in the frame go by the viewport or
  // by a layout, so that the viewport has its first size before the load event.
  // Here that is so where a page can tell, and otherwise noted. The styles are
  // made for it only if somebody listens for `resize` by now or a rule asks for
  // a container.
  void UpdateViewportAfterParsing();
  bool HasViewportDependentMediaQueries();
  void EvaluateMediaQueryListIfNeeded();
  // Brings the animations to the time of the clock, as the styles go by them.
  void UpdateAnimationTimingIfNeeded();
  // What UpdateHoverActiveState() does with the element that the button is down
  // on, and with the one that the mouse is over.
  void UpdateActiveState(bool is_active,
                         bool update_active_chain,
                         Element* new_active_element);
  void UpdateHoverState(Element* inner_element_in_document);
  // The list of `tree_root`, the document or one of its shadow roots, or null
  // until something has asked for it.
  static StyleSheetList* ExistingStyleSheetsOf(Node& tree_root);
  // Makes the rules of that tree anew for the next style.
  void DidChangeRulesOf(Node& tree_root);
  // Finds the rules of the shadow trees that MarkStyleSheetsDirty() was called
  // for since the last call.
  void UpdateRulesOfShadowTrees(StyleEngine& engine);
  // The document's policy changed, which the entry it is at in the session
  // history takes.
  void DidChangeReferrerPolicy();
  std::u16string BodyAttribute(std::u16string_view name) const;
  // Blink's SetBodyAttribute(): nothing for a frameset, no body, or the value
  // it already has.
  void SetBodyAttribute(std::u16string_view name, const std::u16string& value);
  friend class IgnoreDestructiveWriteCountIncrementer;
  friend class IgnoreOpensDuringUnloadCountIncrementer;
  friend class ThrowOnDynamicMarkupInsertionCountIncrementer;

  void ThrowCookiesDenied(bindings::ExceptionState& exception_state) const;
  // The document-open steps, from an `entered_window` that may be null, and
  // what they do once the checks have passed, as Blink splits them.
  void Open(Window* entered_window, bindings::ExceptionState& exception_state);
  void Open();
  // close() once its checks have passed: the end of a script-created parser's
  // input.
  void Close();
  // Document::ImplicitOpen(): the document emptied and loading, with a new
  // parser.
  DocumentParser& ImplicitOpen(
      DocumentParser::Client* client,
      DocumentParser::Kind kind = DocumentParser::Kind::kHtml);
  void DetachParser();
  // visibilitychange and webkitvisibilitychange at the document, as the
  // page's visibility changes.
  void DispatchVisibilityChange();
  // The page went hidden or shows again: its entry in the window's Performance
  // Timeline, and visibilitychange.
  void DidChangePageVisibility();
  // Document::BeginLifecycleUpdatesIfRenderingReady(): the window begins
  // rendering once nothing blocks it.
  void BeginLifecycleUpdatesIfRenderingReady();
  // write(), once the strings are one.
  void Write(const std::u16string& text,
             Window* entered_window,
             bindings::ExceptionState& exception_state);
  // Document::DispatchLoadEventAndFinalize().
  void DispatchLoadEventAndFinalize();
  // Blink's Document::UpdateBaseURL().
  void UpdateBaseUrl();

  HTMLCollection* Collection(cppgc::Member<HTMLCollection>& cached,
                             HTMLCollection::Type type);

  const bool is_html_;
  uint64_t dom_tree_version_ = 0;
  uint64_t flat_tree_version_ = 0;
  std::optional<uint32_t> task_of_flat_tree_change_;
  // The origin it took from the document that made it, if any.
  std::optional<url::Origin> origin_;
  SandboxFlags sandbox_flags_ = SandboxFlags::kNone;
  bool is_in_sandboxed_process_ = false;
  bool can_navigate_top_ = true;
  uint64_t owner_load_ = 0;
  bool keeps_origin_of_earlier_url_ = false;
  // The first opaque origin that its URL gave, which it keeps.
  mutable std::optional<url::Origin> opaque_origin_;
  // What document.domain set, shared with the documents that document.open()
  // aliased; null until either happens.
  scoped_refptr<base::RefCountedData<std::optional<std::string>>> dom_domain_;
  // UrlOrigin(), until the URL changes.
  mutable std::optional<std::u16string> url_origin_;
  std::u16string content_type_;
  std::optional<std::u16string> xml_encoding_;
  std::optional<std::u16string> xml_version_;
  StandaloneStatus xml_standalone_ = StandaloneStatus::kStandaloneUnspecified;
  bool has_xml_declaration_ = false;
  bool allow_declarative_shadow_roots_ = true;
  bool saw_elements_in_known_namespaces_ = false;
  // The registry that SetCustomElementRegistry() gave, and whether it gave
  // none, as Blink's TreeScope keeps them.
  cppgc::Member<mitto::CustomElementRegistry> custom_element_registry_;
  bool waiting_for_custom_element_registry_ = false;
  bool scoped_custom_element_registry_used_ = false;
  base::OnceClosure run_before_load_event_;
  // How many times each named item was added and not yet removed, and the
  // named items in the order in which they came.
  std::map<std::u16string, int> named_item_counts_;
  std::vector<std::u16string> named_items_;
  // How many elements of the tree have each ID.
  std::map<std::u16string, int> id_counts_;
  bool may_have_mutation_observers_ = false;
  const base::TimeTicks start_time_ = base::TimeTicks::Now();
  bool design_mode_ = false;
  bool is_running_exec_command_ = false;
  CompatibilityMode compat_mode_ = CompatibilityMode::kNoQuirks;
  bool compat_mode_locked_ = false;
  std::u16string url_ = u"about:blank";
  bool url_is_null_ = false;
  bool url_given_ = false;
  std::string encoding_ = "UTF-8";
  bool encoding_detected_heuristically_ = false;
  bool saw_decoding_error_ = false;
  std::optional<base::Time> last_modified_;
  // A document that no parser is loading is complete, as Blink's starts.
  Readiness readiness_ = Readiness::kComplete;
  std::u16string referrer_;
  int32_t http_status_code_ = 0;
  bool initial_empty_ = false;
  bool initial_or_synchronous_about_blank_ = false;
  bool loader_has_history_item_ = true;
  scoped_refptr<const base::RefCountedString> loader_post_body_;
  std::string loader_post_content_type_;
  bool opened_ = false;
  std::unique_ptr<HttpRefreshScheduler> http_refresh_scheduler_;
  std::optional<std::u16string> content_language_;
  InlineStyleSheetCache inline_style_sheet_cache_;
  std::u16string preferred_style_sheet_set_name_;
  base::TimeTicks unload_event_start_;
  base::TimeTicks unload_event_end_;
  // The Page program's, which outlives every document.
  raw_ptr<CookieJar> cookie_jar_ = nullptr;
  bool cookie_url_of_no_cookies_ = false;
  raw_ptr<CacheStorageHost> cache_storage_host_ = nullptr;
  raw_ptr<IndexedDbHost> indexed_db_host_ = nullptr;
  raw_ptr<StorageBucketHost> storage_bucket_host_ = nullptr;
  cppgc::Member<Window> window_;
  // Indicate whether there is one scheduled selectionchange event on the
  // document.
  bool has_scheduled_selectionchange_event_on_document_ = false;
  cppgc::Member<Window> creator_;
  cppgc::Member<Element> css_target_;
  cppgc::Member<HTMLCollection> images_;
  cppgc::Member<HTMLCollection> embeds_;
  cppgc::Member<HTMLCollection> links_;
  cppgc::Member<HTMLCollection> forms_;
  cppgc::Member<HTMLCollection> scripts_;
  cppgc::Member<HTMLCollection> anchors_;
  cppgc::Member<HTMLCollection> applets_;
  cppgc::Member<HTMLAllCollection> all_;
  cppgc::Member<StyleSheetList> style_sheets_;
  cppgc::Member<FontFaceSet> fonts_;
  cppgc::Member<ScopedStyleResolver> scoped_style_resolver_;
  cppgc::Member<StyleEngine> style_engine_;
  // Null until something asks for a box.
  cppgc::Member<BoxTree> box_tree_;
  // What UpdateStyleAndLayoutForNode() or ...ForRange() runs for, or null.
  cppgc::Member<const Node> forced_node_;
  bool forced_node_includes_self_ = false;
  cppgc::Member<const Range> forced_range_;
  // Null until an animation or a frame asks for them.
  cppgc::Member<DocumentAnimations> document_animations_;
  bool did_first_layout_ = false;
  // Whether something was laid out since the last DidLayout().
  bool did_lay_out_ = false;
  // StyleChangeCount() at the end of the last DidLayout().
  std::optional<uint64_t> style_change_count_of_layout_;
  AnimationClock::Moment last_layout_;
  bool has_had_layout_view_ = false;
  bool did_first_layout_with_body_ = false;
  bool rendering_had_begun_for_last_style_update_ = false;
  TextLinkColors text_link_colors_;
  bool may_have_color_scheme_meta_ = false;
  bool responsive_embedded_sizing_ = false;
  bool is_json_document_ = false;
  // Null until a page asks for it.
  cppgc::Member<AdoptedStyleSheetList> adopted_style_sheets_;
  cppgc::Member<IdTargetObserverRegistry> id_target_observer_registry_;
  cppgc::Member<PermissionsPolicy> feature_policy_;
  std::unique_ptr<PermissionsPolicyState> permissions_policy_state_;
  std::unique_ptr<TransformSource> transform_source_;
  bool is_xslt_result_ = false;
  bool is_cap_alert_ = false;
  cppgc::Member<DOMImplementation> implementation_;
  cppgc::Member<AttachedTraversals> traversals_;
  cppgc::Member<EventHandler> event_handler_;
  cppgc::Member<FrameSelection> frame_selection_;
  cppgc::Member<Editor> editor_;
  cppgc::Member<Selection> selection_;
  cppgc::Member<PluginUpdates> plugin_updates_;
  bool is_svg_resource_ = false;
  bool delays_load_until_use_shadow_trees_ = false;
  // Null until some CSS is parsed.
  scoped_refptr<CssImageNames> style_image_names_;
  // Null until the boxes are updated with such an image named.
  cppgc::Member<StyleImages> style_images_;
  cppgc::Member<FrameScrolling> frame_scrolling_;
  cppgc::Member<PaintTiming> paint_timing_;
  cppgc::Member<LayoutShiftTracker> layout_shift_tracker_;
  cppgc::Member<DocumentViewTransitions> view_transitions_;
  cppgc::Member<DisplayLockDocumentState> display_lock_document_state_;
  cppgc::Member<LazyLoadMediaObserver> lazy_load_media_observer_;
  cppgc::Member<MediaQueryMatcher> media_query_matcher_;
  cppgc::Member<ResizeObserver> lazy_loaded_auto_sized_img_observer_;
  cppgc::Member<NavigationScroll> navigation_scroll_;
  // Weak, as Blink's EventHandlerRegistry holds its targets.
  absl::flat_hash_set<Node*> pointer_raw_update_nodes_;
  // Whether the document has named a source of a face, and whether it did so
  // since the boxes were last updated.
  bool names_font_sources_ = false;
  bool has_new_font_sources_ = false;
  bool may_scroll_snap_ = false;
  bool names_scroll_state_ = false;
  bool may_lock_display_ = false;
  bool may_have_scroll_initial_target_ = false;
  bool rendering_has_begun_ = false;
  bool had_input_before_rendering_ = false;
  // Whether one of its trees has had a style sheet or an element for one.
  bool may_have_style_sheets_ = false;
  bool updates_svg_documents_in_frames_ = false;
  // Null until some CSS is parsed or a script starts an animation.
  scoped_refptr<CssAnimationUse> style_animation_use_;
  base::EnumSet<AnimationListener,
                AnimationListener::kMinValue,
                AnimationListener::kMaxValue>
      animation_listeners_;
  // Those that the next frame updates the boxes for.
  LayoutReasons layout_reasons_;
  // Those of RequestLayoutAtNextChange().
  LayoutReasons layout_reasons_at_next_change_;
  // Between a layout for LayoutReason::kPositionFallbacks and
  // UpdatePositionFallbacksInFrame().
  bool updates_position_fallbacks_ = false;
  WeakHeapVector<PostLayoutSnapshotClient> post_layout_snapshot_clients_;
  // Whether the frame that runs has laid out the boxes for them.
  bool updates_post_layout_snapshots_ = false;
  bool has_scrolled_since_snapshots_ = false;
  // Whether another snapshot may differ from the last one, although nothing has
  // changed since: each of Chrome's frames takes one, so the next one here does
  // too, but none comes for this alone.
  bool may_have_other_snapshots_ = false;
  // Whether the boxes have been laid out outside a frame since the last
  // snapshots.
  bool has_laid_out_since_catch_up_ = false;
  // Whether CatchUpWithLastFrame() runs.
  bool is_catching_up_ = false;
  // Whether it is a frame that lays out the boxes, whose other steps come after
  // that.
  bool is_updating_layout_in_frame_ = false;
  // Since RequireIntersectionUpdate().
  bool requires_intersection_update_ = false;
  // Between a layout for LayoutReason::kIntersectionObservers and
  // TakeNeedsIntersectionUpdate().
  bool needs_intersection_update_ = false;
  // Between a layout in a frame and TakeNeedsDisplayLockUpdate().
  bool needs_display_lock_update_ = false;
  // Since MediaQueryAffectingValueChanged().
  bool evaluate_media_queries_on_style_recalc_ = false;
  cppgc::Member<RenderBlockingResourceManager>
      render_blocking_resource_manager_;
  cppgc::Member<Document> template_document_;
  // The document whose template document this is.
  cppgc::Member<Document> template_document_host_;
  // The frozen base URL of the first base element with an href, empty for
  // none, and the base URL that it gives, empty for one that is not valid.
  GURL base_element_url_;
  GURL base_url_ = GURL("about:blank");
  // Null until something asks for it, after each change of `base_url_` too.
  scoped_refptr<const CssParserContext> element_sheet_parser_context_;
  std::unique_ptr<PropertyRegistry> property_registry_;
  GURL about_base_url_;
  GURL cookie_url_;
  cppgc::Member<DocumentScriptRunner> script_runner_;
  cppgc::Member<ResourceFetcher> fetcher_;
  FetchReferrerPolicy referrer_policy_ = FetchReferrerPolicy::kDefault;
  // The response's policy, which the browser's policy container keeps.
  FetchReferrerPolicy policy_container_referrer_policy_ =
      FetchReferrerPolicy::kDefault;
  bool embedder_policy_isolates_ = false;
  bool coop_suppresses_openers_ = false;
  bool expects_no_linked_resources_ = false;
  bool credentialless_ = false;
  bool credentialless_partition_ = false;
  mutable std::optional<base::UnguessableToken> credentialless_nonce_;
  HeapVector<Element> current_script_stack_;
  int load_event_delay_count_ = 0;
  int pending_script_blocking_stylesheets_ = 0;
  int pending_parser_blocking_stylesheets_ = 0;
  bool well_formed_ = true;
  bool load_event_check_pending_ = false;
  cppgc::Member<DocumentParser> parser_;
  cppgc::Member<DocumentLoadTiming> load_timing_;
  base::RepeatingClosure did_dispatch_load_event_;
  base::RepeatingClosure update_favicon_url_;
  // Whether the load event has been dispatched and its listeners have run,
  // which a load that stops does not do, though it finishes.
  bool load_event_dispatched_ = false;
  // A document that no parser loads has finished parsing and loading, as
  // Blink's starts.
  ParsingState parsing_state_ = ParsingState::kFinishedParsing;
  LoadEventProgress load_event_progress_ =
      LoadEventProgress::kLoadEventCompleted;
  FrameLoadType load_type_ = FrameLoadType::kStandard;
  // Whether the frame has finished loading the document, its frames too,
  // which document.open() leaves so, as Blink's DocumentLoader keeps it.
  bool sent_did_finish_load_ = false;
  bool stopped_loading_ = true;
  std::vector<std::u16string> pending_javascript_urls_;
  // The task that the list waits for, if any, and the last task's number.
  bool javascript_url_task_posted_ = false;
  uint64_t javascript_url_task_ = 0;
  // The HTML Standard's counters of dynamic markup insertion.
  int ignore_destructive_write_count_ = 0;
  int ignore_opens_during_unload_count_ = 0;
  // That of the SetContent() that is parsing, which outlives it.
  raw_ptr<const StreamingSanitizer> content_sanitizer_;
  int throw_on_dynamic_markup_insertion_count_ = 0;
  // How deep write() calls nest, past which they do nothing, as Blink's
  // kCMaxWriteRecursionDepth has it.
  int write_recursion_depth_ = 0;
  bool write_recursion_is_too_deep_ = false;
  // The HTML Standard's active parser was aborted.
  bool ignore_opens_and_writes_for_abort_ = false;
  bool parser_aborted_ = false;
  bool has_render_blocking_expect_link_elements_ = false;
  // Whether the back/forward cache keeps the page, which is hidden then.
  bool page_hidden_ = false;
  // Whether its freeze event runs.
  bool freezing_in_progress_ = false;
  HeapVector<Element> top_layer_elements_;
  // Blink's `top_layer_elements_pending_removal_`, by their reasons.
  HeapVector<Element> dialogs_leaving_top_layer_;
  HeapVector<Element> popovers_leaving_top_layer_;
  HeapVector<HTMLDialogElement> all_open_dialogs_;
  HeapVector<HTMLElement> popover_auto_stack_;
  HeapVector<HTMLElement> popover_hint_stack_;
  cppgc::Member<HTMLElement> popover_hint_stack_parent_;
  HeapVector<HTMLElement> invoked_popovers_;
  bool popover_showing_ = false;
  int popover_hiding_nesting_count_ = 0;
  cppgc::Member<Node> popover_removal_root_;
  bool state_preserving_atomic_move_in_progress_ = false;
  cppgc::Member<ContentSecurityPolicy> content_security_policy_;
  cppgc::Member<Element> focused_element_;
  // The innermost of the hovered elements, or null.
  cppgc::Member<Element> hover_element_;
  // The innermost of those that a button of the mouse holds down, or null.
  cppgc::Member<Element> active_element_;
  std::optional<bindings::FocusOptions> focus_options_;
  cppgc::Member<Range> sequential_focus_navigation_starting_point_;
  WeakHeapVector<HTMLInputElement> last_focused_radio_buttons_;
  // See MarkStyleSheetsDirty().
  WeakHeapVector<ShadowRoot> dirty_shadow_roots_;
  HeapVector<HTMLInputElement> inputs_waiting_for_shadow_trees_;
  // Some may have left the document since, and those that nothing else holds
  // go.
  WeakHeapVector<Element> elements_with_outdated_shadow_trees_;
  HeapVector<SVGUseElement> uses_waiting_for_shadow_trees_;
  bool should_update_selection_after_layout_ = false;
  FocusType last_focus_type_ = FocusType::kNone;
  bool had_keyboard_event_ = false;
  // Blink's clear_focused_element_timer_: whether its task is posted, and the
  // count of SetFocusedElement() calls, each of which stops it.
  bool clear_focused_element_task_posted_ = false;
  uint64_t focus_change_count_ = 0;
  // Whether ClearFocusedElementIfNeeded() runs, whose focusability checks may
  // lay out the boxes again.
  bool is_clearing_focused_element_if_needed_ = false;
  HeapVector<Element> autofocus_candidates_;
  bool autofocus_processed_flag_ = false;
};

// The HTML Standard's ignore-destructive-writes counter of `document`, which
// may be null, is one higher while the scope lasts, as a script from a file
// runs.
class IgnoreDestructiveWriteCountIncrementer {
 public:
  explicit IgnoreDestructiveWriteCountIncrementer(Document* document)
      : count_(document ? &document->ignore_destructive_write_count_
                        : nullptr) {
    if (count_) {
      ++*count_;
    }
  }
  IgnoreDestructiveWriteCountIncrementer(
      const IgnoreDestructiveWriteCountIncrementer&) = delete;
  IgnoreDestructiveWriteCountIncrementer& operator=(
      const IgnoreDestructiveWriteCountIncrementer&) = delete;
  ~IgnoreDestructiveWriteCountIncrementer() {
    if (count_) {
      --*count_;
    }
  }

 private:
  const raw_ptr<int> count_;
};

// The ignore-opens-during-unload counter, as the unload of a document runs.
class IgnoreOpensDuringUnloadCountIncrementer {
 public:
  explicit IgnoreOpensDuringUnloadCountIncrementer(Document& document)
      : count_(document.ignore_opens_during_unload_count_) {
    ++*count_;
  }
  IgnoreOpensDuringUnloadCountIncrementer(
      const IgnoreOpensDuringUnloadCountIncrementer&) = delete;
  IgnoreOpensDuringUnloadCountIncrementer& operator=(
      const IgnoreOpensDuringUnloadCountIncrementer&) = delete;
  ~IgnoreOpensDuringUnloadCountIncrementer() { --*count_; }

 private:
  const raw_ref<int> count_;
};

// Where a key's events and those of an edit go: the element with the focus, or
// without one the body or the root, or null.
Node* EventTargetNodeForDocument(const Document& document);

// The throw-on-dynamic-markup-insertion counter, as the parser runs a custom
// element's constructor.
class ThrowOnDynamicMarkupInsertionCountIncrementer {
 public:
  explicit ThrowOnDynamicMarkupInsertionCountIncrementer(Document& document)
      : count_(document.throw_on_dynamic_markup_insertion_count_) {
    ++*count_;
  }
  ThrowOnDynamicMarkupInsertionCountIncrementer(
      const ThrowOnDynamicMarkupInsertionCountIncrementer&) = delete;
  ThrowOnDynamicMarkupInsertionCountIncrementer& operator=(
      const ThrowOnDynamicMarkupInsertionCountIncrementer&) = delete;
  ~ThrowOnDynamicMarkupInsertionCountIncrementer() { --*count_; }

 private:
  const raw_ref<int> count_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOCUMENT_H_
