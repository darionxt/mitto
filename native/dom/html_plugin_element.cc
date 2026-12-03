#include "mitto/dom/html_plugin_element.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/mime_types.h"
#include "url/gurl.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// GetMIMETypeFromURL(): the well-known type of the extension of the URL's
// last path component, as MIMETypeRegistry::GetWellKnownMIMETypeForExtension()
// asks //net.
std::string MimeTypeFromUrl(const GURL& url) {
  const std::string file = url.ExtractFileName();
  const size_t dot = file.rfind('.');
  if (dot == std::string::npos) {
    return std::string();
  }
  return WellKnownMimeTypeForExtension(std::string_view(file).substr(dot + 1));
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

// The elements of `elements` that are still connected to `document`, each
// once, in tree order, as Blink's style recalc and layout walk the tree,
// held while a script that one's update runs may remove another.
std::vector<cppgc::Persistent<HTMLPlugInElement>> InTreeOrder(
    const WeakHeapVector<HTMLPlugInElement>& elements,
    const Document& document) {
  std::vector<cppgc::Persistent<HTMLPlugInElement>> items;
  for (HTMLPlugInElement* const element : elements.ToVector()) {
    if (element && element->IsConnected() &&
        &element->GetDocument() == &document) {
      items.emplace_back(element);
    }
  }
  std::stable_sort(items.begin(), items.end(),
                   [](const cppgc::Persistent<HTMLPlugInElement>& a,
                      const cppgc::Persistent<HTMLPlugInElement>& b) {
                     return a.Get() != b.Get() &&
                            (a->CompareDocumentPosition(b.Get()) &
                             Node::kDocumentPositionFollowing);
                   });
  items.erase(std::unique(items.begin(), items.end(),
                          [](const cppgc::Persistent<HTMLPlugInElement>& a,
                             const cppgc::Persistent<HTMLPlugInElement>& b) {
                            return a.Get() == b.Get();
                          }),
              items.end());
  return items;
}

}  // namespace

HTMLPlugInElement::HTMLPlugInElement(Document& document,
                                     const std::u16string& local_name)
    : HTMLFrameOwnerElement(document, local_name) {}

HTMLPlugInElement::~HTMLPlugInElement() = default;

void HTMLPlugInElement::SetServiceType(const std::u16string& type) {
  std::u16string lower = base::ToLowerASCII(type);
  if (const size_t semicolon = lower.find(u';');
      semicolon != std::u16string::npos) {
    lower.resize(semicolon);
  }
  service_type_ = std::move(lower);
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
}

void HTMLPlugInElement::SetNeedsLayout() {
  if (PluginUpdates* const updates = PluginUpdatesOf(*this)) {
    updates->ScheduleLayout(*this);
  }
}

void HTMLPlugInElement::ReattachSubtree() {
  PluginUpdates* const updates = PluginUpdatesOf(*this);
  if (!updates) {
    return;
  }
  for (Node* node = this; node; node = node->NextInTree(this)) {
    if (node->IsElementNode() &&
        (static_cast<Element*>(node)->HasHTMLTagName(u"object") ||
         static_cast<Element*>(node)->HasHTMLTagName(u"embed"))) {
      updates->ScheduleAttach(*static_cast<HTMLPlugInElement*>(node));
    }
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

void HTMLPlugInElement::AttachLayoutTree() {
  if (has_layout_object_) {
    DetachLayoutTree();
  }
  Window* const window = GetDocument().DefaultView();
  if (!IsConnected() || !window || !window->GetFrame() ||
      !LayoutObjectIsNeeded()) {
    return;
  }
  has_layout_object_ = true;
  if (UsesFallbackContent()) {
    return;
  }
  PluginUpdates& updates = GetDocument().GetPluginUpdates();
  if (ContentFrame() && !dispose_view_) {
    // The frame that the element kept, which loads nothing again.
    has_embedded_view_ = true;
  } else if (!IsImageType() && NeedsPluginUpdate() &&
             GetObjectContentType() != ObjectContentType::kPlugin &&
             !is_delaying_load_event_) {
    is_delaying_load_event_ = true;
    GetDocument().IncrementLoadEventDelayCount();
    updates.LoadPluginsSoon();
  }
  // An image's layout object, which a Page has no image loader for, is laid
  // out with no plugin update.
  if (!IsImageType()) {
    updates.ScheduleLayout(*this);
  }
  dispose_view_ = false;
}

void HTMLPlugInElement::DetachLayoutTree() {
  // The next attach updates the plugin again.
  if (has_layout_object_ && !UsesFallbackContent()) {
    SetNeedsPluginUpdate(true);
  }
  has_layout_object_ = false;
  has_embedded_view_ = false;
  if (is_delaying_load_event_) {
    is_delaying_load_event_ = false;
    GetDocument().DecrementLoadEventDelayCount();
  }
}

void HTMLPlugInElement::UpdateAfterLayout() {
  if (!has_layout_object_ || UsesFallbackContent() || IsImageType() ||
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

bool HTMLPlugInElement::UsesFallbackContent() const {
  return false;
}

bool HTMLPlugInElement::LayoutObjectIsNeeded() const {
  for (const Node* ancestor = ParentNode(); ancestor;
       ancestor = ancestor->ParentNode()) {
    if (ancestor->IsElementNode() &&
        !LaysOutChildren(*static_cast<const Element*>(ancestor))) {
      return false;
    }
  }
  return true;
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
    const std::u16string* const content = element.FindAttribute(u"content");
    return content && base::EqualsCaseInsensitiveASCII(*content, u"drawable");
  }
  return !element.HasHTMLTagName(u"embed") &&
         !element.HasHTMLTagName(u"iframe") &&
         !element.HasHTMLTagName(u"frame") && !element.HasHTMLTagName(u"img") &&
         !element.HasHTMLTagName(u"video") && !element.HasHTMLTagName(u"audio");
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

void HTMLPlugInElement::DispatchErrorEvent() {
  bindings::EventInit init;
  Event* const event = Event::Create(u"error", init);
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
  // ContentSecurityPolicy::AllowObjectFromSource(): the document's object-src
  // allows the URL, or reports its violation and refuses it. No request of a
  // Page is held to a fetch directive yet: a Known Gap of #503's.
  //
  // MixedContentChecker::ShouldBlockFetch() of the request context OBJECT,
  // which is blockable: no request of a Page is held to mixed content yet,
  // a Known Gap of #503's.
  return true;
}

PluginUpdates::PluginUpdates(Document& document) : document_(&document) {}

void PluginUpdates::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  awaiting_attach_.Trace(visitor);
  awaiting_layout_.Trace(visitor);
  part_update_set_.Trace(visitor);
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
  RequestLayoutUpdate();
}

void PluginUpdates::ScheduleLayout(HTMLPlugInElement& element) {
  awaiting_layout_.push_back(&element);
  RequestLayoutUpdate();
}

void PluginUpdates::AddPartToUpdate(HTMLPlugInElement& element) {
  part_update_set_.EraseIf([&element](HTMLPlugInElement* item) {
    return !item || item == &element;
  });
  part_update_set_.push_back(&element);
}

void PluginUpdates::RequestLayoutUpdate() {
  Window* const window = document_->DefaultView();
  if (layout_update_requested_ || !window) {
    return;
  }
  layout_update_requested_ = true;
  window->RequestPostLifecycleSteps(base::BindOnce(
      [](const cppgc::WeakPersistent<PluginUpdates>& updates) {
        if (updates) {
          updates->layout_update_requested_ = false;
          updates->UpdateLayout();
        }
      },
      cppgc::WeakPersistent<PluginUpdates>(this)));
}

void PluginUpdates::UpdateLayoutTree() {
  const std::vector<cppgc::Persistent<HTMLPlugInElement>> elements =
      InTreeOrder(awaiting_attach_, *document_);
  awaiting_attach_.clear();
  for (const cppgc::Persistent<HTMLPlugInElement>& element : elements) {
    element->AttachLayoutTree();
  }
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
      elements.emplace_back(element);
    }
  }
  part_update_set_.clear();
  for (const cppgc::Persistent<HTMLPlugInElement>& element : elements) {
    if (element->NeedsPluginUpdate() && element->HasLayoutObject()) {
      element->UpdatePlugin();
    }
    // One that asked for itself again waits no more.
    HTMLPlugInElement* const updated = element.Get();
    part_update_set_.EraseIf([updated](HTMLPlugInElement* item) {
      return !item || item == updated;
    });
  }
  return part_update_set_.empty();
}

bool PluginUpdates::MayUpdateLayoutTree() const {
  const Window* const window = document_->DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame || !document_->HaveRenderBlockingStylesheetsLoaded()) {
    return false;
  }
  return !frame->Parent() || !document_->IsInitialOrSynchronousAboutBlank();
}

void PluginUpdates::DidFinishParsing() {
  if (!document_->IsInitialEmptyDocument() && MayUpdateLayoutTree()) {
    UpdateLayoutTree();
  }
}

void PluginUpdates::DidDispatchLoadEvent() {
  // A frame's view is visible while the Page's is, which a Page's always is
  // while it runs scripts.
  if (MayUpdateLayoutTree()) {
    UpdateLayout();
  }
}

}  // namespace mitto
