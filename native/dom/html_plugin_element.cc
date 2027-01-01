// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Stefan Schimanski (1Stein@gmx.de)
// Copyright (C) 2004, 2005, 2006 Apple Computer, Inc.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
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

#include "mitto/dom/html_plugin_element.h"

#include <stdint.h>

#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/flash_embed_rewrite.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/image_loader.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/layout/layout_view.h"
#include "mitto/mime_types.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "url/gurl.h"
#include "url/third_party/mozilla/url_parse.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// GetMIMETypeFromURL(): the well-known type of the extension of the URL's
// last path component, as MIMETypeRegistry::GetWellKnownMIMETypeForExtension()
// asks //net.
std::string MimeTypeFromUrl(const GURL& url) {
  // KURL::LastPathComponent(): url::ExtractFileName() of the path less a last
  // slash, which ends the name at a semicolon, and none of a URL that does
  // not parse.
  if (!url.is_valid()) {
    return std::string();
  }
  const std::string& spec = url.spec();
  url::Component path = url.parsed_for_possibly_invalid_spec().path;
  if (path.is_nonempty() && spec[path.end() - 1] == '/') {
    --path.len;
  }
  url::Component file;
  url::ExtractFileName(spec, path, &file);
  const std::string_view name =
      file.is_nonempty() ? std::string_view(spec).substr(file.begin, file.len)
                         : std::string_view();
  const size_t dot = name.rfind('.');
  if (dot == std::string_view::npos) {
    return std::string();
  }
  return WellKnownMimeTypeForExtension(name.substr(dot + 1));
}

// MIMETypeRegistry::IsJavaAppletMIMEType().
bool IsJavaAppletMimeType(std::u16string_view mime_type) {
  constexpr std::u16string_view kPrefixes[] = {u"application/x-java-applet",
                                               u"application/x-java-bean",
                                               u"application/x-java-vm"};
  for (const std::u16string_view prefix : kPrefixes) {
    if (base::StartsWith(mime_type, prefix,
                         base::CompareCase::INSENSITIVE_ASCII)) {
      return true;
    }
  }
  return false;
}

// The plugin updates of the element's document, if it is a window's, which
// alone loads anything into a frame.
PluginUpdates* PluginUpdatesOf(const Element& element) {
  Document& document = element.GetDocument();
  return document.DefaultView() ? &document.GetPluginUpdates() : nullptr;
}

// The places of the nodes in the lists of flat-tree children that a batch
// meets, each list counted once: those of a node, which a shadow root is
// too, and the nodes that a slot takes.
struct ChildPlaces {
  absl::flat_hash_map<const Node*, absl::flat_hash_map<const Node*, size_t>>
      children;
  absl::flat_hash_map<const Node*, absl::flat_hash_map<const Node*, size_t>>
      assigned;
};

// The place of `node` in flat tree order, as Blink's style recalc and layout
// walk the tree: its place and each of its flat-tree ancestors' among the
// flat-tree children of their parents, from the document down. A node out of
// the flat tree is placed by what of it is in none, which keeps the order
// strict.
std::vector<size_t> TreeOrderKey(const Node& node, ChildPlaces& places) {
  std::vector<size_t> key;
  const Node* current = &node;
  while (const Node* const parent = current->FlatTreeParent()) {
    const Node* const dom_parent = current->ParentNode();
    const bool slotted =
        dom_parent != parent && !(dom_parent && dom_parent->IsShadowRoot());
    const Node* const owner = slotted ? parent : dom_parent;
    auto [found, inserted] =
        (slotted ? places.assigned : places.children).try_emplace(owner);
    if (inserted) {
      size_t index = 0;
      if (slotted) {
        for (const Node* const assigned :
             static_cast<const HTMLSlotElement*>(parent)->AssignedNodes()) {
          found->second.emplace(assigned, ++index);
        }
      } else {
        for (const Node* child = owner->FirstChild(); child;
             child = child->NextSibling()) {
          found->second.emplace(child, ++index);
        }
      }
    }
    const auto place = found->second.find(current);
    key.push_back(place != found->second.end() ? place->second : 0);
    current = parent;
  }
  std::ranges::reverse(key);
  return key;
}

// The elements of `elements` that are still connected to `document`, each
// once, in flat tree order, held while a script that one's update runs may
// remove another.
template <typename ElementType>
std::vector<cppgc::Persistent<ElementType>> InTreeOrder(
    const WeakHeapVector<ElementType>& elements,
    const Document& document) {
  // Each once, before any is placed.
  CPPGC_PLUGIN_IGNORE("|document| holds those that stay in the list.")
  std::vector<ElementType*> unique = elements.ToStdVector();
  std::erase_if(unique, [&document](const ElementType* element) {
    return !element || !element->IsConnected() ||
           &element->GetDocument() != &document;
  });
  std::ranges::sort(unique);
  unique.erase(std::unique(unique.begin(), unique.end()), unique.end());
  // One, which has no order to take.
  if (unique.size() == 1) {
    return {cppgc::Persistent<ElementType>(unique.front())};
  }
  ChildPlaces places;
  std::vector<std::pair<std::vector<size_t>, cppgc::Persistent<ElementType>>>
      keyed;
  keyed.reserve(unique.size());
  for (ElementType* const element : unique) {
    keyed.emplace_back(TreeOrderKey(*element, places), element);
  }
  std::ranges::sort(keyed, {},
                    [](const auto& item) -> const auto& { return item.first; });
  std::vector<cppgc::Persistent<ElementType>> items;
  items.reserve(keyed.size());
  for (auto& [key, element] : keyed) {
    items.push_back(std::move(element));
  }
  return items;
}

}  // namespace

HTMLPlugInElement::HTMLPlugInElement(Document& document,
                                     const std::u16string& local_name)
    : HTMLFrameOwnerElement(document, local_name) {}

HTMLPlugInElement::~HTMLPlugInElement() = default;

void HTMLPlugInElement::SetUrl(std::u16string url) {
  url_ = std::move(url);
  UpdateServiceTypeIfEmpty();
}

void HTMLPlugInElement::SetServiceType(const std::u16string& type) {
  std::u16string lower = base::ToLowerASCII(type);
  if (const size_t semicolon = lower.find(u';');
      semicolon != std::u16string::npos) {
    lower.resize(semicolon);
  }
  service_type_ = std::move(lower);
  UpdateServiceTypeIfEmpty();
}

void HTMLPlugInElement::UpdateServiceTypeIfEmpty() {
  // ProtocolIs(url_, "data"), past what comes before a scheme, then
  // MimeTypeFromDataURL(), which takes the type from after "data:" up to the
  // first semicolon, else comma, text/plain for none.
  if (!service_type_.empty()) {
    return;
  }
  size_t start = 0;
  while (start < url_.size() && url_[start] <= u' ') {
    ++start;
  }
  if (!base::StartsWith(std::u16string_view(url_).substr(start), u"data:",
                        base::CompareCase::INSENSITIVE_ASCII)) {
    return;
  }
  size_t index = url_.find(u';');
  if (index == std::u16string::npos) {
    index = url_.find(u',');
  }
  if (index == std::u16string::npos) {
    return;
  }
  service_type_ =
      index > 5 ? base::ToLowerASCII(url_.substr(5, index - 5)) : u"text/plain";
}

void HTMLPlugInElement::ReattachOnPluginChangeIfNeeded(bool require_layout) {
  if (UsesFallbackContent() || !NeedsPluginUpdate() ||
      (require_layout && !has_layout_object_)) {
    return;
  }
  if (PluginUpdates* const updates = PluginUpdatesOf(*this)) {
    updates->ScheduleAttach(*this);
  }
  // The frame, if any, is not the new layout object's view.
  dispose_view_ = true;
  SetNeedsNewBoxes();
}

void HTMLPlugInElement::SetNeedsLayout() {
  if (PluginUpdates* const updates = PluginUpdatesOf(*this)) {
    updates->ScheduleLayout(*this);
  }
}

void HTMLPlugInElement::ReattachSubtree() {
  SetNeedsNewBoxes();
  ReattachPluginElementsIn(*this);
}

// static
void HTMLPlugInElement::ReattachPluginElementsIn(Node& root) {
  Document& document = root.GetDocument();
  if (root.IsConnected() && document.DefaultView()) {
    document.GetPluginUpdates().ScheduleSubtreeAttach(root);
  }
}

Node::InsertionNotificationRequest HTMLPlugInElement::InsertedInto(
    Node& insertion_point) {
  // The element gets its layout object at the next layout tree update, which
  // the load event waits for.
  if (IsConnected()) {
    if (PluginUpdates* const updates = PluginUpdatesOf(*this)) {
      updates->DelayLoadEventUntilLayoutTreeUpdate();
      updates->ScheduleAttach(*this);
    }
  }
  return HTMLFrameOwnerElement::InsertedInto(insertion_point);
}

void HTMLPlugInElement::Trace(cppgc::Visitor* visitor) const {
  HTMLFrameOwnerElement::Trace(visitor);
  visitor->Trace(image_loader_);
  visitor->Trace(former_document_);
}

void HTMLPlugInElement::DidMoveToNewDocument(Document& old_document) {
  if (image_loader_) {
    image_loader_->ElementDidMoveToNewDocument();
  }
  HTMLFrameOwnerElement::DidMoveToNewDocument(old_document);
}

void HTMLPlugInElement::UpdateImageLoader(bool ignore_previous_error) {
  if (!image_loader_) {
    image_loader_ = bindings::MakeGarbageCollected<ImageLoader>(*this);
  }
  image_loader_->UpdateFromElement(ignore_previous_error
                                       ? ImageLoader::kUpdateIgnorePreviousError
                                       : ImageLoader::kUpdateNormal);
}

void HTMLPlugInElement::DidNotifySubtreeInsertionsToDocument() {
  // Not an iframe's: the element's frame comes from its plugin update.
}

void HTMLPlugInElement::RemovedFrom(Node& insertion_point) {
  // The layout object goes with the element, and its frame after it.
  if (!IsConnected()) {
    DetachLayoutTree();
  }
  HTMLFrameOwnerElement::RemovedFrom(insertion_point);
}

void HTMLPlugInElement::DidAttachBoxes() {
  if (image_loader_) {
    image_loader_->OnAttachLayoutTree();
  }
  // With the others of the document, in this update or the next.
  if (PluginUpdates* const updates = PluginUpdatesOf(*this)) {
    updates->ScheduleAttach(*this);
  }
}

void HTMLPlugInElement::DidDetachBoxes() {
  DetachLayoutTree();
  if (PluginUpdates* const updates = PluginUpdatesOf(*this);
      updates && IsConnected()) {
    updates->WaitForBox(*this);
  }
}

void HTMLPlugInElement::AttachLayoutTree() {
  const bool had_layout_object = has_layout_object_;
  if (has_layout_object_) {
    DetachLayoutTree();
  }
  Window* const window = GetDocument().DefaultView();
  if (!IsConnected() || !window || !window->GetFrame()) {
    return;
  }
  if (!LayoutObjectIsNeeded()) {
    GetDocument().GetPluginUpdates().WaitForBox(*this);
    return;
  }
  // CustomStyleForLayoutObject(): an image's type loads its image as the
  // style of its first layout object is worked out, at once, which holds the
  // load event back.
  if (!had_layout_object && IsImageType()) {
    UpdateImageLoader(/*ignore_previous_error=*/false);
    // Chrome lays out the box after that, which raises an image in the
    // viewport. Here a frame may have laid it out already.
    Document& document = GetDocument();
    if (const LayoutView* const view = document.GetLayoutView();
        view && !view->NeedsLayout()) {
      document.Fetcher().UpdateImagePriorities();
    }
  }
  has_layout_object_ = true;
  if (UsesFallbackContent()) {
    return;
  }
  // An image's layout object, or else an embedded object's, which stays what
  // it is until the next attach, whatever the type becomes.
  layout_object_is_image_ = IsImageType();
  if (!layout_object_is_image_) {
    plugin_is_available_ = true;
  }
  PluginUpdates& updates = GetDocument().GetPluginUpdates();
  former_document_ = nullptr;
  DidGetEmbeddedObject();
  if (ContentFrame() && !dispose_view_) {
    // The frame that the element kept, which loads nothing again.
    has_embedded_view_ = true;
  } else if (!layout_object_is_image_ && NeedsPluginUpdate() &&
             GetObjectContentType() != ObjectContentType::kPlugin &&
             !is_delaying_load_event_) {
    is_delaying_load_event_ = true;
    GetDocument().IncrementLoadEventDelayCount();
    updates.LoadPluginsSoon();
  }
  // An image's layout object, whose image loader loads its image, is laid out
  // with no plugin update.
  if (!layout_object_is_image_) {
    updates.ScheduleLayout(*this);
  }
  dispose_view_ = false;
}

void HTMLPlugInElement::DidGetEmbeddedObject() {
  if (!dispose_view_) {
    return;
  }
  const Window* const window = ContentWindow();
  former_document_ =
      window && window->HasDocument() ? &window->GetDocument() : nullptr;
}

bool HTMLPlugInElement::HasFrameViewInBox() const {
  const Window* const window = ContentWindow();
  return window && window->HasDocument() &&
         &window->GetDocument() != former_document_.Get();
}

void HTMLPlugInElement::DetachLayoutTree() {
  // The next attach updates the plugin again.
  if (has_layout_object_ && !UsesFallbackContent()) {
    SetNeedsPluginUpdate(true);
  }
  has_layout_object_ = false;
  layout_object_is_image_ = false;
  has_embedded_view_ = false;
  if (is_delaying_load_event_) {
    is_delaying_load_event_ = false;
    GetDocument().DecrementLoadEventDelayCount();
  }
}

void HTMLPlugInElement::UpdateAfterLayout() {
  if (!has_layout_object_ || UsesFallbackContent() || layout_object_is_image_ ||
      has_embedded_view_) {
    return;
  }
  GetDocument().GetPluginUpdates().AddPartToUpdate(*this);
}

void HTMLPlugInElement::UpdatePlugin() {
  UpdatePluginInternal();
  // The frame that the update made or navigated is the layout object's view.
  has_embedded_view_ = has_layout_object_ && ContentFrame();
  if (is_delaying_load_event_) {
    is_delaying_load_event_ = false;
    GetDocument().DecrementLoadEventDelayCount();
  }
}

void HTMLPlugInElement::UpdateForJSBindings() {
  // GetDocument().UpdateStyleAndLayout(), then the plugin updates that its
  // layout asked for, at once.
  Document& document = GetDocument();
  if (!document.DefaultView()) {
    return;
  }
  PluginUpdates& updates = document.GetPluginUpdates();
  updates.UpdateLayout();
  updates.FlushAnyPendingPostLayoutTasks();
}

v8::Local<v8::Value> HTMLPlugInElement::AnonymousNamedGetter(
    const std::u16string& name) {
  UpdateForJSBindings();
  return v8::Local<v8::Value>();
}

bool HTMLPlugInElement::NamedPropertyQuery(const std::u16string& name) {
  UpdateForJSBindings();
  return false;
}

bool HTMLPlugInElement::AnonymousNamedSetter(const std::u16string& name,
                                             v8::Local<v8::Value> value) {
  UpdateForJSBindings();
  return false;
}

bool HTMLPlugInElement::UsesFallbackContent() const {
  return false;
}

bool HTMLPlugInElement::HasLayoutEmbeddedObject() const {
  // The box is there a little before AttachLayoutTree(), which settles whether
  // it is an image's.
  return GetLayoutObject() && !UsesFallbackContent() &&
         !(has_layout_object_ ? layout_object_is_image_ : IsImageType());
}

bool HTMLPlugInElement::LayoutObjectIsNeeded() const {
  return IsInLaidOutFlatTree(*this);
}

// static
bool HTMLPlugInElement::IsInLaidOutFlatTree(const Element& element) {
  // Only an element of the flat tree, which a host's child that no slot takes
  // is not, under ancestors that lay out their children, is laid out.
  for (const Node* ancestor = element.FlatTreeParent(); ancestor;
       ancestor = ancestor->FlatTreeParent()) {
    if (ancestor->IsDocumentNode()) {
      // One without a style is in `display: none`, or in content that
      // `content-visibility` hides.
      const ComputedStyle* const style = element.BoxStyle();
      return style && style->Display() != EDisplay::kNone &&
             style->Display() != EDisplay::kContents;
    }
    if (!ancestor->IsElementNode()) {
      continue;
    }
    const auto& ancestor_element = static_cast<const Element&>(*ancestor);
    if (!LaysOutChildren(ancestor_element)) {
      return false;
    }
    // LayoutTableColumn::IsChildAllowed(): a column has no children, and a
    // group of them only columns, which no element in the flat tree below is.
    if (const ComputedStyle* const style = ancestor_element.BoxStyle();
        style && (style->Display() == EDisplay::kTableColumn ||
                  style->Display() == EDisplay::kTableColumnGroup)) {
      return false;
    }
  }
  return false;
}

// static
bool HTMLPlugInElement::LaysOutChildren(const Element& element) {
  // LayoutReplaced::CanHaveChildren(): an image's, a frame's, an embed's and
  // an object's that shows what it loaded lay out no child of the element;
  // LayoutMedia::IsChildAllowed() takes only its controls; and
  // LayoutHTMLCanvas::IsChildAllowed() only those of a canvas whose content
  // is drawable.
  if (element.HasHTMLTagName(u"object")) {
    return static_cast<const HTMLPlugInElement&>(element).UsesFallbackContent();
  }
  if (element.HasHTMLTagName(u"canvas")) {
    // HTMLCanvasElement::CreateLayoutObject(): a canvas of a document that
    // runs no scripts is laid out as any element is, with its children.
    if (Window* const window = element.GetDocument().DefaultView();
        !window || !window->CanExecuteScripts(/*about_to_execute=*/false)) {
      return true;
    }
    // Only where the Persona's CanvasDrawElement is on, which gives content
    // its drawable state.
    v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
    const bindings::RuntimeFeatureSet* const features =
        isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
    const std::u16string* const content = element.FindAttribute(u"content");
    return features &&
           features->IsEnabled(bindings::RuntimeFeature::kCanvasDrawElement) &&
           content && base::EqualsCaseInsensitiveASCII(*content, u"drawable");
  }
  return !element.HasHTMLTagName(u"embed") &&
         !element.HasHTMLTagName(u"iframe") &&
         !element.HasHTMLTagName(u"frame") && !element.HasHTMLTagName(u"img") &&
         !element.HasHTMLTagName(u"video") && !element.HasHTMLTagName(u"audio");
}

bool HTMLPlugInElement::AllowedToLoadFrameUrl() const {
  const Frame* const frame = ContentFrame();
  if (!frame ||
      !GetDocument().CompleteUrl(url_).SchemeIs(url::kJavaScriptScheme)) {
    return true;
  }
  const Window* const window = GetDocument().ContextWindow();
  const Window* const frame_window = frame->DomWindow();
  return window && frame_window &&
         Window::CanAccessFrame(*window, *frame_window);
}

bool HTMLPlugInElement::IsImageType() const {
  if (const Window* const window = GetDocument().DefaultView();
      window && window->GetFrame()) {
    return GetObjectContentType() == ObjectContentType::kImage;
  }
  return IsSupportedImageMimeType(base::UTF16ToUTF8(service_type_));
}

HTMLPlugInElement::ObjectContentType HTMLPlugInElement::GetObjectContentType()
    const {
  const GURL url = GetDocument().CompleteUrl(url_);
  const std::string mime_type = service_type_.empty()
                                    ? MimeTypeFromUrl(url)
                                    : base::UTF16ToUTF8(service_type_);
  if (mime_type.empty()) {
    return ObjectContentType::kFrame;
  }
  // A Page has no plugins, as Chrome started with --disable-plugins has no
  // PluginData, so a plugin's type, PDF's among them, which Chrome's viewer
  // shows, is none that the element loads: a Known Gap.
  if (IsSupportedImageMimeType(mime_type)) {
    return ObjectContentType::kImage;
  }
  if (IsSupportedNonImageMimeType(mime_type)) {
    return ObjectContentType::kFrame;
  }
  return ObjectContentType::kNone;
}

bool HTMLPlugInElement::RequestObject() {
  if (url_.empty() && service_type_.empty()) {
    return false;
  }
  // ProtocolIsJavaScript(), which skips what the URL parser skips, so the
  // resolved URL's scheme decides, as the frame's loader sees it.
  const GURL url = url_.empty() ? GURL() : GetDocument().CompleteUrl(url_);
  if (url.SchemeIs(url::kJavaScriptScheme)) {
    return false;
  }
  if (!AllowedToLoadObject(url, service_type_)) {
    return false;
  }
  // A plugin's type and one that nothing shows load nothing, as the Page
  // has no plugin to load.
  const ObjectContentType type = GetObjectContentType();
  if (type != ObjectContentType::kFrame && type != ObjectContentType::kImage) {
    return false;
  }
  // LoadOrRedirectSubframe(), named by the name attribute, in place of the
  // frame's entry. No URL, with a type, is about:blank.
  const std::u16string* const name = FindAttribute(u"name");
  return LoadOrRedirectSubframe(
      url.is_empty() ? GURL(url::kAboutBlankURL) : url,
      name ? *name : std::u16string(),
      /*replace_current_item=*/true);
}

void HTMLPlugInElement::OverrideFlashEmbedWithHtml() {
  const GURL overridden =
      mitto::OverrideFlashEmbedWithHtml(GetDocument().CompleteUrl(url_));
  if (overridden.is_empty()) {
    return;
  }
  url_ = base::UTF8ToUTF16(overridden.spec());
  SetServiceType(u"text/html");
}

void HTMLPlugInElement::DispatchErrorEvent() {
  bindings::EventInit init;
  Event* const event = Event::Create(u"error", init);
  event->SetTrusted(true);
  DispatchEvent(event);
}

void HTMLPlugInElement::DispatchLoadEvent() {
  bindings::EventInit init;
  Event* const event = Event::Create(u"load", init);
  event->SetTrusted(true);
  DispatchEvent(event);
}

bool HTMLPlugInElement::AllowedToLoadObject(const GURL& url,
                                            const std::u16string& mime_type) {
  if (url.is_empty() && mime_type.empty()) {
    return false;
  }
  // A URL, if the element gives one, has to parse, which a URL that
  // CompleteUrl() could not resolve, empty here, does not.
  if (!url_.empty() && !url.is_valid()) {
    return false;
  }
  if (IsJavaAppletMimeType(mime_type)) {
    return false;
  }
  Window* const window = GetDocument().ExecutionContextWindow();
  if (!window) {
    return true;
  }
  // ContentSecurityPolicy::AllowObjectFromSource(): the document's object-src
  // allows the URL, or reports its violation and refuses it.
  if (ContentSecurityPolicy* const csp = window->GetContentSecurityPolicy();
      csp && !csp->AllowObjectFromSource(url)) {
    // GetLayoutEmbeddedObject().
    if (has_layout_object_ && !UsesFallbackContent() &&
        !layout_object_is_image_) {
      plugin_is_available_ = false;
    }
    return false;
  }
  // A type with no URL may still make a plugin. Otherwise mixed content of
  // the request context OBJECT, which is blockable, is refused, as the URL
  // is before upgrade-insecure-requests.
  return (!mime_type.empty() && url.is_empty()) ||
         !MixedContentChecker::ShouldBlockFetch(
             *window, ContentSecurityPolicy::RequestContext::kObject, url, url,
             ContentSecurityPolicy::ReportingDisposition::kReport);
}

PluginUpdates::PluginUpdates(Document& document) : document_(&document) {
  // The Page's main thread makes them all.
  static uint64_t last_id = 0;
  id_ = ++last_id;
}

void PluginUpdates::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(awaiting_subtree_attach_);
  visitor->Trace(awaiting_attach_);
  visitor->Trace(awaiting_image_input_attach_);
  visitor->Trace(awaiting_box_);
  visitor->Trace(awaiting_layout_);
  visitor->Trace(part_update_set_);
}

void PluginUpdates::DelayLoadEventUntilLayoutTreeUpdate() {
  if (delay_load_event_until_layout_tree_update_) {
    return;
  }
  delay_load_event_until_layout_tree_update_ = true;
  document_->IncrementLoadEventDelayCount();
}

void PluginUpdates::UnblockLoadEventAfterLayoutTreeUpdate() {
  if (!delay_load_event_until_layout_tree_update_) {
    return;
  }
  delay_load_event_until_layout_tree_update_ = false;
  document_->DecrementLoadEventDelayCount();
}

void PluginUpdates::ScheduleAttach(HTMLPlugInElement& element) {
  awaiting_attach_.push_back(&element);
  document_->RequestLayoutInFrame(LayoutReason::kPluginElements);
}

void PluginUpdates::ScheduleImageInputAttach(HTMLInputElement& element) {
  awaiting_image_input_attach_.push_back(&element);
  document_->RequestLayoutInFrame(LayoutReason::kPluginElements);
}

void PluginUpdates::WaitForBox(Element& element) {
  awaiting_box_.push_back(&element);
  document_->RequestLayoutAtNextChange(LayoutReason::kPluginElements);
}

void PluginUpdates::UpdateAwaitingBox() {
  absl::flat_hash_set<const Element*> seen;
  awaiting_box_.EraseIf([&](Element* element) {
    // One with a box has asked for its attach (DidAttachBoxes()).
    return !element || !element->IsConnected() ||
           &element->GetDocument() != document_ || element->GetLayoutObject() ||
           !seen.insert(element).second;
  });
  if (!awaiting_box_.empty()) {
    document_->RequestLayoutAtNextChange(LayoutReason::kPluginElements);
  }
}

void PluginUpdates::ScheduleLayout(HTMLPlugInElement& element) {
  awaiting_layout_.push_back(&element);
  document_->RequestLayoutInFrame(LayoutReason::kPluginElements);
}

void PluginUpdates::AddPartToUpdate(HTMLPlugInElement& element) {
  // Once, in the place that it first took, as in Blink's linked set.
  if (element.queued_in_updates_ == id_) {
    return;
  }
  element.queued_in_updates_ = id_;
  part_update_set_.push_back(&element);
}

void PluginUpdates::ScheduleSubtreeAttach(Node& root) {
  // Once for each root until the update, however often it changes.
  for (const Node* const waiting : awaiting_subtree_attach_.ToVector()) {
    if (waiting == &root) {
      return;
    }
  }
  awaiting_subtree_attach_.push_back(&root);
  document_->RequestLayoutInFrame(LayoutReason::kPluginElements);
}

void PluginUpdates::CollectSubtreeAttaches() {
  // The object, embed and image button elements of each root's flat tree,
  // which the reattach takes: those of its shadow trees and those that its
  // slots take, at their places now.
  const HeapValueVector<cppgc::Member<Node>> roots =
      awaiting_subtree_attach_.ToVector();
  awaiting_subtree_attach_.clear();
  NodeVector pending;
  for (Node* const root : roots) {
    if (root && root->IsConnected() && &root->GetDocument() == document_) {
      pending.emplace_back(root);
    }
  }
  while (!pending.empty()) {
    const cppgc::Persistent<Node> root = std::move(pending.back());
    pending.pop_back();
    NodeVector nodes;
    root->CollectShadowIncludingInclusiveDescendants(nodes);
    for (Node* const node : nodes) {
      if (!node->IsElementNode()) {
        continue;
      }
      auto* const element = static_cast<Element*>(node);
      if (element->HasHTMLTagName(u"object") ||
          element->HasHTMLTagName(u"embed")) {
        awaiting_attach_.push_back(static_cast<HTMLPlugInElement*>(element));
      } else if (element->HasHTMLTagName(u"input")) {
        auto* const input = static_cast<HTMLInputElement*>(element);
        if (input->IsImageButton()) {
          input->attach_requested_ = true;
          awaiting_image_input_attach_.push_back(input);
        }
      } else if (element->HasHTMLTagName(u"slot")) {
        for (Node* const assigned :
             static_cast<HTMLSlotElement*>(element)->AssignedNodes()) {
          pending.emplace_back(assigned);
        }
      }
    }
  }
}

void PluginUpdates::UpdateLayoutTree() {
  document_->UpdateStyleAndLayoutTree();
  CollectSubtreeAttaches();
  // The elements attach in flat tree order, each once. An object that turns
  // to its fallback content as it attaches, as one whose image fails at once
  // does, has the elements that the fallback shows attach in this pass, in
  // their places, as HTMLObjectElement::ReattachFallbackContent() reattaches
  // nothing in a style recalc, whose course lays that content out. Each place
  // is worked out once, until the flat tree changes.
  ChildPlaces places;
  uint64_t flat_tree_version = document_->FlatTreeVersion();
  std::multimap<std::vector<size_t>, cppgc::Persistent<HTMLPlugInElement>>
      queue;
  // Those queued or attached, which `attached` holds while their addresses
  // name them here.
  absl::flat_hash_set<const HTMLPlugInElement*> taken;
  std::vector<cppgc::Persistent<HTMLPlugInElement>> attached;
  const auto in_document = [this](const HTMLPlugInElement& element) {
    return element.IsConnected() && &element.GetDocument() == document_;
  };
  const auto take_awaiting = [&] {
    CPPGC_PLUGIN_IGNORE("|document_| holds those that stay in the list.")
    std::vector<HTMLPlugInElement*> elements = awaiting_attach_.ToStdVector();
    awaiting_attach_.clear();
    std::erase_if(elements, [&](HTMLPlugInElement* element) {
      return !element || !in_document(*element) ||
             !taken.insert(element).second;
    });
    // One alone has no order to take.
    if (queue.empty() && elements.size() == 1) {
      queue.emplace(std::vector<size_t>(), elements.front());
      return;
    }
    for (HTMLPlugInElement* const element : elements) {
      queue.emplace(TreeOrderKey(*element, places), element);
    }
  };
  take_awaiting();
  while (!queue.empty()) {
    cppgc::Persistent<HTMLPlugInElement>& element =
        attached.emplace_back(std::move(queue.begin()->second));
    queue.erase(queue.begin());
    element->AttachLayoutTree();
    if (document_->FlatTreeVersion() != flat_tree_version) {
      // The unload handlers of the frame that an object's fallback content
      // takes away, the only script that an attach runs, moved or removed a
      // node, or changed a shadow host or what a slot takes: those still
      // queued take their places anew, and those that left the document go.
      flat_tree_version = document_->FlatTreeVersion();
      places = ChildPlaces();
      std::vector<cppgc::Persistent<HTMLPlugInElement>> pending;
      for (auto& [key, queued] : queue) {
        pending.push_back(std::move(queued));
      }
      queue.clear();
      for (cppgc::Persistent<HTMLPlugInElement>& queued : pending) {
        if (in_document(*queued)) {
          queue.emplace(TreeOrderKey(*queued, places), std::move(queued));
        } else {
          taken.erase(queued.Get());
        }
      }
    }
    if (!awaiting_subtree_attach_.empty()) {
      CollectSubtreeAttaches();
      take_awaiting();
    }
  }
  // An image button that asked here, and has not moved to another document
  // or been taken by an update since.
  awaiting_image_input_attach_.EraseIf([this](HTMLInputElement* input) {
    return !input || !input->attach_requested_ ||
           &input->GetDocument() != document_;
  });
  for (HTMLInputElement* const input :
       awaiting_image_input_attach_.ToVector()) {
    if (input) {
      input->attach_requested_ = false;
    }
  }
  const std::vector<cppgc::Persistent<HTMLInputElement>> inputs =
      InTreeOrder(awaiting_image_input_attach_, *document_);
  awaiting_image_input_attach_.clear();
  for (const cppgc::Persistent<HTMLInputElement>& input : inputs) {
    input->AttachLayoutTree();
  }
  UpdateAwaitingBox();
  UnblockLoadEventAfterLayoutTreeUpdate();
}

void PluginUpdates::UpdateLayout() {
  UpdateLayoutTree();
  const std::vector<cppgc::Persistent<HTMLPlugInElement>> elements =
      InTreeOrder(awaiting_layout_, *document_);
  awaiting_layout_.clear();
  for (const cppgc::Persistent<HTMLPlugInElement>& element : elements) {
    element->UpdateAfterLayout();
  }
  ScheduleUpdatePluginsIfNecessary();
}

void PluginUpdates::LoadPluginsSoon() {
  Window* const window = document_->DefaultView();
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (plugin_loading_task_ || !tasks) {
    return;
  }
  const uint64_t task = plugin_loading_task_ = ++last_task_;
  tasks->PostTask(TaskType::kInternalLoading,
                  base::BindOnce(
                      [](const cppgc::WeakPersistent<PluginUpdates>& updates,
                         uint64_t task) {
                        if (updates && updates->plugin_loading_task_ == task) {
                          updates->plugin_loading_task_ = 0;
                          updates->UpdateLayout();
                        }
                      },
                      cppgc::WeakPersistent<PluginUpdates>(this), task));
}

void PluginUpdates::ScheduleUpdatePluginsIfNecessary() {
  Window* const window = document_->DefaultView();
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (update_plugins_task_ || part_update_set_.empty() || !tasks) {
    return;
  }
  const uint64_t task = update_plugins_task_ = ++last_task_;
  tasks->PostTask(TaskType::kInternalLoading,
                  base::BindOnce(
                      [](const cppgc::WeakPersistent<PluginUpdates>& updates,
                         uint64_t task) {
                        if (updates && updates->update_plugins_task_ == task) {
                          updates->update_plugins_task_ = 0;
                          updates->UpdatePluginsTimerFired();
                        }
                      },
                      cppgc::WeakPersistent<PluginUpdates>(this), task));
}

void PluginUpdates::FlushAnyPendingPostLayoutTasks() {
  if (!update_plugins_task_) {
    return;
  }
  update_plugins_task_ = 0;
  UpdatePluginsTimerFired();
}

void PluginUpdates::UpdatePluginsTimerFired() {
  constexpr int kMaxUpdatePluginsIterations = 2;
  for (int i = 0; i < kMaxUpdatePluginsIterations; ++i) {
    if (UpdatePlugins()) {
      return;
    }
  }
}

bool PluginUpdates::UpdatePlugins() {
  if (part_update_set_.empty()) {
    return true;
  }
  // Scripts that the updates run may ask for more, which wait for the next
  // round, and may remove an element that waits, which is held until then.
  std::vector<cppgc::Persistent<HTMLPlugInElement>> elements;
  for (HTMLPlugInElement* const element : part_update_set_.ToVector()) {
    if (element) {
      element->queued_in_updates_ = 0;
      elements.emplace_back(element);
    }
  }
  part_update_set_.clear();
  for (const cppgc::Persistent<HTMLPlugInElement>& element : elements) {
    if (element->NeedsPluginUpdate() && element->HasLayoutObject()) {
      element->UpdatePlugin();
    }
    // One that asked for itself again waits no more.
    if (element->queued_in_updates_ == id_) {
      element->queued_in_updates_ = 0;
      HTMLPlugInElement* const updated = element.Get();
      part_update_set_.EraseIf([updated](HTMLPlugInElement* item) {
        return !item || item == updated;
      });
    }
  }
  return part_update_set_.empty();
}

void PluginUpdates::DidFinishParsing() {
  if (!document_->IsInitialEmptyDocument() &&
      document_->MayUpdateLayoutTreeAtLoad()) {
    UpdateLayoutTree();
  }
}

void PluginUpdates::DidDispatchLoadEvent() {
  // A frame's view is visible while the Page's is, which a Page's always is
  // while it runs scripts.
  if (document_->MayUpdateLayoutTreeAtLoad()) {
    UpdateLayout();
  }
}

bool HTMLPlugInElement::IsFocusableStyle() const {
  if (HTMLElement::SupportsFocus() != FocusableState::kNotFocusable &&
      HTMLFrameOwnerElement::IsFocusableStyle()) {
    return true;
  }
  if (UsesFallbackContent() || !HTMLFrameOwnerElement::IsFocusableStyle()) {
    return false;
  }
  return plugin_is_available_;
}

}  // namespace mitto
