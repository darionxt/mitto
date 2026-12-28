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
//
// An element that loads what it names into a frame, object or embed, as
// Blink's HTMLPlugInElement has it, with the plugin updates of its document,
// which Blink's Document and LocalFrameView keep, for what a Page models of a
// layout. An element that is inserted holds its document's load event back
// until the document's layout tree next updates, which gives it a layout
// object, unless it needs none: at the next rendering opportunity, after its
// animation frame callbacks, as parsing finishes, after the load event, or as
// a script looks at one of its properties. One with a layout object that has
// no frame to show then holds the load event back on, until its plugin
// update, which runs from a task after the layout that follows, or at once
// for a script's look. The update loads a document, or any type that a frame
// shows, in a frame that the element holds, by its type, else its URL's
// extension, and nothing for a plugin's type, as a Page has no plugins. An
// image's type gives a layout object of an image and no plugin update: the
// element's image loader, as Blink's HTMLImageLoader, loads the image with no
// frame as the element gets its first layout object, and again as its URL
// changes.
//
// Upstream: third_party/blink/renderer/core/html/html_plugin_element.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
// Upstream: third_party/blink/renderer/core/layout/layout_embedded_object.cc
#ifndef MITTO_DOM_HTML_PLUGIN_ELEMENT_H_
#define MITTO_DOM_HTML_PLUGIN_ELEMENT_H_

#include <cstdint>
#include <string>

#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

class GURL;

namespace mitto {

class Document;
class HTMLInputElement;
class ImageLoader;

class HTMLPlugInElement : public HTMLFrameOwnerElement {
 public:
  ~HTMLPlugInElement() override;

  // The named getter of the element's bindings, which Blink gives both
  // plugin elements with [LegacyOverrideBuiltIns], so that it sees each
  // property first: it lays the document out and runs the plugin updates
  // that wait, as LayoutEmbeddedContentForJSBindings() does, and gives
  // nothing, as a Page has no plugin to script, so that the property goes as
  // it would without it.
  v8::Local<v8::Value> AnonymousNamedGetter(const std::u16string& name);
  // Whether it names a property, which the bindings ask as the getter's:
  // never, once the plugin updates have run.
  bool NamedPropertyQuery(const std::u16string& name);
  // The named setter, which runs for each assignment, as the bindings of an
  // interface that abuses named properties run it, and does the same as the
  // getter, as PluginWrapper() lays out, leaving the assignment to go on.
  bool AnonymousNamedSetter(const std::u16string& name,
                            v8::Local<v8::Value> value);

  // The object and embed elements in `root`, its shadow trees included, get
  // their layout objects anew at the next layout tree update, as Blink's
  // subtree reattach gives them, such as once a canvas becomes drawable.
  static void ReattachPluginElementsIn(Node& root);

  // Whether `element` has a place that layout gives a layout object: in its
  // document's flat tree, which a host's child that no slot takes is not, and
  // under no ancestor whose layout lays none of its children out. Its styles
  // are up to date.
  static bool IsInLaidOutFlatTree(const Element& element);
  // Whether the layout of `element`, an ancestor, lays out its children.
  static bool LaysOutChildren(const Element& element);

  // HTMLObjectElement::UseFallbackContent(): whether it shows its fallback
  // content in place of what it loaded, which an embed has none of.
  virtual bool UsesFallbackContent() const;

  // HTMLPlugInElement::IsImageType(): what the element names is an image,
  // by its type or its URL's.
  bool IsImageType() const;
  // HTMLPlugInElement::GetLayoutEmbeddedObject(): whether the element's box
  // is that of a frame or a plugin, whether or not it shows one, and not an
  // image's or that of fallback content.
  bool HasLayoutEmbeddedObject() const;

  // Element's: what makes any element focusable makes it so; otherwise it is
  // while it shows its frame or a plugin. Chrome makes a placeholder plugin,
  // which can have the focus, for a type that it has no plugin for.
  bool IsFocusableStyle() const override;

  // The element has a new box, which may be laid out before AttachLayoutTree().
  // It does not get the view of a frame that is to load something else.
  void DidGetEmbeddedObject();
  // Whether the view of the frame's document is the box's, as it is not for a
  // box that the element got to load something else, until that has come.
  bool HasFrameViewInBox() const;

  // HTMLPlugInElement::ImageLoader(): the loader of the element's image, for
  // an image's type, null until the element first loads one.
  ImageLoader* GetImageLoader() const { return image_loader_.Get(); }

  // HTMLPlugInElement::DispatchErrorEvent(): error at the element, and load,
  // which its image loader fires too.
  void DispatchErrorEvent();
  void DispatchLoadEvent();

  // Node and Element:
  void Trace(cppgc::Visitor* visitor) const override;
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void DidNotifySubtreeInsertionsToDocument() override;
  void RemovedFrom(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;
  void DidAttachBoxes() override;
  void DidDetachBoxes() override;

 protected:
  friend class PluginUpdates;

  HTMLPlugInElement(Document& document, const std::u16string& local_name);

  // What decides what the element loads: its URL, as its attribute gives it,
  // and its type, in lower case up to a semicolon.
  // A data: URL gives an empty type its own (UpdateServiceTypeIfEmpty()).
  const std::u16string& Url() const { return url_; }
  void SetUrl(std::u16string url);
  const std::u16string& ServiceType() const { return service_type_; }
  void SetServiceType(const std::u16string& type);

  // Whether the plugin update is due, which only a layout that finds the
  // element with no frame to show runs. One that the parser makes has none
  // due until an attribute or its children's end asks for one.
  bool NeedsPluginUpdate() const { return needs_plugin_update_; }
  void SetNeedsPluginUpdate(bool needs) { needs_plugin_update_ = needs; }
  // Whether the element has a layout object, which it has from the layout
  // tree update after its insertion while LayoutObjectIsNeeded().
  bool HasLayoutObject() const { return has_layout_object_; }
  // HTMLPlugInElement::SetDisposeView(): the frame that the element holds
  // is not its layout object's view again after the next attach.
  void SetDisposeView() { dispose_view_ = true; }
  // HTMLPlugInElement::ReattachOnPluginChangeIfNeeded(): with a plugin
  // update due, and not showing fallback content, the element gets its
  // layout object anew at the next layout tree update, without its frame's
  // view, so that the layout after it updates the plugin. One with no layout
  // object only for `require_layout` false.
  void ReattachOnPluginChangeIfNeeded(bool require_layout);
  // Its layout object is laid out again at the next layout, as Blink's
  // SetNeedsLayoutAndFullPaintInvalidation() asks.
  void SetNeedsLayout();
  // The element and the plugin elements under it get their layout objects
  // anew at the next layout tree update, as Blink's subtree reattach gives
  // them, once an object shows its fallback content.
  void ReattachSubtree();

  // HTMLObjectElement::UpdatePluginInternal() or HTMLEmbedElement's.
  virtual void UpdatePluginInternal() = 0;

  // HTMLPlugInElement::RequestObject(): loads what the element names, as a
  // frame for a document, a type that a frame shows or an image's type.
  // False for no URL and no type, a javascript: URL, what may not load, and
  // a plugin's type or another that nothing shows.
  bool RequestObject();

  // HTMLPlugInElement::AllowedToLoadFrameURL(): a javascript: URL, where the
  // element holds a frame, needs the document to reach the frame's origin.
  bool AllowedToLoadFrameUrl() const;

  // The element's image loader, made if it has none, runs the HTML
  // Standard's "update the image data", as a new URL asks with
  // `ignore_previous_error`.
  void UpdateImageLoader(bool ignore_previous_error);

  // The update's OverrideFlashEmbedWithHTML(): a legacy Flash video embed's
  // URL becomes its HTML player's, of type text/html, as Chrome's renderer
  // client rewrites it (flash_embed_rewrite.h).
  void OverrideFlashEmbedWithHtml();

  // Whether the element would have a layout object: none inside an element
  // whose layout lays none of its children out, such as an object that shows
  // what it loaded rather than its fallback content, a frame, an image or a
  // video, and, for an embed, none without src or type
  // (HTMLEmbedElement::LayoutObjectIsNeeded()). Its styles are up to date.
  virtual bool LayoutObjectIsNeeded() const;

 private:
  enum class ObjectContentType { kNone, kImage, kFrame, kPlugin };

  // HTMLPlugInElement::UpdateServiceTypeIfEmpty().
  void UpdateServiceTypeIfEmpty();

  // HTMLPlugInElement::GetObjectContentType(), for the type that the element
  // gives, else its URL's well-known one.
  ObjectContentType GetObjectContentType() const;

  // HTMLPlugInElement::AllowedToLoadObject(): no empty URL and type, nor a
  // URL that does not parse, nor a Java applet's type; then the document's
  // object-src and mixed content, which #503 holds the element's load to.
  bool AllowedToLoadObject(const GURL& url, const std::u16string& mime_type);

  // HTMLPlugInElement::AttachLayoutTree(), from the layout tree update: the
  // element gets a layout object if it needs one, which shows its frame
  // again if it has one and may, or else, with a plugin update due, holds
  // the load event back and has its document load plugins soon.
  void AttachLayoutTree();
  // HTMLPlugInElement::DetachLayoutTree(): its layout object goes, with the
  // load event that it held back.
  void DetachLayoutTree();
  // LayoutEmbeddedObject::UpdateAfterLayout(): one laid out with no frame to
  // show waits for the plugin updates.
  void UpdateAfterLayout();
  // HTMLPlugInElement::UpdatePlugin(), which the plugin updates run: the
  // update, then the load event that the element held back goes.
  void UpdatePlugin();
  // HTMLPlugInElement::LayoutEmbeddedContentForJSBindings().
  void UpdateForJSBindings();

  cppgc::Member<ImageLoader> image_loader_;
  std::u16string url_;
  std::u16string service_type_;
  bool needs_plugin_update_ = true;
  bool has_layout_object_ = false;
  // Whether the layout object is an image's, as the type was at its attach.
  bool layout_object_is_image_ = false;
  // Whether the layout object is an embedded object's whose plugin is not
  // missing: one that the document's Content-Security-Policy blocks is.
  bool plugin_is_available_ = false;
  // Whether the layout object shows the element's frame, as Blink's
  // LayoutEmbeddedContent has the frame's view as its EmbeddedContentView.
  bool has_embedded_view_ = false;
  bool dispose_view_ = false;
  // The document of the frame that the box does not show.
  cppgc::WeakMember<const Document> former_document_;
  bool is_delaying_load_event_ = false;
  // The ID of the plugin updates whose set holds the element, 0 for none.
  uint64_t queued_in_updates_ = 0;
};

// The plugin updates of a document of a window, as Blink's Document and
// LocalFrameView keep them, which the document makes once a plugin element is
// inserted into it, and the layout tree updates that attach its plugin
// elements and image buttons.
class PluginUpdates final : public cppgc::GarbageCollected<PluginUpdates> {
 public:
  explicit PluginUpdates(Document& document);

  // Document::DelayLoadEventUntilLayoutTreeUpdate(): the load event waits for
  // the next layout tree update.
  void DelayLoadEventUntilLayoutTreeUpdate();
  // `element` gets its layout object, anew if it has one, at the next layout
  // tree update, which the next rendering opportunity runs if nothing else
  // does first.
  void ScheduleAttach(HTMLPlugInElement& element);
  // An image button gets its layout object, anew if it has one, at the next
  // layout tree update, as `element` asks once until then
  // (HTMLInputElement::RequestAttach()).
  void ScheduleImageInputAttach(HTMLInputElement& element);
  // `element`, a plugin element or an image button, has no box, and gets its
  // layout object once a change of a style or of the flat tree gives it one,
  // which the next frame after the change finds.
  void WaitForBox(Element& element);
  // `element` is laid out at the next layout.
  void ScheduleLayout(HTMLPlugInElement& element);
  // The object, embed and image button elements of `root`'s flat tree get
  // their layout objects anew at the next layout tree update, which finds
  // them then.
  void ScheduleSubtreeAttach(Node& root);
  // LocalFrameView::AddPartToUpdate().
  void AddPartToUpdate(HTMLPlugInElement& element);
  // Document::LoadPluginsSoon(): a layout from a task of the internal loading
  // task source, as Blink's plugin loading timer runs one.
  void LoadPluginsSoon();

  // Document::UpdateStyleAndLayoutTree(): the elements that wait get their
  // layout objects, in tree order, and the load event waits no longer for
  // the update.
  void UpdateLayoutTree();
  // Document::UpdateStyleAndLayout(): the same, then the layout of those
  // that wait for one, after which the plugin updates run from a task
  // (LocalFrameView::ScheduleUpdatePluginsIfNecessary()).
  void UpdateLayout();
  // LocalFrameView::FlushAnyPendingPostLayoutTasks(): the plugin updates
  // that wait for their task run now.
  void FlushAnyPendingPostLayoutTasks();

  // Document::FinishedParsing()'s layout tree update, of a document that is
  // not its frame's initial one, with no style sheet that blocks rendering
  // left, in the top-level frame or one that had loaded another document.
  void DidFinishParsing();
  // Document::DispatchLoadEventAndFinalize()'s layout after the load event,
  // on the same terms, but for a document of a frame that had loaded only
  // its initial one.
  void DidDispatchLoadEvent();

  void Trace(cppgc::Visitor* visitor) const;

 private:
  // Document::UnblockLoadEventAfterLayoutTreeUpdate().
  void UnblockLoadEventAfterLayoutTreeUpdate();
  // Forgets those that wait for a box no longer.
  void UpdateAwaitingBox();
  // Adds the elements of the roots that wait to those that wait to attach.
  void CollectSubtreeAttaches();
  void ScheduleUpdatePluginsIfNecessary();
  // LocalFrameView::UpdatePluginsTimerFired(): the updates, twice at most
  // for those that the first round asked for.
  void UpdatePluginsTimerFired();
  // LocalFrameView::UpdatePlugins(): each element that waits, with a layout
  // object and a plugin update due, updates; true once none waits.
  bool UpdatePlugins();

  cppgc::Member<Document> document_;
  WeakHeapVector<Node> awaiting_subtree_attach_;
  WeakHeapVector<HTMLPlugInElement> awaiting_attach_;
  WeakHeapVector<HTMLInputElement> awaiting_image_input_attach_;
  // Those without a box, some more than once.
  WeakHeapVector<Element> awaiting_box_;
  WeakHeapVector<HTMLPlugInElement> awaiting_layout_;
  WeakHeapVector<HTMLPlugInElement> part_update_set_;
  bool delay_load_event_until_layout_tree_update_ = false;
  // The tasks that wait, by number, 0 for none.
  uint64_t plugin_loading_task_ = 0;
  uint64_t update_plugins_task_ = 0;
  uint64_t last_task_ = 0;
  // Its own, which no other plugin updates of the process have.
  uint64_t id_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_PLUGIN_ELEMENT_H_
