// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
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
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008 Alp Toker <alp@atoker.com>
// Copyright (C) Research In Motion Limited 2009. All rights reserved.
// Copyright (C) 2011 Kris Jordan <krisjordan@gmail.com>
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
// Copyright 2022 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/document.h"

#include <algorithm>
#include <utility>
#include <variant>
#include <vector>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_document.h"
#include "mitto/bindings/v8_window.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/media_values.h"
#include "mitto/css/property_registry.h"
#include "mitto/dom/adopted_style_sheet_list.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/animation_clock.h"
#include "mitto/dom/animation/css_animations.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/animation/document_timeline.h"
#include "mitto/dom/animation/element_animations.h"
#include "mitto/dom/animation/post_style_update_scope.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/attached_traversals.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/before_unload_event.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/cdata_section.h"
#include "mitto/dom/child_list_mutation_scope.h"
#include "mitto/dom/comment.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/cookie_jar.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/document_named_properties.h"
#include "mitto/dom/document_parser.h"
#include "mitto/dom/document_script_runner.h"
#include "mitto/dom/document_type.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/document_xslt.h"
#include "mitto/dom/dom_implementation.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_fragment_anchor.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_factory.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/font_face_cache.h"
#include "mitto/dom/font_face_set.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/history_item.h"
#include "mitto/dom/html_all_collection.h"
#include "mitto/dom/html_details_element.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/html_document.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/html_head_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_plugin_element.h"
#include "mitto/dom/html_script_element.h"
#include "mitto/dom/http_refresh_scheduler.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/intersection_observer_controller.h"
#include "mitto/dom/layout_shift_tracker.h"
#include "mitto/dom/layout_tree_builder.h"
#include "mitto/dom/lazy_load_media_observer.h"
#include "mitto/dom/mathml_element.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/media_query_matcher.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/navigation.h"
#include "mitto/dom/navigation_client.h"
#include "mitto/dom/navigation_scroll.h"
#include "mitto/dom/node_iterator.h"
#include "mitto/dom/node_lists_node_data.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/page_dismissal_scope.h"
#include "mitto/dom/page_transition_event.h"
#include "mitto/dom/paint_timing.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/performance_timing_confidence.h"
#include "mitto/dom/permissions_policy.h"
#include "mitto/dom/post_layout_snapshot_client.h"
#include "mitto/dom/processing_instruction.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/range.h"
#include "mitto/dom/render_blocking_resource_manager.h"
#include "mitto/dom/resize_observer.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/sanitizer.h"
#include "mitto/dom/scoped_style_resolver.h"
#include "mitto/dom/script_forbidden_scope.h"
#include "mitto/dom/selection.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_images.h"
#include "mitto/dom/style_sheet_list.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_element_factory.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_use_element.h"
#include "mitto/dom/text.h"
#include "mitto/dom/transform_source.h"
#include "mitto/dom/tree_walker.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/visual_viewport.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/encoding/text_codec.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "mitto/encoding/url_with_encoding.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_embedded_content.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/snap_coordinator.h"
#include "mitto/mime_types.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "third_party/icu/source/i18n/unicode/gregocal.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/third_party/mozilla/url_parse.h"
#include "url/url_canon.h"
#include "url/url_constants.h"
#include "url/url_util.h"
#include "v8/include/cppgc/liveness-broker.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

namespace mitto {

namespace {

void ThrowInvalidTagName(const std::u16string& name,
                         bindings::ExceptionState& exception_state) {
  exception_state.ThrowDOMException(
      "InvalidCharacterError",
      base::StrCat({"The tag name provided ('", base::UTF16ToUTF8(name),
                    "') is not a valid name."}));
}

// Blink's FlattenCreateElementOptions(): the registry and the is value that
// createElement()'s or createElementNS()'s options give, the document's
// registry by default, and a string in place of the options gives no is
// value. Null for a throw, the registry and is value being given together or
// a window's registry not the document's.
struct CreateElementOptions {
  CPPGC_PLUGIN_IGNORE("The document or the caller's options hold it.")
  raw_ptr<CustomElementRegistry> registry;
  std::optional<std::u16string> is;
};
std::optional<CreateElementOptions> FlattenCreateElementOptions(
    Document& document,
    const bindings::DOMStringOrElementCreationOptions& options,
    bindings::ExceptionState& exception_state) {
  CreateElementOptions result{.registry = document.CustomElementRegistry()};
  const auto* const dictionary =
      std::get_if<bindings::ElementCreationOptions>(&options);
  if (!dictionary) {
    return result;
  }
  result.is = dictionary->is;
  if (dictionary->custom_element_registry) {
    if (result.is) {
      exception_state.ThrowDOMException(
          "NotSupportedError",
          "The custom element registry and \"is\" option can't be set at the "
          "same time.");
      return std::nullopt;
    }
    result.registry = *dictionary->custom_element_registry;
  }
  if (result.registry && result.registry->IsGlobalRegistry() &&
      result.registry != document.CustomElementRegistry()) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "The registry provided is a global registry from another document");
    return std::nullopt;
  }
  return result;
}

// Blink's Document::CreateElement() with CreateElementFlags::
// ByCreateElement(), for createElement() and createElementNS(): an element of
// the HTML namespace that a definition may take is constructed now
// (custom_element.h).
Element* CreateHTMLElementForBinding(Document& document,
                                     const QualifiedName& name,
                                     const std::optional<std::u16string>& is,
                                     CustomElementRegistry* registry) {
  if (is || IsValidCustomElementName(name.local_name)) {
    return custom_element::CreateElement(document, name, is,
                                         /*asynchronous=*/false, registry);
  }
  Element* const element = CreateHTMLElement(document, name.local_name);
  if (name.prefix) {
    element->SetPrefixForCreateElementNS(name.prefix);
  }
  custom_element::SetRegistryOfCreatedElement(*element, registry);
  return element;
}

// How deep write() calls may nest, as Blink's kCMaxWriteRecursionDepth.
constexpr int kMaxWriteRecursionDepth = 21;

// Blink's NestingLevelIncrementer.
class NestingLevelIncrementer {
 public:
  explicit NestingLevelIncrementer(int& level) : level_(level) { ++*level_; }
  NestingLevelIncrementer(const NestingLevelIncrementer&) = delete;
  NestingLevelIncrementer& operator=(const NestingLevelIncrementer&) = delete;
  ~NestingLevelIncrementer() { --*level_; }

 private:
  const raw_ref<int> level_;
};

bool IsAsciiWhitespace(char16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}

// The HTML Standard's "strip and collapse ASCII whitespace".
std::u16string StripAndCollapseWhitespace(const std::u16string& text) {
  std::u16string result;
  bool in_whitespace = false;
  for (const char16_t c : text) {
    if (IsAsciiWhitespace(c)) {
      in_whitespace = true;
      continue;
    }
    if (in_whitespace && !result.empty()) {
      result += u' ';
    }
    in_whitespace = false;
    result += c;
  }
  return result;
}

}  // namespace

// static
Document* Document::Create() {
  // new Document(): the origin of the current window's document, and that
  // window as its execution context, as Blink's DocumentInit gives it, whose
  // policies its sinks of HTML hold to. A context that is no window's, as the
  // XML fuzz target's, whose fragments make template documents, gives none.
  Document* const document = bindings::MakeGarbageCollected<Document>(false);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!isolate || !isolate->InContext()) {
    return document;
  }
  Window* const window = Window::From(isolate, isolate->GetCurrentContext());
  if (window && window->HasDocument()) {
    document->SetOrigin(window->GetDocument().GetOrigin());
    document->SetCreator(window);
  }
  return document;
}

// static
Document* Document::CreateHTML() {
  return HTMLDocument::Create();
}

Document::Document(bool is_html)
    : Node(nullptr),
      is_html_(is_html),
      content_type_(is_html ? u"text/html" : u"application/xml") {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  if (isolate && isolate->InContext()) {
    creator_ = Window::From(isolate, isolate->GetCurrentContext());
  }
  // An HTMLDocument clears its XML version, as Blink's does.
  if (!is_html) {
    xml_version_ = u"1.0";
  }
  SetDocumentToSelf(this);
}

Document::~Document() = default;

ContentSecurityPolicy* Document::GetContentSecurityPolicy() {
  if (!content_security_policy_) {
    content_security_policy_ =
        bindings::MakeGarbageCollected<ContentSecurityPolicy>();
  }
  return content_security_policy_.Get();
}

void Document::InitContentSecurityPolicies(
    std::vector<network::ContentSecurityPolicy> policies) {
  GetContentSecurityPolicy()->AddPolicies(std::move(policies));
}

bool Document::HasHeaderDeliveredContentSecurityPolicy() {
  return GetContentSecurityPolicy()->HasHeaderDeliveredPolicy();
}

void Document::SetTransformSource(std::unique_ptr<TransformSource> source) {
  transform_source_ = std::move(source);
}

const bindings::WrapperTypeInfo* Document::GetWrapperTypeInfo() const {
  return &bindings::V8Document::kWrapperTypeInfo;
}

void Document::Trace(cppgc::Visitor* visitor) const {
  Node::Trace(visitor);
  visitor->RegisterWeakCallbackMethod<Document,
                                      &Document::ProcessPointerRawUpdateNodes>(
      this);
  visitor->Trace(id_target_observer_registry_);
  visitor->Trace(window_);
  visitor->Trace(custom_element_registry_);
  visitor->Trace(creator_);
  visitor->Trace(css_target_);
  visitor->Trace(images_);
  visitor->Trace(embeds_);
  visitor->Trace(links_);
  visitor->Trace(forms_);
  visitor->Trace(scripts_);
  visitor->Trace(anchors_);
  visitor->Trace(applets_);
  visitor->Trace(all_);
  visitor->Trace(style_sheets_);
  visitor->Trace(fonts_);
  visitor->Trace(scoped_style_resolver_);
  visitor->Trace(style_engine_);
  visitor->Trace(box_tree_);
  visitor->Trace(forced_node_);
  visitor->Trace(forced_range_);
  visitor->Trace(document_animations_);
  visitor->Trace(adopted_style_sheets_);
  visitor->Trace(feature_policy_);
  visitor->Trace(content_security_policy_);
  visitor->Trace(script_runner_);
  visitor->Trace(fetcher_);
  visitor->Trace(current_script_stack_);
  visitor->Trace(template_document_);
  visitor->Trace(template_document_host_);
  visitor->Trace(implementation_);
  visitor->Trace(traversals_);
  visitor->Trace(event_handler_);
  visitor->Trace(frame_selection_);
  visitor->Trace(editor_);
  visitor->Trace(selection_);
  visitor->Trace(plugin_updates_);
  visitor->Trace(style_images_);
  visitor->Trace(frame_scrolling_);
  visitor->Trace(paint_timing_);
  visitor->Trace(layout_shift_tracker_);
  visitor->Trace(view_transitions_);
  visitor->Trace(display_lock_document_state_);
  visitor->Trace(lazy_load_media_observer_);
  visitor->Trace(media_query_matcher_);
  visitor->Trace(lazy_loaded_auto_sized_img_observer_);
  visitor->Trace(navigation_scroll_);
  visitor->Trace(render_blocking_resource_manager_);
  visitor->Trace(parser_);
  visitor->Trace(load_timing_);
  visitor->Trace(top_layer_elements_);
  visitor->Trace(dialogs_leaving_top_layer_);
  visitor->Trace(popovers_leaving_top_layer_);
  visitor->Trace(all_open_dialogs_);
  visitor->Trace(popover_auto_stack_);
  visitor->Trace(popover_hint_stack_);
  visitor->Trace(popover_hint_stack_parent_);
  visitor->Trace(invoked_popovers_);
  visitor->Trace(popover_removal_root_);
  visitor->Trace(focused_element_);
  visitor->Trace(hover_element_);
  visitor->Trace(active_element_);
  visitor->Trace(sequential_focus_navigation_starting_point_);
  visitor->Trace(autofocus_candidates_);
  visitor->Trace(last_focused_radio_buttons_);
  visitor->Trace(post_layout_snapshot_clients_);
  visitor->Trace(dirty_shadow_roots_);
  visitor->Trace(inputs_waiting_for_shadow_trees_);
  visitor->Trace(elements_with_outdated_shadow_trees_);
  visitor->Trace(uses_waiting_for_shadow_trees_);
}

void Document::SetPopoverHintStackParent(HTMLElement* parent) {
  popover_hint_stack_parent_ = parent;
}

mitto::Location* Document::Location() const {
  return window_ ? window_->Location() : nullptr;
}

void Document::ScheduleSelectionchangeEvent() {
  // CoalesceSelectionchangeEvent is stable.
  if (has_scheduled_selectionchange_event_on_document_) {
    return;
  }
  has_scheduled_selectionchange_event_on_document_ = true;
  // EnqueueEvent(): a task of the document's execution context, which resets
  // the flag as the event fires (ResetEventQueueStatus()).
  WindowTasks* const tasks = GetTasks();
  if (!tasks) {
    return;
  }
  const cppgc::Persistent<Event> event(Event::Create(u"selectionchange", {}));
  event->SetTrusted(true);
  tasks->PostTask(
      TaskType::kMiscPlatformAPI,
      base::BindOnce(
          [](const cppgc::Persistent<Document>& document,
             const cppgc::Persistent<Event>& event) {
            document->has_scheduled_selectionchange_event_on_document_ = false;
            document->DispatchEvent(event.Get());
          },
          cppgc::Persistent<Document>(this), event));
}

WindowTasks* Document::GetTasks() const {
  if (window_) {
    return window_->GetTasks();
  }
  // A document of no window takes the tasks of the window whose script runs,
  // as Blink's Document::GetTaskRunner() takes its execution context's, and
  // none in a context that is no window's, as the XML fuzz target's is.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!isolate || !isolate->InContext()) {
    return nullptr;
  }
  Window* const window = Window::From(isolate, isolate->GetCurrentContext());
  return window ? window->GetTasks() : nullptr;
}

url::Origin Document::GetOrigin() const {
  if (origin_) {
    return *origin_;
  }
  // Each opaque origin made from a URL is new, and no other's.
  url::Origin origin = url::Origin::Create(GURL(url_));
  if (!origin.opaque()) {
    return origin;
  }
  if (!opaque_origin_) {
    opaque_origin_ = std::move(origin);
  }
  return *opaque_origin_;
}

namespace {

// What an OriginAccessEntry of a domain, which allows its subdomains, says of
// an origin's host.
enum class DomainMatch { kNoMatch, kMatch, kMatchButIsPublicSuffix };

// network::cors::IsSubdomainOfHost().
bool IsSubdomainOfHost(std::string_view subdomain, std::string_view host) {
  return subdomain.length() > host.length() &&
         subdomain[subdomain.length() - host.length() - 1] == '.' &&
         subdomain.ends_with(host);
}

// The public suffix of `host`, of the private registries too and an unknown
// one as its last label, as OriginAccessEntry takes it.
std::optional<std::string_view> PublicSuffixOf(std::string_view host) {
  return net::registry_controlled_domains::PermissiveGetHostRegistry(
      host, net::registry_controlled_domains::INCLUDE_UNKNOWN_REGISTRIES,
      net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
}

// OriginAccessEntry(origin whose domain is `domain`, kAllowSubdomains)
// .MatchesOrigin(), of an origin of the same scheme and port whose host is
// `host`: the same host, or else one under `domain`, which no IP address is,
// and short of a public suffix.
DomainMatch MatchDomain(const std::string& domain, const std::string& host) {
  if (domain == host) {
    return DomainMatch::kMatch;
  }
  if (url::HostIsIPAddress(domain) || !IsSubdomainOfHost(host, domain)) {
    return DomainMatch::kNoMatch;
  }
  size_t public_suffix_length =
      PublicSuffixOf(domain).transform(&std::string_view::size).value_or(0);
  if (public_suffix_length == 0) {
    public_suffix_length = domain.length();
  }
  if (domain.length() <= public_suffix_length + 1) {
    return DomainMatch::kMatchButIsPublicSuffix;
  }
  // IsPublicSuffixSubdomainOfHost(): the host's public suffix is longer than
  // the domain.
  const std::optional<std::string_view> host_suffix = PublicSuffixOf(host);
  if (host_suffix && !host_suffix->empty() &&
      IsSubdomainOfHost(*host_suffix, domain)) {
    return DomainMatch::kMatchButIsPublicSuffix;
  }
  return DomainMatch::kMatch;
}

}  // namespace

std::u16string Document::Domain() const {
  if (window_ && !IsCurrentDocumentOfItsWindow()) {
    return std::u16string();
  }
  const Window* const window = ExecutionContextWindow();
  if (!window || !window->HasDocument()) {
    return std::u16string();
  }
  const Document& document = window->GetDocument();
  if (const std::string* const domain = document.DomainSetInDom()) {
    return base::UTF8ToUTF16(*domain);
  }
  const url::Origin origin = document.GetOrigin();
  return origin.opaque() ? std::u16string() : base::UTF8ToUTF16(origin.host());
}

void Document::SetDomain(const std::u16string& raw_domain,
                         bindings::ExceptionState& exception_state) {
  // Blink's document has its window until it shuts down, as when its frame's
  // next document replaces it or its frame goes.
  if (!window_ || !IsCurrentDocumentOfItsWindow() || window_->LostFrame()) {
    exception_state.ThrowDOMException(
        "SecurityError", "A browsing context is required to set a domain.");
    return;
  }
  // A Page has no fenced frame, nor a WebUI scheme, for which Chrome forbids
  // relaxing the domain.
  if (IsSandboxed(SandboxFlags::kDocumentDomain)) {
    exception_state.ThrowDOMException(
        "SecurityError", "Assignment is forbidden for sandboxed iframes.");
    return;
  }
  // SecurityOrigin::CanonicalizeHost(): as a file: URL's host for a file:
  // origin, and else as a special URL's, which an opaque origin's empty
  // scheme gives too.
  const url::Origin origin = GetOrigin();
  url::RawCanonOutputT<char> output;
  url::Component host;
  const std::u16string_view view(raw_domain);
  const bool success =
      origin.scheme() == url::kFileScheme
          ? url::CanonicalizeFileHost(view, url::Component(view), output, host)
          : url::CanonicalizeSpecialHost(view, url::Component(view), output,
                                         host);
  if (!success) {
    exception_state.ThrowDOMException(
        "SecurityError", base::StrCat({"'", base::UTF16ToUTF8(raw_domain),
                                       "' could not be parsed properly."}));
    return;
  }
  const std::string new_domain(output.view());
  if (new_domain.empty()) {
    exception_state.ThrowDOMException("SecurityError",
                                      "'' is an empty domain.");
    return;
  }
  switch (MatchDomain(new_domain, origin.host())) {
    case DomainMatch::kNoMatch:
      exception_state.ThrowDOMException(
          "SecurityError",
          base::StrCat({"'", new_domain, "' is not a suffix of '",
                        base::UTF16ToUTF8(Domain()), "'."}));
      return;
    case DomainMatch::kMatchButIsPublicSuffix:
      exception_state.ThrowDOMException(
          "SecurityError",
          base::StrCat({"'", new_domain, "' is a top-level domain."}));
      return;
    case DomainMatch::kMatch:
      break;
  }
  // Ignored where the agent cluster is cross-origin isolated, which an
  // isolation by COOP and COEP or by Document-Isolation-Policy makes it, of a
  // concrete key where Chrome isolates processes, and else where it is keyed
  // by the origin, each with its warning.
  if (window_->AgentCrossOriginIsolated() ||
      window_->IsolatedByDocumentPolicy()) {
    window_->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "document.domain mutation is ignored because the surrounding agent "
        "cluster is cross-origin isolated.");
    return;
  }
  if (bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
          ->features()
          .IsEnabled(bindings::RuntimeFeature::kOriginIsolationHeader) &&
      window_->AgentClusterOriginKeyed()) {
    window_->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "document.domain mutation is ignored because the surrounding agent "
        "cluster is origin-keyed.");
    return;
  }
  if (!dom_domain_) {
    dom_domain_ = base::MakeRefCounted<
        base::RefCountedData<std::optional<std::string>>>();
  }
  dom_domain_->data = new_domain;
  // LocalWindowProxy::UpdateSecurityOrigin(): its context takes V8's own
  // token, so that V8 asks Window::CanAccess() of each access between it and
  // another context, which compares the domains. Those of the other
  // documents that share the domain keep theirs, as in Blink, where an
  // initial empty document has V8's own token already.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> context;
  if (ExecutionContext::V8ContextOf(isolate, window_.Get()).ToLocal(&context)) {
    context->UseDefaultSecurityToken();
  }
}

void Document::AliasOriginOf(Document& owner) {
  if (!owner.dom_domain_) {
    owner.dom_domain_ = base::MakeRefCounted<
        base::RefCountedData<std::optional<std::string>>>();
  }
  dom_domain_ = owner.dom_domain_;
}

void Document::CopyDomainOf(const Document& old) {
  if (const std::string* const domain = old.DomainSetInDom()) {
    dom_domain_ =
        base::MakeRefCounted<base::RefCountedData<std::optional<std::string>>>(
            *domain);
  }
}

// Blink's setDesignMode(): "on" or "off" in any case, and nothing for others.
void Document::SetDesignMode(const std::u16string& value) {
  if (base::EqualsCaseInsensitiveASCII(value, u"on")) {
    design_mode_ = true;
  } else if (base::EqualsCaseInsensitiveASCII(value, u"off")) {
    design_mode_ = false;
  }
  IncrementStyleVersion();
}

SVGSVGElement* Document::RootElement() const {
  Element* const element = DocumentElement();
  if (!element || element->NamespaceURI() != html_names::kSvgNamespace ||
      element->LocalName() != u"svg") {
    return nullptr;
  }
  return static_cast<SVGSVGElement*>(element);
}

Element* Document::ScrollingElement() {
  if (InQuirksMode()) {
    UpdateStyleAndLayoutTree();
  }
  return ScrollingElementNoLayout();
}

Element* Document::ScrollingElementNoLayout() const {
  if (!InQuirksMode()) {
    return DocumentElement();
  }
  Element* const body = FirstBodyElement();
  const LayoutObject* const box = body ? body->GetLayoutObject() : nullptr;
  return box && box->IsScrollContainer() ? nullptr : body;
}

// Blink's lastModified(): the response's Last-Modified, or else now, exploded
// in local time, which for a Page is that of its time zone, ICU's default, in
// the Gregorian calendar whatever the locale.
std::u16string Document::LastModified() const {
  const base::Time time = last_modified_.value_or(base::Time::Now());
  UErrorCode status = U_ZERO_ERROR;
  icu::GregorianCalendar calendar(status);
  calendar.setTime(time.InMillisecondsFSinceUnixEpoch(), status);
  const auto field = [&](UCalendarDateFields name) {
    return calendar.get(name, status);
  };
  const std::string text = base::StringPrintf(
      "%02d/%02d/%04d %02d:%02d:%02d", field(UCAL_MONTH) + 1, field(UCAL_DATE),
      field(UCAL_YEAR), field(UCAL_HOUR_OF_DAY), field(UCAL_MINUTE),
      field(UCAL_SECOND));
  return U_SUCCESS(status) ? base::ASCIIToUTF16(text) : std::u16string();
}

mitto::CustomElementRegistry* Document::CustomElementRegistry() const {
  if (custom_element_registry_ || waiting_for_custom_element_registry_) {
    return custom_element_registry_.Get();
  }
  return WindowCustomElementRegistry();
}

void Document::SetWindow(Window* window) {
  if (!window && window_ && !custom_element_registry_ &&
      !waiting_for_custom_element_registry_) {
    if (mitto::CustomElementRegistry* const registry =
            window_->ExistingCustomElements()) {
      SetCustomElementRegistry(registry);
    }
  }
  if (!window && frame_scrolling_) {
    frame_scrolling_->CancelScrollAnimations();
  }
  window_ = window;
  creator_ = nullptr;
  // Blink makes the manager with an HTML document of a window, which a
  // Page's document is from when it is first given its window.
  if (window && is_html_ && !render_blocking_resource_manager_) {
    render_blocking_resource_manager_ =
        bindings::MakeGarbageCollected<RenderBlockingResourceManager>(*this);
  }
}

mitto::CustomElementRegistry* Document::WindowCustomElementRegistry() const {
  return window_ ? window_->CustomElements() : nullptr;
}

void Document::SetCustomElementRegistry(
    mitto::CustomElementRegistry* registry) {
  custom_element_registry_ = registry;
  waiting_for_custom_element_registry_ = !registry;
  if (registry) {
    registry->AssociatedWith(*this);
  }
}

mitto::CustomElementRegistry* Document::EffectiveGlobalCustomElementRegistry()
    const {
  mitto::CustomElementRegistry* const registry = CustomElementRegistry();
  return registry && registry->IsGlobalRegistry() ? registry : nullptr;
}

HTMLCollection* Document::Collection(cppgc::Member<HTMLCollection>& cached,
                                     HTMLCollection::Type type) {
  if (!cached) {
    cached = HTMLCollection::Create(this, type);
  }
  return cached.Get();
}

HTMLCollection* Document::Images() {
  return Collection(images_, HTMLCollection::Type::kDocImages);
}

HTMLCollection* Document::Embeds() {
  return Collection(embeds_, HTMLCollection::Type::kDocEmbeds);
}

HTMLCollection* Document::Links() {
  return Collection(links_, HTMLCollection::Type::kDocLinks);
}

HTMLCollection* Document::Forms() {
  return Collection(forms_, HTMLCollection::Type::kDocForms);
}

HTMLCollection* Document::Scripts() {
  return Collection(scripts_, HTMLCollection::Type::kDocScripts);
}

HTMLCollection* Document::Anchors() {
  return Collection(anchors_, HTMLCollection::Type::kDocAnchors);
}

HTMLCollection* Document::Applets() {
  return Collection(applets_, HTMLCollection::Type::kDocApplets);
}

HTMLAllCollection* Document::All() {
  if (!all_) {
    all_ = HTMLAllCollection::Create(this);
  }
  return all_.Get();
}

// Blink's Document::cookie() and setCookie(), for a document that cookies are
// enabled for, and whose origin can have cookies exactly when the Page
// program has given it a jar.
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_utilities.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
std::u16string Document::Cookie(
    bindings::ExceptionState& exception_state) const {
  if (!IsCurrentDocumentOfItsWindow()) {
    return std::u16string();
  }
  if (!cookie_jar_) {
    if (!cookie_url_of_no_cookies_) {
      ThrowCookiesDenied(exception_state);
    }
    return std::u16string();
  }
  return cookie_jar_->Cookies();
}

void Document::SetCookie(const std::u16string& value,
                         bindings::ExceptionState& exception_state) {
  if (!IsCurrentDocumentOfItsWindow()) {
    return;
  }
  if (!cookie_jar_) {
    if (!cookie_url_of_no_cookies_) {
      ThrowCookiesDenied(exception_state);
    }
    return;
  }
  cookie_jar_->SetCookie(value);
}

bool Document::IsCurrentDocumentOfItsWindow() const {
  return window_ && window_->HasContext() && window_->HasDocument() &&
         &window_->GetDocument() == this;
}

void Document::ThrowCookiesDenied(
    bindings::ExceptionState& exception_state) const {
  exception_state.ThrowDOMException(
      "SecurityError", IsSandboxed(SandboxFlags::kOrigin)
                           ? "The document is sandboxed and lacks the "
                             "'allow-same-origin' flag."
                       : url_.starts_with(u"data:")
                           ? "Cookies are disabled inside 'data:' URLs."
                           : "Access is denied for this document.");
}

std::u16string Document::ReadyState() const {
  switch (readiness_) {
    case Readiness::kLoading:
      return u"loading";
    case Readiness::kInteractive:
      return u"interactive";
    case Readiness::kComplete:
      return u"complete";
  }
  NOTREACHED();
}

v8::Local<v8::Promise> Document::HasStorageAccess() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // DocumentStorageAccess::hasStorageAccess(): a document with no frame, one
  // that no window shows, one whose frame went or one that its frame left,
  // rejects at once, in the relevant realm of the document, as Blink's
  // ScriptPromise::RejectWithDOMException() makes the promise even where a
  // resolver would settle nothing. The standalone program's window, which
  // has no frame, has one while it has its context.
  if (!window_ || (!window_->GetFrame() && !window_->HasContext())) {
    const v8::Local<v8::Context> context =
        bindings::ReceiverRealmScope::CreationContext(isolate);
    const v8::Context::Scope context_scope(context);
    return bindings::RejectedPromise(
        isolate,
        CreateDOMException(isolate, "InvalidStateError",
                           "hasStorageAccess: Cannot be used unless the "
                           "document is fully active."));
  }
  // Otherwise it resolves at once: false for an opaque origin, a
  // credentialless document and outside a secure context, and otherwise
  // whether the document's cookies are enabled, which they are in a new
  // profile. The top-level about:blank, whose scripts are those of the
  // standalone program, has a page's.
  const bool access = !(GetOrigin().opaque() && window_->IsInFrame()) &&
                      !credentialless_ && window_->IsSecureContextForBindings();
  return bindings::PromiseResolve(isolate, v8::Boolean::New(isolate, access));
}

const base::UnguessableToken& Document::CredentiallessNonce() const {
  if (!credentialless_nonce_) {
    credentialless_nonce_ = base::UnguessableToken::Create();
  }
  return *credentialless_nonce_;
}

PermissionsPolicy* Document::FeaturePolicy() {
  if (!feature_policy_ && window_) {
    feature_policy_ = PermissionsPolicy::Create(*window_);
  }
  return feature_policy_.Get();
}

void Document::InheritPermissionsPolicyFrom(Document& other) {
  permissions_policy_state_ = std::make_unique<PermissionsPolicyState>(
      other.GetPermissionsPolicyState());
}

const PermissionsPolicyState& Document::GetPermissionsPolicyState() {
  if (!permissions_policy_state_) {
    permissions_policy_state_ = std::make_unique<PermissionsPolicyState>(
        /*parent=*/nullptr, ParsedPolicy(), GetOrigin(),
        window_ &&
            IsUnloadDeprecated(window_->Start().features.deprecated_unload,
                               GetOrigin()),
        /*is_headerless=*/false, ParsedPolicy());
  }
  return *permissions_policy_state_;
}

void Document::ApplyPermissionsPolicy(Document* parent,
                                      const ParsedPolicy& container_policy,
                                      const DeprecatedUnload& deprecated_unload,
                                      bool is_headerless,
                                      ParsedPolicy declared) {
  permissions_policy_state_ = std::make_unique<PermissionsPolicyState>(
      parent ? &parent->GetPermissionsPolicyState() : nullptr, container_policy,
      GetOrigin(), IsUnloadDeprecated(deprecated_unload, GetOrigin()),
      is_headerless, std::move(declared));
}

bool Document::IsFeatureEnabled(std::string_view feature) {
  return window_ &&
         GetPermissionsPolicyState().IsEnabled(PolicyFeatureNamed(feature));
}

bool Document::IsFeatureEnabledOrReport(std::string_view feature,
                                        std::string_view message) {
  const bool enabled = IsFeatureEnabled(feature);
  if (!enabled && window_ && window_->HasContext()) {
    window_->AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat(
            {"Permissions policy violation: ",
             message.empty()
                 ? base::StrCat({feature, " is not allowed in this document."})
                 : std::string(message)}));
  }
  return enabled;
}

void Document::SetReadiness(Readiness readiness) {
  if (readiness == readiness_) {
    return;
  }
  if (DocumentLoadTiming* const timing = load_timing_.Get()) {
    switch (readiness) {
      case Readiness::kLoading:
        if (timing->dom_loading.is_null()) {
          timing->dom_loading = base::TimeTicks::Now();
        }
        break;
      case Readiness::kInteractive:
        if (timing->dom_interactive.is_null()) {
          timing->dom_interactive = base::TimeTicks::Now();
          // Chrome's renderer tells its browser process, which answers with
          // the navigation's confidence from a later task: high, as for any
          // navigation once the browser has started, with its noise.
          if (WindowTasks* const tasks =
                  window_ ? window_->GetTasks() : nullptr) {
            tasks->PostTask(
                TaskType::kInternalNavigationAssociated,
                base::BindOnce(
                    [](const cppgc::Persistent<DocumentLoadTiming>& timing) {
                      timing->high_confidence =
                          PerformanceTimingConfidence::DrawHighConfidence();
                    },
                    cppgc::Persistent<DocumentLoadTiming>(timing)));
          }
        }
        break;
      case Readiness::kComplete:
        if (timing->dom_complete.is_null()) {
          timing->dom_complete = base::TimeTicks::Now();
        }
        break;
    }
  }
  readiness_ = readiness;
  bindings::EventInit init;
  Event* const event = Event::Create(u"readystatechange", init);
  event->SetTrusted(true);
  DispatchEvent(event);
}

Document::PageDismissalType Document::PageDismissal() const {
  switch (load_event_progress_) {
    case LoadEventProgress::kBeforeUnloadEventInProgress:
      return PageDismissalType::kBeforeUnloadDismissal;
    case LoadEventProgress::kPageHideInProgress:
      return PageDismissalType::kPageHideDismissal;
    case LoadEventProgress::kUnloadVisibilityChangeInProgress:
      return PageDismissalType::kUnloadVisibilityChangeDismissal;
    case LoadEventProgress::kUnloadEventInProgress:
      return PageDismissalType::kUnloadDismissal;
    default:
      return PageDismissalType::kNoDismissal;
  }
}

void Document::SetInitialEmptyDocument() {
  initial_empty_ = true;
  initial_or_synchronous_about_blank_ = true;
  loader_has_history_item_ = false;
  load_event_progress_ = LoadEventProgress::kLoadEventCompleted;
}

bool Document::DispatchBeforeUnloadEvent(bool& did_allow_navigation) {
  // The HTML Standard's prompt to unload, which FrameLoader::ShouldClose()
  // runs with the ignore-opens-during-unload counter up, so that open() and
  // write() do nothing meanwhile.
  const IgnoreOpensDuringUnloadCountIncrementer ignore_opens_during_unload(
      *this);
  if (!window_ || !Body()) {
    return true;
  }
  // A navigation that a beforeunload listener starts.
  if (load_event_progress_ == LoadEventProgress::kBeforeUnloadEventInProgress) {
    return false;
  }
  const PageDismissalScope in_page_dismissal;
  BeforeUnloadEvent* const event = BeforeUnloadEvent::Create();
  {
    const base::AutoReset<LoadEventProgress> in_progress(
        &load_event_progress_, LoadEventProgress::kBeforeUnloadEventInProgress);
    window_->DispatchEventWithTarget(event, this);
  }
  const bool canceled_by_script =
      !event->ReturnValue().empty() || event->DefaultPrevented();
  if (window_->LostFrame() || !canceled_by_script) {
    return true;
  }
  // Intervention::GenerateReport().
  const Frame* const frame = window_->GetFrame();
  if (!frame || !frame->HasStickyUserActivation()) {
    window_->AddConsoleMessage(
        ConsoleLevel::kError,
        "Blocked attempt to show a 'beforeunload' confirmation panel for a "
        "frame that never had a user gesture since its load. "
        "https://www.chromestatus.com/feature/5082396709879808");
    return true;
  }
  if (did_allow_navigation) {
    window_->AddConsoleMessage(
        ConsoleLevel::kError,
        "Blocked attempt to show multiple 'beforeunload' confirmation panels "
        "for a single navigation.");
    return true;
  }
  if (IsSandboxed(SandboxFlags::kModals)) {
    return true;
  }
  // ChromeClient::OpenBeforeUnloadConfirmPanel(): the user leaves, a Known
  // Gap, as no caller hears of the question.
  did_allow_navigation = true;
  return true;
}

void Document::BeforeUnloadDoneWillUnload() {
  load_event_progress_ = LoadEventProgress::kBeforeUnloadEventHandled;
}

HttpRefreshScheduler& Document::GetHttpRefreshScheduler() {
  if (!http_refresh_scheduler_) {
    http_refresh_scheduler_ = std::make_unique<HttpRefreshScheduler>(*this);
  }
  return *http_refresh_scheduler_;
}

void Document::Abort() {
  // CancelParsing(): the parser goes, and the document is complete. The
  // refresh that the document scheduled goes with it.
  CancelParsing();
}

void Document::DispatchUnloadEvents() {
  // The HTML Standard's unload a document, which Blink's frame runs with the
  // ignore-opens-during-unload counter up, so that open() and write() do
  // nothing meanwhile.
  const IgnoreOpensDuringUnloadCountIncrementer ignore_opens_during_unload(
      *this);
  // The parser stops for good, and what more of the body comes goes unread.
  DetachParser();
  // FrameLoader::DispatchUnloadEventAndFillOldDocumentInfoIfNeeded().
  if (window_) {
    EnsureNavigationScroll().SaveScrollState();
  }
  if (load_event_progress_ == LoadEventProgress::kLoadEventNotRun ||
      load_event_progress_ >= LoadEventProgress::kPageHideInProgress ||
      !window_) {
    return;
  }
  // Blink stops once a listener has taken the frame away, as its document
  // loses its window then.
  const bool framed = window_->GetFrame() != nullptr;
  const auto frame_went = [this, framed] {
    return !window_ || (framed && !window_->GetFrame());
  };
  const PageDismissalScope in_page_dismissal;
  load_event_progress_ = LoadEventProgress::kPageHideInProgress;
  window_->DispatchEventWithTarget(
      PageTransitionEvent::CreateTrusted(u"pagehide", /*persisted=*/false),
      this);
  if (frame_went()) {
    return;
  }
  // The page is visible until this changes it, which Hidden() reads.
  const bool page_visible = !Hidden();
  load_event_progress_ = LoadEventProgress::kUnloadVisibilityChangeInProgress;
  if (page_visible) {
    DispatchVisibilityChange();
  }
  if (frame_went()) {
    return;
  }
  EnsureNavigationScroll().SaveScrollAnchor();
  load_event_progress_ = LoadEventProgress::kUnloadEventInProgress;
  {
    bindings::EventInit init;
    Event* const event = Event::Create(u"unload", init);
    event->SetTrusted(true);
    unload_event_start_ = base::TimeTicks::Now();
    window_->DispatchEventWithTarget(event, this);
    unload_event_end_ = base::TimeTicks::Now();
  }
  load_event_progress_ = LoadEventProgress::kUnloadEventHandled;
}

void Document::HideForBackForwardCache() {
  // LocalDOMWindow::DispatchPagehideEvent(), not for a document that has
  // started to unload.
  if (!window_ ||
      load_event_progress_ >= LoadEventProgress::kPageHideInProgress) {
    return;
  }
  window_->DispatchEventWithTarget(
      PageTransitionEvent::CreateTrusted(u"pagehide", /*persisted=*/true),
      this);
  const bool was_visible = !Hidden();
  page_hidden_ = true;
  if (was_visible) {
    DidChangePageVisibility();
  }
}

void Document::HideForClose() {
  if (!window_ ||
      load_event_progress_ >= LoadEventProgress::kPageHideInProgress) {
    return;
  }
  const bool was_visible = !Hidden();
  page_hidden_ = true;
  if (was_visible) {
    DidChangePageVisibility();
  }
}

void Document::DispatchFreezeEvent() {
  const base::AutoReset<bool> freezing(&freezing_in_progress_, true);
  bindings::EventInit init;
  Event* const event = Event::Create(u"freeze", init);
  event->SetTrusted(true);
  DispatchEvent(event);
}

bool Document::RefusesRequestWhileFreezing(const GURL& url) {
  if (!freezing_in_progress_ || !window_) {
    return false;
  }
  window_->AddConsoleMessage(
      ConsoleLevel::kError,
      base::StrCat({"Only fetch keepalive is allowed during onfreeze: ",
                    url.possibly_invalid_spec()}));
  return true;
}

void Document::DispatchResumeEvent() {
  bindings::EventInit init;
  Event* const event = Event::Create(u"resume", init);
  event->SetTrusted(true);
  DispatchEvent(event);
}

void Document::ShowFromBackForwardCache() {
  page_hidden_ = false;
  if (window_ && !Hidden()) {
    DidChangePageVisibility();
  }
}

void Document::DidChangePageVisibility() {
  // Page::SetVisibilityState(): the page's observers, the window's Performance
  // among them, which Chrome has made by then, hear of it before the document
  // does.
  window_->Performance()->PageVisibilityChanged(!Hidden());
  DispatchVisibilityChange();
  // An unload sends the event alone.
  if (view_transitions_) {
    view_transitions_->DidChangeVisibilityState();
  }
}

void Document::DispatchPersistedPageshowEvent(
    base::TimeTicks navigation_start) {
  if (window_) {
    window_->DispatchEventWithTarget(
        PageTransitionEvent::CreatePersistedPageshow(navigation_start), this);
  }
}

void Document::DispatchVisibilityChange() {
  // Document::DidChangeVisibilityState(): the event, then its deprecated
  // twin, both of which bubble.
  for (const char16_t* type :
       {u"visibilitychange", u"webkitvisibilitychange"}) {
    bindings::EventInit init;
    init.bubbles = true;
    Event* const event = Event::Create(type, init);
    event->SetTrusted(true);
    DispatchEvent(event);
  }
}

std::u16string Document::CompatMode() const {
  return InQuirksMode() ? u"BackCompat" : u"CSS1Compat";
}

DocumentType* Document::Doctype() const {
  for (Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsDocumentTypeNode()) {
      return static_cast<DocumentType*>(child);
    }
  }
  return nullptr;
}

std::u16string Document::Dir() const {
  Element* const root = DocumentElement();
  if (!root || !root->HasHTMLTagName(u"html")) {
    return u"";
  }
  return static_cast<HTMLElement*>(root)->Dir();
}

void Document::SetDir(const std::u16string& dir) {
  Element* const root = DocumentElement();
  if (root && root->HasHTMLTagName(u"html")) {
    root->SetAttributeWithoutValidation(u"dir", dir);
  }
}

std::u16string Document::BodyAttribute(std::u16string_view name) const {
  const HTMLElement* const body = Body();
  const std::u16string* const value =
      body ? body->FindAttribute(name) : nullptr;
  return value ? *value : u"";
}

bool Document::IsSVGDocument() const {
  return DocumentKindOf(base::UTF16ToUTF8(content_type_)) == DocumentKind::kSvg;
}

bool Document::IsFrameSet() const {
  const HTMLElement* const body = Body();
  return IsHTMLDocument() && body && body->HasHTMLTagName(u"frameset");
}

void Document::SetBodyAttribute(std::u16string_view name,
                                const std::u16string& value) {
  HTMLElement* const body = Body();
  if (!body || IsFrameSet()) {
    return;
  }
  const std::u16string* const current = body->FindAttribute(name);
  if (current && *current == value) {
    return;
  }
  body->SetAttributeWithoutValidation(name, value);
}

std::u16string Document::Title() const {
  // The HTML Standard: in a document whose element is an SVG svg element, the
  // first SVG title element child of it.
  if (Element* const root = DocumentElement();
      IsSVGElementNamed(root, u"svg")) {
    for (const Node* child = root->FirstChild(); child;
         child = child->NextSibling()) {
      if (IsSVGElementNamed(child, u"title")) {
        return StripAndCollapseWhitespace(child->ChildTextContent());
      }
    }
    return std::u16string();
  }
  // Otherwise the first HTML title element in the document, in tree order.
  for (const Node* node = FirstChild(); node; node = node->NextInTree(this)) {
    if (node->IsElementNode() &&
        static_cast<const Element*>(node)->HasHTMLTagName(u"title")) {
      return StripAndCollapseWhitespace(node->ChildTextContent());
    }
  }
  return std::u16string();
}

void Document::SetXmlVersion(const std::optional<std::u16string>& version,
                             bindings::ExceptionState& exception_state) {
  if (version != u"1.0") {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        base::StrCat({"This document does not support the XML version '",
                      base::UTF16ToUTF8(version.value_or(u"")), "'."}));
    return;
  }
  xml_version_ = version;
}

void Document::SetXmlStandalone(bool standalone,
                                bindings::ExceptionState& exception_state) {
  xml_standalone_ = standalone ? StandaloneStatus::kStandalone
                               : StandaloneStatus::kNotStandalone;
}

std::u16string Document::CharacterSet() const {
  return base::ASCIIToUTF16(encoding_);
}

void Document::SetEncoding(std::string_view encoding,
                           bool detected_heuristically,
                           bool saw_decoding_error) {
  DCHECK(!encoding.empty());
  // The loader sets the encoding after each piece of the body, so the tree is
  // searched only when windows-1252 gives way to another.
  Element* title_element = nullptr;
  if (encoding_ != encoding && encoding_ == kWindows1252EncodingName) {
    // The first title element in tree order, as Blink keeps its title element.
    for (Node* node = FirstChild(); node; node = node->NextInTree(this)) {
      if (node->IsElementNode() &&
          static_cast<Element*>(node)->HasHTMLTagName(u"title")) {
        title_element = static_cast<Element*>(node);
        break;
      }
    }
  }
  if (title_element && !title_element->FirstElementChild()) {
    const std::u16string text = title_element->DescendantTextContent();
    if (std::ranges::all_of(text, [](char16_t c) { return c <= 0xFF; })) {
      std::string original_bytes(text.begin(), text.end());
      bool saw_error = false;
      const std::u16string decoded = NewTextCodec(encoding)->Decode(
          base::as_byte_span(original_bytes), FlushBehavior::kDataEof,
          /*stop_on_error=*/false, saw_error);
      // textContent's setter: one Text node, or none for an empty string.
      title_element->RemoveChildren();
      if (!decoded.empty()) {
        title_element->ParserAppendChild(Text::Create(*this, decoded));
      }
    }
  }
  encoding_ = std::string(encoding);
  encoding_detected_heuristically_ = detected_heuristically;
  saw_decoding_error_ = saw_decoding_error;
}

void Document::SetTitle(const std::u16string& title) {
  Element* const root = DocumentElement();
  if (IsSVGElementNamed(root, u"svg")) {
    // The root's first SVG title element child, or a new one inserted as its
    // first child.
    Element* title_element = nullptr;
    for (Node* child = root->FirstChild(); child;
         child = child->NextSibling()) {
      if (IsSVGElementNamed(child, u"title")) {
        title_element = static_cast<Element*>(child);
        break;
      }
    }
    if (!title_element) {
      title_element =
          CreateElement(html_names::kSvgNamespace, std::nullopt, u"title");
      if (Node* const first = root->FirstChild()) {
        root->ParserInsertBefore(title_element, *first);
      } else {
        root->ParserAppendChild(title_element);
      }
    }
    // String replace all, one record for observers.
    const ChildListMutationScope mutation(*title_element);
    title_element->RemoveChildren();
    if (!title.empty()) {
      title_element->ParserAppendChild(Text::Create(*this, title));
    }
    return;
  }
  if (!root || !root->IsHTMLElement()) {
    return;
  }
  Element* title_element = nullptr;
  for (Node* node = FirstChild(); node; node = node->NextInTree(this)) {
    if (node->IsElementNode() &&
        static_cast<Element*>(node)->HasHTMLTagName(u"title")) {
      title_element = static_cast<Element*>(node);
      break;
    }
  }
  if (!title_element) {
    HTMLHeadElement* const head = Head();
    if (!head) {
      return;
    }
    title_element =
        CreateElement(html_names::kXhtmlNamespace, std::nullopt, u"title");
    head->ParserAppendChild(title_element);
  }
  // HTMLTitleElement's text setter: replace all with one Text node, one
  // record for observers.
  const ChildListMutationScope mutation(*title_element);
  title_element->RemoveChildren();
  if (!title.empty()) {
    title_element->ParserAppendChild(Text::Create(*this, title));
  }
}

Element* Document::FirstBodyElement() const {
  const Element* const root = DocumentElement();
  if (!root || !root->HasHTMLTagName(u"html")) {
    return nullptr;
  }
  for (Node* child = root->FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<Element*>(child)->HasHTMLTagName(u"body")) {
      return static_cast<Element*>(child);
    }
  }
  return nullptr;
}

HTMLElement* Document::Body() const {
  Element* const root = DocumentElement();
  if (!root || !root->HasHTMLTagName(u"html")) {
    return nullptr;
  }
  for (Node* child = root->FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        (static_cast<Element*>(child)->HasHTMLTagName(u"body") ||
         static_cast<Element*>(child)->HasHTMLTagName(u"frameset"))) {
      return static_cast<HTMLElement*>(child);
    }
  }
  return nullptr;
}

void Document::SetBody(HTMLElement* body,
                       bindings::ExceptionState& exception_state) {
  if (!body) {
    exception_state.ThrowDOMException(
        "HierarchyRequestError",
        "The 1st argument provided is either null, or an invalid HTMLElement "
        "object.");
    return;
  }
  Element* const root = DocumentElement();
  if (!root) {
    exception_state.ThrowDOMException("HierarchyRequestError",
                                      "No document element exists.");
    return;
  }
  if (!body->HasHTMLTagName(u"body") && !body->HasHTMLTagName(u"frameset")) {
    exception_state.ThrowDOMException(
        "HierarchyRequestError",
        base::StrCat({"The new body element is of type '",
                      base::UTF16ToUTF8(body->TagName()),
                      "'. It must be either a 'BODY' or 'FRAMESET' element."}));
    return;
  }
  HTMLElement* const old_body = Body();
  if (old_body == body) {
    return;
  }
  if (old_body) {
    root->ReplaceChild(body, old_body, exception_state);
  } else {
    root->AppendChild(body, exception_state);
  }
}

HTMLHeadElement* Document::Head() const {
  Element* const root = DocumentElement();
  if (!root || !root->HasHTMLTagName(u"html")) {
    return nullptr;
  }
  for (Node* child = root->FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<Element*>(child)->HasHTMLTagName(u"head")) {
      return static_cast<HTMLHeadElement*>(child);
    }
  }
  return nullptr;
}

Comment* Document::CreateComment(const std::u16string& data) {
  return Comment::Create(*this, data);
}

Event* Document::CreateEvent(const std::u16string& event_type,
                             bindings::ExceptionState& exception_state) {
  Event* const event = CreateEventOfInterfaceName(event_type);
  // Blink's check for crbug.com/392584: a TouchEvent only where touch events
  // are exposed.
  if (event &&
      (!base::EqualsCaseInsensitiveASCII(event_type, u"TouchEvent") ||
       bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
           ->features()
           .IsEnabled(bindings::RuntimeFeature::kTouchEventFeatureDetection))) {
    return event;
  }
  exception_state.ThrowDOMException(
      "NotSupportedError",
      base::StrCat({"The provided event type ('", base::UTF16ToUTF8(event_type),
                    "') is invalid."}));
  return nullptr;
}

ProcessingInstruction* Document::CreateProcessingInstruction(
    const std::u16string& target,
    const std::u16string& data,
    bindings::ExceptionState& exception_state) {
  if (!ProcessingInstruction::IsValidName(target)) {
    exception_state.ThrowDOMException(
        "InvalidCharacterError",
        base::StrCat({"The target provided ('", base::UTF16ToUTF8(target),
                      "') is not a valid name."}));
    return nullptr;
  }
  if (data.find(u"?>") != std::u16string::npos) {
    exception_state.ThrowDOMException(
        "InvalidCharacterError",
        base::StrCat({"The data provided ('", base::UTF16ToUTF8(data),
                      "') contains '?>'."}));
    return nullptr;
  }
  return ProcessingInstruction::Create(*this, target, data);
}

CDATASection* Document::CreateCDATASection(
    const std::u16string& data,
    bindings::ExceptionState& exception_state) {
  if (IsHTMLDocument()) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "This operation is not supported for HTML documents.");
    return nullptr;
  }
  if (data.find(u"]]>") != std::u16string::npos) {
    exception_state.ThrowDOMException(
        "InvalidCharacterError",
        "String cannot contain ']]>' since that is the end delimiter of a "
        "CData section.");
    return nullptr;
  }
  return CDATASection::Create(*this, data);
}

Text* Document::CreateTextNode(const std::u16string& data) {
  return Text::Create(*this, data);
}

Attr* Document::CreateAttribute(const std::u16string& local_name,
                                bindings::ExceptionState& exception_state) {
  if (!IsValidAttributeLocalName(local_name)) {
    exception_state.ThrowDOMException(
        "InvalidCharacterError",
        base::StrCat({"The localName provided ('",
                      base::UTF16ToUTF8(local_name),
                      "') contains an invalid character."}));
    return nullptr;
  }
  return Attr::Create(
      *this,
      QualifiedName{.local_name =
                        is_html_ ? base::ToLowerASCII(local_name) : local_name},
      std::u16string());
}

Attr* Document::CreateAttributeNS(
    const std::optional<std::u16string>& namespace_uri,
    const std::u16string& qualified_name,
    bindings::ExceptionState& exception_state) {
  const std::optional<QualifiedName> name = QualifiedName::Parse(
      namespace_uri, qualified_name, QualifiedName::ParsingMode::kAttribute,
      exception_state);
  if (!name) {
    return nullptr;
  }
  if (!name->HasValidNamespace()) {
    exception_state.ThrowDOMException(
        "NamespaceError",
        base::StrCat({"The namespace URI provided ('",
                      base::UTF16ToUTF8(namespace_uri.value_or(u"")),
                      "') is not valid for the qualified name provided ('",
                      base::UTF16ToUTF8(qualified_name), "')."}));
    return nullptr;
  }
  return Attr::Create(*this, *name, std::u16string());
}

DocumentFragment* Document::CreateDocumentFragment() {
  return DocumentFragment::Create(*this);
}

Element* Document::CreateElementNS(
    const std::optional<std::u16string>& namespace_uri,
    const std::u16string& qualified_name,
    bindings::ExceptionState& exception_state) {
  // Blink's CreateQualifiedName(), then CreateElement() with
  // CreateElementFlags::ByCreateElement().
  const std::optional<QualifiedName> name = QualifiedName::Parse(
      namespace_uri, qualified_name, QualifiedName::ParsingMode::kElement,
      exception_state);
  if (!name) {
    return nullptr;
  }
  if (!name->HasValidNamespace()) {
    exception_state.ThrowDOMException(
        "NamespaceError",
        base::StrCat({"The namespace URI provided ('",
                      base::UTF16ToUTF8(namespace_uri.value_or(u"")),
                      "') is not valid for the qualified name provided ('",
                      base::UTF16ToUTF8(qualified_name), "')."}));
    return nullptr;
  }
  if (name->namespace_uri == html_names::kXhtmlNamespace) {
    saw_elements_in_known_namespaces_ = true;
    return CreateHTMLElementForBinding(*this, *name, std::nullopt,
                                       CustomElementRegistry());
  }
  return CreateElement(name->namespace_uri, name->prefix, name->local_name);
}

Element* Document::CreateElementNS(
    const std::optional<std::u16string>& namespace_uri,
    const std::u16string& qualified_name,
    const bindings::DOMStringOrElementCreationOptions& options,
    bindings::ExceptionState& exception_state) {
  const std::optional<QualifiedName> name = QualifiedName::Parse(
      namespace_uri, qualified_name, QualifiedName::ParsingMode::kElement,
      exception_state);
  if (!name) {
    return nullptr;
  }
  if (!name->HasValidNamespace()) {
    exception_state.ThrowDOMException(
        "NamespaceError",
        base::StrCat({"The namespace URI provided ('",
                      base::UTF16ToUTF8(namespace_uri.value_or(u"")),
                      "') is not valid for the qualified name provided ('",
                      base::UTF16ToUTF8(qualified_name), "')."}));
    return nullptr;
  }
  // Blink flattens the options, then checks the whole name.
  const std::optional<CreateElementOptions> flattened =
      FlattenCreateElementOptions(*this, options, exception_state);
  if (!flattened) {
    return nullptr;
  }
  if (!IsValidElementLocalName(qualified_name)) {
    ThrowInvalidTagName(qualified_name, exception_state);
    return nullptr;
  }
  if (name->namespace_uri == html_names::kXhtmlNamespace) {
    saw_elements_in_known_namespaces_ = true;
    return CreateHTMLElementForBinding(*this, *name, flattened->is,
                                       flattened->registry);
  }
  Element* const element =
      CreateElement(name->namespace_uri, name->prefix, name->local_name,
                    std::nullopt, flattened->registry);
  if (flattened->is) {
    element->SetIsValue(*flattened->is);
  }
  return element;
}

Element* Document::CreateElementForBinding(
    const std::u16string& local_name,
    bindings::ExceptionState& exception_state) {
  if (!IsValidElementLocalName(local_name)) {
    ThrowInvalidTagName(local_name, exception_state);
    return nullptr;
  }
  if (is_html_) {
    return CreateHTMLElementForBinding(
        *this,
        {.local_name = base::ToLowerASCII(local_name),
         .namespace_uri = html_names::kXhtmlNamespace},
        std::nullopt, CustomElementRegistry());
  }
  // The DOM Standard's createElement(): an XHTML document's elements are of
  // the HTML namespace too, with their names as given.
  if (content_type_ == u"application/xhtml+xml") {
    return CreateHTMLElementForBinding(
        *this,
        {.local_name = local_name,
         .namespace_uri = html_names::kXhtmlNamespace},
        std::nullopt, CustomElementRegistry());
  }
  return CreateElement(std::nullopt, std::nullopt, local_name);
}

Element* Document::CreateElementForBinding(
    const std::u16string& local_name,
    const bindings::DOMStringOrElementCreationOptions& options,
    bindings::ExceptionState& exception_state) {
  if (!IsValidElementLocalName(local_name)) {
    ThrowInvalidTagName(local_name, exception_state);
    return nullptr;
  }
  const std::optional<CreateElementOptions> flattened =
      FlattenCreateElementOptions(*this, options, exception_state);
  if (!flattened) {
    return nullptr;
  }
  if (is_html_ || content_type_ == u"application/xhtml+xml") {
    return CreateHTMLElementForBinding(
        *this,
        {.local_name = is_html_ ? base::ToLowerASCII(local_name) : local_name,
         .namespace_uri = html_names::kXhtmlNamespace},
        flattened->is, flattened->registry);
  }
  Element* const element = CreateElement(std::nullopt, std::nullopt, local_name,
                                         std::nullopt, flattened->registry);
  if (flattened->is) {
    element->SetIsValue(*flattened->is);
  }
  return element;
}

Node* Document::ImportNode(Node* node,
                           const bindings::BooleanOrImportNodeOptions& options,
                           bindings::ExceptionState& exception_state) {
  // Blink's importNode(): a boolean says whether to copy the subtree, and
  // options say so unless they ask for the node alone, and may give the
  // registry that the copies of elements of none take, by default the
  // document's.
  bool deep = false;
  mitto::CustomElementRegistry* registry = nullptr;
  if (const bool* subtree = std::get_if<bool>(&options)) {
    deep = *subtree;
  } else {
    const auto& dictionary = std::get<bindings::ImportNodeOptions>(options);
    deep = !dictionary.self_only;
    if (dictionary.custom_element_registry) {
      registry = *dictionary.custom_element_registry;
      if (registry->IsGlobalRegistry() && registry != CustomElementRegistry()) {
        exception_state.ThrowDOMException(
            "NotSupportedError",
            "The registry provided is a global registry from another "
            "document.");
        return nullptr;
      }
    }
  }
  if (!registry) {
    registry = CustomElementRegistry();
  }
  if (node->IsDocumentNode()) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "The node provided is a document, which may not be imported.");
    return nullptr;
  }
  if (node->IsShadowRoot()) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "The node provided is a shadow root, which may not be imported.");
    return nullptr;
  }
  return node->Clone(*this, deep, registry);
}

Node* Document::AdoptNode(Node* node,
                          bindings::ExceptionState& exception_state) {
  // Blink's adoptNode().
  if (node->IsDocumentNode()) {
    exception_state.ThrowDOMException(
        "NotSupportedError", base::StrCat({"The node provided is of type '",
                                           base::UTF16ToUTF8(node->NodeName()),
                                           "', which may not be adopted."}));
    return nullptr;
  }
  if (node->IsShadowRoot()) {
    exception_state.ThrowDOMException(
        "HierarchyRequestError",
        "The node provided is a shadow root, which may not be adopted.");
    return nullptr;
  }
  if (node->GetNodeType() == kAttributeNode) {
    Attr* const attr = static_cast<Attr*>(node);
    if (Element* const owner = attr->OwnerElement()) {
      owner->RemoveAttributeNode(attr, exception_state);
    }
    // Blink's AdoptIfNeeded() moves it into this document's tree scope, also
    // from a shadow tree of this document.
    attr->MoveToDocumentScope();
  } else if (Node* const parent = node->ParentNode()) {
    parent->RemoveChild(node, exception_state);
    if (exception_state.HadException()) {
      return nullptr;
    }
  }
  custom_element::TreeScopeMove registries(*node, *this, /*new_tree=*/nullptr);
  node->SetTreeDocument(*this);
  registries.Finish();
  return node;
}

namespace {

// TreeScope::FindAnchorWithName(): the element of the ID, or else the first
// link of the name, matched exactly, and in quirks mode in any ASCII case if
// none matches exactly.
Element* FindAnchorWithName(const Document& document,
                            const std::u16string& name) {
  if (name.empty()) {
    return nullptr;
  }
  if (Element* const element = document.GetElementById(name)) {
    return element;
  }
  for (Node* node = document.FirstChild(); node;
       node = node->NextInTree(&document)) {
    if (!node->IsElementNode() ||
        !static_cast<Element*>(node)->HasHTMLTagName(u"a")) {
      continue;
    }
    auto* const anchor = static_cast<Element*>(node);
    const std::u16string* const anchor_name = anchor->FindAttribute(u"name");
    if (!anchor_name) {
      continue;
    }
    if (*anchor_name == name ||
        (document.InQuirksMode() &&
         base::EqualsCaseInsensitiveASCII(*anchor_name, name))) {
      return anchor;
    }
  }
  return nullptr;
}

// TreeScope::FindAnchor(): the indicated part of the document, for the
// fragment of its URL as it is and percent-decoded as UTF-8, or the document
// itself for "" and "top".
Node* FindAnchor(Document& document, std::string_view fragment) {
  if (Element* const element =
          FindAnchorWithName(document, base::UTF8ToUTF16(fragment))) {
    return element;
  }
  url::RawCanonOutputW<1024> decoded;
  url::DecodeUrlEscapeSequences(fragment, url::DecodeUrlMode::kUtf8, &decoded);
  const std::u16string name(decoded.view());
  if (Element* const element = FindAnchorWithName(document, name)) {
    return element;
  }
  if (fragment.empty() || base::EqualsCaseInsensitiveASCII(name, u"top")) {
    return &document;
  }
  return nullptr;
}

// DisplayLockUtilities::RevealAutoExpandableAncestors(), the HTML Standard's
// ancestor revealing algorithm. From the indicated node up, an ancestor whose
// hidden attribute is "until-found" gets a bubbling beforematch event and
// then loses the attribute, and a closed details element opens if the way up
// goes through its contents, innermost first. It stops at the first ancestor
// that is no longer connected, or that a listener has already revealed or
// changed. It goes up the node tree where Blink goes up the flat tree, and a
// details element's contents are the children that Blink's
// ManuallyAssignSlots() puts in its content slot: all but its first summary.
void RevealAutoExpandableAncestors(Node& target) {
  enum class AncestorType {
    kDetails,
    kHiddenUntilFound,
  };
  std::vector<std::pair<cppgc::Persistent<Element>, AncestorType>>
      ancestors_to_reveal;
  for (Node* ancestor = &target; ancestor; ancestor = ancestor->ParentNode()) {
    if (ancestor->IsElementNode()) {
      auto* const element = static_cast<Element*>(ancestor);
      const std::u16string* const hidden = element->FindAttribute(u"hidden");
      if (element->IsHTMLElement() && hidden &&
          base::EqualsCaseInsensitiveASCII(*hidden, u"until-found")) {
        ancestors_to_reveal.emplace_back(element,
                                         AncestorType::kHiddenUntilFound);
      }
    }
    Node* const parent = ancestor->ParentNode();
    if (!parent || !parent->IsElementNode() ||
        !static_cast<Element*>(parent)->HasHTMLTagName(u"details")) {
      continue;
    }
    auto* const details = static_cast<HTMLDetailsElement*>(parent);
    const bool in_content_slot =
        (ancestor->IsElementNode() || ancestor->IsTextNode()) &&
        ancestor != details->MainSummary();
    if (!details->IsOpen() && in_content_slot) {
      ancestors_to_reveal.emplace_back(details, AncestorType::kDetails);
    }
  }
  for (const auto& [element, type] : ancestors_to_reveal) {
    if (!element->IsConnected()) {
      return;
    }
    if (type == AncestorType::kHiddenUntilFound) {
      const std::u16string* hidden = element->FindAttribute(u"hidden");
      if (!hidden ||
          !base::EqualsCaseInsensitiveASCII(*hidden, u"until-found")) {
        return;
      }
      bindings::EventInit init;
      init.bubbles = true;
      Event* const event = Event::Create(u"beforematch", init);
      event->SetTrusted(true);
      element->DispatchEvent(event);
      hidden = element->FindAttribute(u"hidden");
      if (!element->IsConnected() || !hidden ||
          !base::EqualsCaseInsensitiveASCII(*hidden, u"until-found")) {
        return;
      }
      element->RemoveAttribute(u"hidden");
    } else {
      auto* const details = static_cast<HTMLDetailsElement*>(element.Get());
      if (details->IsOpen()) {
        return;
      }
      details->SetAttributeWithoutValidation(u"open", std::u16string());
    }
  }
}

}  // namespace

StyleSheetList* Document::StyleSheets() {
  if (!style_sheets_) {
    style_sheets_ = bindings::MakeGarbageCollected<StyleSheetList>(*this);
  }
  return style_sheets_.Get();
}

FontFaceSet* Document::Fonts() {
  if (!fonts_) {
    fonts_ = bindings::MakeGarbageCollected<FontFaceSet>(this);
  }
  return fonts_.Get();
}

ScopedStyleResolver& Document::EnsureScopedStyleResolver() {
  if (!scoped_style_resolver_) {
    scoped_style_resolver_ =
        bindings::MakeGarbageCollected<ScopedStyleResolver>(*this,
                                                            *StyleSheets());
  }
  return *scoped_style_resolver_;
}

StyleEngine& Document::EnsureStyleEngine(const PageStart& start,
                                         const MediaValues& media) {
  if (!style_engine_) {
    style_engine_ =
        bindings::MakeGarbageCollected<StyleEngine>(*this, start, media);
  }
  return *style_engine_;
}

DocumentAnimations& Document::GetDocumentAnimations() {
  if (!document_animations_) {
    document_animations_ =
        bindings::MakeGarbageCollected<DocumentAnimations>(*this);
  }
  return *document_animations_;
}

DocumentTimeline* Document::Timeline() {
  return &GetDocumentAnimations().Timeline();
}

HeapValueVector<cppgc::Member<Animation>> Document::GetAnimations() {
  return GetDocumentAnimations().GetAnimations(*this);
}

void Document::UpdateStyleAndLayoutTree() {
  if (IsCurrentDocumentOfItsWindow()) {
    UpdateStyleOfFrameOwner();
  }
  UpdateLayoutTreeAndImages(LayoutTreeUpdate::kForAllElements);
}

void Document::ScheduleShadowTreeUpdate(Element& element, bool& is_scheduled) {
  DCHECK_EQ(&element.GetDocument(), this);
  if (is_scheduled || !element.IsConnected() || !DefaultView()) {
    return;
  }
  is_scheduled = true;
  elements_with_outdated_shadow_trees_.PushBackInPlaceOfGone(&element);
}

bool Document::UpdateScheduledShadowTrees() {
  if (elements_with_outdated_shadow_trees_.empty()) {
    return false;
  }
  // Blink changed the trees when what they go by changed, so an XPathResult
  // that a script has got since is still good.
  const base::AutoReset<uint64_t> version(&dom_tree_version_,
                                          dom_tree_version_);
  // The tree of a select that is a list box now asks for those of its options.
  while (!elements_with_outdated_shadow_trees_.empty()) {
    const HeapValueVector<cppgc::Member<Element>> elements =
        elements_with_outdated_shadow_trees_.ToVector();
    elements_with_outdated_shadow_trees_.clear();
    for (Element* const element : elements) {
      // One that has moved waits in the other document too.
      if (element && &element->GetDocument() == this) {
        element->UpdateUserAgentShadowTree();
      }
    }
  }
  return true;
}

void Document::UpdateLayoutTreeAndImages(LayoutTreeUpdate update) {
  if (!IsCurrentDocumentOfItsWindow() || IsInFrameWithoutBox()) {
    // Shutdown() drops them once the window has another document, which shows
    // only here, as does the loss of the box around them.
    if (box_tree_) {
      const bool is_hidden =
          IsCurrentDocumentOfItsWindow() && IsInHiddenFrame();
      if (frame_scrolling_ && IsCurrentDocumentOfItsWindow()) {
        frame_scrolling_->WillHideViewport(box_tree_->View(), is_hidden);
      }
      box_tree_->Detach(is_hidden ? DetachKind::kHidden
                                  : DetachKind::kForNewPlace);
      box_tree_ = nullptr;
    }
    // A frame without a box still answers its media queries, and makes the
    // copies of its <use> elements.
    if (IsCurrentDocumentOfItsWindow()) {
      EvaluateMediaQueryListIfNeeded();
      SVGUseElement::UpdateShadowTrees(*this);
    }
    return;
  }
  UpdateAnimationTimingIfNeeded();
  HTMLInputElement::CreateScheduledShadowTrees(*this);
  UpdateScheduledShadowTrees();
  EvaluateMediaQueryListIfNeeded();
  SVGUseElement::UpdateShadowTrees(*this);
  if (!box_tree_) {
    box_tree_ = bindings::MakeGarbageCollected<BoxTree>(
        *this, EnsureStyleEngineOfWindow());
    has_had_layout_view_ = true;
  }
  if (style_image_names_) {
    style_image_names_->ForgetNewNames();
  }
  has_new_font_sources_ = false;
  bool goes_by_layout;
  do {
    // This ends before the images load, as one that fails updates all again,
    // which may end an animation that has just begun.
    PostStyleUpdateScope animation_update(*style_engine_);
    bool did_update = box_tree_->Update();
    did_update |= OpenHiddenContent();
    goes_by_layout =
        (style_engine_->StyleAffectedByLayout() &&
         (update != LayoutTreeUpdate::kForOneElement || MayAnimateStyles() ||
          box_tree_->HasImagesThatWait())) ||
        (style_engine_->AsksForScrollState() && HasStateOfLastFrame());
    if (goes_by_layout) {
      // UpdateStyleAndLayout(), which Blink calls here. The viewport may have
      // another size after its first step.
      if (update != LayoutTreeUpdate::kAfterDocumentsAround &&
          LayOutDocumentsAround()) {
        did_update |= box_tree_->Update();
        did_update |= OpenHiddenContent();
      }
      LayOutBoxTreeAndHiddenContent();
      did_first_layout_ = true;
    }
    animation_update.Apply();
    if (did_update) {
      rendering_had_begun_for_last_style_update_ =
          !window_->LifecycleUpdatesDeferred();
    }
    // What has left the top layer has another style, and an option that has got
    // a box needs its tree.
  } while (RemoveFinishedTopLayerElements() || UpdateScheduledShadowTrees());
  box_tree_->LoadImages();
  if (box_tree_->HasFailedImage()) {
    // One failed at once, as that of a data: URL can, which Blink knows before
    // it makes the box. This ends, as no image that failed gets another box.
    UpdateLayoutTreeAndImages(update);
    return;
  }
  if (goes_by_layout) {
    ClearFocusedElementIfNeeded();
    DidLayout();
    if (update != LayoutTreeUpdate::kAfterDocumentsAround) {
      CatchUpWithLastFrame();
    }
  }
  if (fonts_ && LoadEventFinished()) {
    fonts_->DidLayout();
  }
}

bool Document::LayOutDocumentsAround() {
  const Frame* const frame = window_->GetFrame();
  HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
  // The layout of an element that its document sizes comes back here itself.
  if (!owner || SizesElementOfFrame()) {
    return false;
  }
  UpdateDocumentOf(*owner);
  return true;
}

void Document::UpdateDocumentOf(HTMLFrameOwnerElement& owner) {
  // DisplayLockUtilities' GetFrameOwnerNode() finds none that has never had a
  // box, so a frame that was always hidden has no size for a read in it.
  if ((forced_node_ || forced_range_) &&
      (owner.GetLayoutObject() || owner.BoxState().is_box_hidden)) {
    owner.GetDocument().UpdateStyleAndLayoutForNode(owner);
  } else {
    owner.GetDocument().UpdateStyleAndLayout();
  }
}

bool Document::OpenHiddenContent() {
  bool did_open = box_tree_->OpenKeptHiddenContent();
  if (!box_tree_->HasHiddenContent()) {
    return false;
  }
  if (forced_node_) {
    did_open |= box_tree_->OpenHiddenContentAround(
        *forced_node_, forced_node_includes_self_, /*only_auto=*/false,
        BoxTree::ForcedPhase::kLayout);
  }
  if (forced_range_) {
    // What hides its content opens if the range has it, and not only what is in
    // there.
    const Node* const past_last = forced_range_->PastLastNode();
    for (const Node* node = forced_range_->FirstNode();
         node && node != past_last; node = NodeTraversal::Next(*node)) {
      did_open |= box_tree_->OpenHiddenContentAround(
          *node, /*includes_self=*/true, /*only_auto=*/false,
          BoxTree::ForcedPhase::kLayout);
    }
  }
  if (did_open) {
    box_tree_->RebuildOpenHiddenContent();
  }
  return did_open;
}

void Document::LayOutBoxTreeAndHiddenContent() {
  LayOutBoxTree();
  while (OpenHiddenContent()) {
    // Only the layout gave what hides it its style, in a container whose size
    // counts. The next one may find another such container in there, but none
    // outside, as what hides its content contains the size of it.
    LayOutBoxTree();
  }
}

void Document::UpdateSVGDocumentsInFrames() {
  if (updates_svg_documents_in_frames_) {
    // The first style engine of one asks for the style of its element here.
    return;
  }
  const base::AutoReset<bool> updates_svg_documents(
      &updates_svg_documents_in_frames_, true);
  const Frame* const frame = window_ ? window_->GetFrame() : nullptr;
  for (size_t i = 0; frame && i < frame->ChildCount(); ++i) {
    HTMLFrameOwnerElement* const owner = frame->ChildAt(i)->Owner();
    Window* const window = frame->ChildAt(i)->DomWindow();
    if (owner && DynamicTo<LayoutEmbeddedObject>(owner->GetLayoutObject()) &&
        window && window->HasDocument() &&
        !window->IsTakingInitialLayoutSize() &&
        window->GetDocument().IsSVGDocument()) {
      if (!window->HasLayoutSize()) {
        // Chrome has laid out the box before the document came, whose size may
        // go by its viewport.
        did_lay_out_ |=
            box_tree_->Layout(style_engine_->InitialContainingBlockSize());
        if (const std::optional<gfx::Size> size = owner->LaidOutFrameSize()) {
          window->SetProvisionalLayoutSize(*size);
        }
      }
      // UpdateStyleAndLayoutTree(), as the style of `owner` is up to date.
      window->GetDocument().UpdateLayoutTreeAndImages(
          LayoutTreeUpdate::kAfterDocumentsAround);
    }
  }
}

void Document::LayOutBoxTree() {
  box_tree_->ShutHiddenContentWithoutLayout();
  UpdateSVGDocumentsInFrames();
  const bool did_lay_out =
      box_tree_->Layout(style_engine_->InitialContainingBlockSize());
  did_lay_out_ |= did_lay_out;
  last_layout_ = AnimationClock::CurrentMoment();
  // A scroll before this layout has asked for a frame. One after it belongs to
  // the layout, as that to a snap area does.
  has_laid_out_since_catch_up_ |= did_lay_out &&
                                  !is_updating_layout_in_frame_ &&
                                  !has_scrolled_since_snapshots_;
}

bool Document::HasStateOfLastFrame() const {
  return !is_updating_layout_in_frame_ && !is_catching_up_ &&
         window_->HadFrameSinceStyleChange();
}

void Document::CatchUpWithLastFrame() {
  if (!box_tree_ || is_updating_layout_in_frame_ || is_catching_up_) {
    return;
  }
  const bool awaits_snapshots =
      std::exchange(has_laid_out_since_catch_up_, false) &&
      !post_layout_snapshot_clients_.empty();
  if (!awaits_snapshots && !box_tree_->HasNewScrollOffsets() &&
      !layout_reasons_.Has(LayoutReason::kPositionFallbacks)) {
    return;
  }
  if (!HasStateOfLastFrame()) {
    if (awaits_snapshots) {
      RequestLayoutInFrame(LayoutReason::kPostLayoutSnapshots);
    }
    if (box_tree_->HasNewScrollOffsets()) {
      RequestLayoutInFrame(LayoutReason::kPositionFallbacks);
    }
    return;
  }
  // Chrome has laid out the same at the last frame, as nothing has changed
  // since then. So the snapshots of that frame, the scroll offsets that it used
  // and what fitted there count by now. As there, the snapshots are taken once,
  // whatever the styles and the layout after them come to.
  const base::AutoReset<bool> is_catching_up(&is_catching_up_, true);
  if (awaits_snapshots) {
    if (UpdatePostLayoutSnapshots()) {
      UpdateStyleAndLayout();
    }
    RequestLayoutAtNextChange(LayoutReason::kPostLayoutSnapshots);
    RequestNextPostLayoutSnapshots();
  }
  if (box_tree_->HasNewScrollOffsets() ||
      layout_reasons_.Has(LayoutReason::kPositionFallbacks)) {
    while (box_tree_->UpdateLastSuccessfulFallbacks()) {
      UpdateStyleAndLayout();
    }
  }
  // What came with that waits for the next frame.
  has_laid_out_since_catch_up_ = false;
}

void Document::UpdateStyleAndLayoutForNode(const Node& node,
                                           bool includes_self) {
  if (!node.IsConnected()) {
    return;
  }
  const Node* const outer_node = forced_node_.Get();
  const base::AutoReset<bool> includes(&forced_node_includes_self_,
                                       includes_self);
  forced_node_ = &node;
  UpdateStyleAndLayout();
  forced_node_ = outer_node;
}

void Document::UpdateStyleAndLayoutTreeForNode(const Node& node,
                                               bool only_auto) {
  if (!node.IsConnected()) {
    return;
  }
  UpdateStyleAndLayoutTree();
  if (!box_tree_ || !box_tree_->HasHiddenContent()) {
    return;
  }
  // Only now, as a layout in there may have been for the styles.
  PostStyleUpdateScope animation_update(*style_engine_);
  // The images of what opens load too.
  box_tree_->Update();
  if (box_tree_->OpenHiddenContentAround(
          node, /*includes_self=*/false, only_auto,
          BoxTree::ForcedPhase::kStyleAndLayoutTree)) {
    box_tree_->RebuildOpenHiddenContent();
  }
  animation_update.Apply();
  box_tree_->LoadImages();
}

void Document::UpdateStyleAndLayoutForRange(const Range& range) {
  const Range* const outer_range = forced_range_.Get();
  forced_range_ = &range;
  UpdateStyleAndLayout();
  forced_range_ = outer_range;
}

void Document::UpdateStyleAndLayout() {
  // The box of the element of the document's frame decides its viewport.
  if (const Frame* const frame = window_ ? window_->GetFrame() : nullptr;
      frame && frame->Owner() && IsCurrentDocumentOfItsWindow()) {
    UpdateDocumentOf(*frame->Owner());
  }
  // UpdateStyleAndLayoutTree(), whose style for that element is there.
  UpdateLayoutTreeAndImages(LayoutTreeUpdate::kAfterDocumentsAround);
  if (box_tree_) {
    PostStyleUpdateScope animation_update(*style_engine_);
    LayOutBoxTreeAndHiddenContent();
    animation_update.Apply();
  }
  // In a frame without a box, Blink lays out the view alone.
  did_first_layout_ |= IsCurrentDocumentOfItsWindow();
  // LocalFrameView::UpdateStyleAndLayout(): once the layout is done, a
  // focused element that can't have the focus any more loses it.
  ClearFocusedElementIfNeeded();
  DidLayout();
  CatchUpWithLastFrame();
  if (should_update_selection_after_layout_) {
    // UpdateSelectionAfterLayout().
    should_update_selection_after_layout_ = false;
    Element* const element = FocusedElement();
    if (element && element->IsFocusable()) {
      element->UpdateSelectionOnFocus(SelectionBehaviorOnFocus::kRestore,
                                      bindings::FocusOptions());
    }
  }
}

void Document::UpdateStyleAndLayoutInAnyFrame() {
  UpdateStyleAndLayout();
  if (IsInHiddenFrame()) {
    // Nothing in the document is around it, so this opens only what is around
    // its frame.
    UpdateStyleAndLayoutForNode(*this);
  }
}

void Document::LayoutZoomFactorChanged() {
  if (style_engine_) {
    style_engine_->SetInitialZoom(window_->LayoutZoomFactor());
  }
  LayoutViewportWasResized(window_->HasLayoutSize()
                               ? ViewportChange::kSize
                               : ViewportChange::kLateFirstSize);
}

void Document::LayoutViewportWasResized(ViewportChange change) {
  // Before the new size makes every style here wait, which in Blink only those
  // that go by it do.
  const bool do_styles_wait =
      style_engine_ && style_engine_->AwaitsUpdateAfterResize();
  if (style_engine_) {
    style_engine_->SetViewportSize(window_->ViewportSize());
  }
  if (change == ViewportChange::kLateFirstSize) {
    if (media_query_matcher_) {
      // In Chrome the lists had these answers before.
      media_query_matcher_->UpdateAnswers();
    }
    return;
  }
  if (do_styles_wait) {
    MediaQueryAffectingValueChanged();
  } else if (media_query_matcher_) {
    media_query_matcher_->MediaFeaturesChanged();
  }
  if (media_query_matcher_) {
    media_query_matcher_->ViewportChanged();
  }
  // `load_event_progress_` starts as completed, so it does not say whether the
  // document has loaded. Chrome's first frame lays the document out, after it
  // has given the viewport its first size.
  if (did_first_layout_ ||
      (change == ViewportChange::kSize && window_->HasHadTimeForFrame()) ||
      load_event_progress_ == LoadEventProgress::kLoadEventInProgress ||
      readiness_ == Readiness::kComplete) {
    window_->EnqueueResizeEvents();
  }
}

void Document::DidLayout() {
  const bool did_lay_out = std::exchange(did_lay_out_, false);
  if (did_lay_out && fetcher_) {
    fetcher_->UpdateImagePriorities();
  }
  // LocalFrameView::UpdateGeometriesIfNeeded().
  const Frame* const frame = window_ ? window_->GetFrame() : nullptr;
  for (size_t i = 0; frame && i < frame->ChildCount(); ++i) {
    if (HTMLFrameOwnerElement* const owner = frame->ChildAt(i)->Owner()) {
      owner->UpdateFrameGeometry();
    }
  }
  if (frame_scrolling_) {
    frame_scrolling_->DidLayout();
  }
  if (navigation_scroll_) {
    navigation_scroll_->ApplyScrollRestorationLogic();
  }
  if (did_lay_out && display_lock_document_state_) {
    display_lock_document_state_->DidLayout();
  }
  if (frame_scrolling_) {
    frame_scrolling_->RestoreStashedScrollOffsets();
    frame_scrolling_->PerformScrollAnchoringAdjustments();
    frame_scrolling_->UpdateSnapContainers();
  }
  style_change_count_of_layout_ = StyleChangeCount();
}

bool Document::HasLayoutOfLastFrame() const {
  // The boxes of nodes that have left the document are gone already.
  return box_tree_ && !box_tree_->View().NeedsLayout() &&
         style_change_count_of_layout_ && window_ &&
         style_change_count_of_layout_ == window_->StyleChangeCountAfterFrame();
}

namespace {

// CSSStyleSheet::InlineParserContext(): the referrer of a document's own CSS,
// which is that of the document at each fetch.
scoped_refptr<const CssReferrer> InlineStyleReferrer() {
  return base::MakeRefCounted<CssReferrer>(kClientReferrer,
                                           FetchReferrerPolicy::kDefault);
}

}  // namespace

bool Document::FlatTreeChangedInTask() const {
  return task_of_flat_tree_change_ == AnimationClock::CurrentTask();
}

void Document::IncFlatTreeVersion() {
  ++flat_tree_version_;
  task_of_flat_tree_change_ = AnimationClock::CurrentTask();
  RunStyleChangeCallbacks();
}

void Document::RequestLayoutInFrame(LayoutReason reason) {
  // Nothing in Blink asks for a frame for these two.
  const bool goes_by_changes = reason == LayoutReason::kPaintTiming ||
                               reason == LayoutReason::kLayoutShift;
  RequestLayout(reason, goes_by_changes ? LayoutRequest::kForChange
                                        : LayoutRequest::kInFrame);
}

void Document::RequestLayoutForObserver(LayoutReason reason) {
  if (window_ && WaitsForLayoutInFrame(reason)) {
    window_->RequestLayoutInFrame(base::DoNothing());
  } else {
    RequestLayoutInFrame(reason);
  }
}

void Document::RequestLayout(LayoutReason reason, LayoutRequest request) {
  // The window of a document that is still being made has no frames yet, and
  // drops what is asked for.
  if (!window_ || !window_->GetAnimationFrames() ||
      layout_reasons_.Has(reason)) {
    return;
  }
  base::OnceClosure update = base::DoNothing();
  if (layout_reasons_.empty()) {
    update = base::BindOnce(
        [](const cppgc::WeakPersistent<Document>& document) {
          if (document) {
            document->UpdateLayoutInFrame();
          }
        },
        cppgc::WeakPersistent<Document>(this));
  }
  layout_reasons_.Put(reason);
  // Also if there is one for another reason, which may have asked for no frame.
  if (request == LayoutRequest::kForChange) {
    window_->RequestLayoutForChange(std::move(update));
  } else {
    window_->RequestLayoutInFrame(std::move(update));
  }
}

void Document::DelayLoadUntilUseShadowTrees() {
  if (!std::exchange(delays_load_until_use_shadow_trees_, true)) {
    IncrementLoadEventDelayCount();
  }
  RequestLayoutInFrame(LayoutReason::kUseShadowTrees);
}

void Document::DidUpdateUseShadowTrees() {
  if (std::exchange(delays_load_until_use_shadow_trees_, false)) {
    DecrementLoadEventDelayCount();
  }
}

void Document::RequestLayoutAtNextChange(LayoutReason reason) {
  if (!window_ || layout_reasons_at_next_change_.Has(reason)) {
    return;
  }
  const bool is_requested = !layout_reasons_at_next_change_.empty();
  layout_reasons_at_next_change_.Put(reason);
  if (!is_requested) {
    RunAtNextStyleChange(base::BindOnce(
        [](const cppgc::WeakPersistent<Document>& document) {
          if (!document) {
            return;
          }
          for (const LayoutReason reason :
               std::exchange(document->layout_reasons_at_next_change_, {})) {
            document->RequestLayout(reason, LayoutRequest::kForChange);
          }
        },
        cppgc::WeakPersistent<Document>(this)));
  }
}

namespace {

enum class FramesIn { kDocument, kDocumentAndFrames };

// Whether something in a frame of the document in `window` listens for `resize`
// or goes by the viewport as an image does that picks its source by it.
// Of the frames in that one too, and there a document counts as well whose
// transitions a new size may start.
bool HasFrameThatAwaitsResize(const Window& window, FramesIn which) {
  const Frame* const frame = window.GetFrame();
  for (size_t i = 0; frame && i < frame->ChildCount(); ++i) {
    const Window* const child = frame->ChildAt(i)->DomWindow();
    const Document* const document =
        child && child->HasDocument() ? &child->GetDocument() : nullptr;
    const FrameScrolling* const scrolling =
        document ? document->ExistingFrameScrolling() : nullptr;
    const MediaQueryMatcher* const matcher =
        document ? document->GetMediaQueryMatcher() : nullptr;
    if ((scrolling && scrolling->AwaitsResize()) ||
        (matcher && matcher->HasListenerOfViewport()) ||
        (child && which == FramesIn::kDocumentAndFrames &&
         ((document && document->MayAnimateStyles()) ||
          HasFrameThatAwaitsResize(*child, which)))) {
      return true;
    }
  }
  return false;
}

}  // namespace

void Document::DidAnimateStyle() {
  RequestLayoutForReasonsOfPlaces();
  // A frame may have another size by it.
  RequestLooksInFrames(
      {LayoutReason::kPaintTiming, LayoutReason::kLayoutShift});
  if (window_ && !layout_reasons_.Has(LayoutReason::kSizesOfFrames) &&
      HasFrameThatAwaitsResize(*window_, FramesIn::kDocumentAndFrames)) {
    RequestLayoutInFrame(LayoutReason::kSizesOfFrames);
  }
}

void Document::UpdateLayoutInFrame() {
  const base::AutoReset<bool> is_updating_layout_in_frame(
      &is_updating_layout_in_frame_, true);
  const LayoutReasons reasons = std::exchange(layout_reasons_, {});
  if (reasons == LayoutReasons{LayoutReason::kMediaQueriesOfFrames}) {
    // They go by the styles of a few elements, and every style of a large page
    // is much to ask for that.
    EvaluateMediaQueryListIfNeeded();
    MediaQueryMatcher::UpdateStylesOfFramesIn(*this);
  } else if (reasons != LayoutReasons{LayoutReason::kLoadingImages} ||
             NeedsLayoutFor(LayoutReason::kLoadingImages)) {
    // Many a page only counts its visits with an image that nothing shows, or
    // comes over HTTP/1.1.
    //
    // Chrome has laid out the documents around by now. Here they may have
    // updated their styles alone in this frame, which has given this one
    // another zoom, but not the size that goes with it.
    if (const Frame* const frame = window_ ? window_->GetFrame() : nullptr;
        frame && frame->Owner() && IsCurrentDocumentOfItsWindow()) {
      frame->Owner()->GetDocument().UpdateStyleAndLayout();
    }
    UpdateStyleAndLayoutTree();
  }
  if (!post_layout_snapshot_clients_.empty() ||
      std::ranges::any_of(reasons, [this](LayoutReason reason) {
        return NeedsLayoutFor(reason);
      })) {
    // It begins with the documents around again, as the styles may have given
    // this one another size: an `object` goes by the width of its SVG document,
    // which can be in `em`.
    UpdateStyleAndLayout();
  }
  if (names_scroll_state_ || !post_layout_snapshot_clients_.empty()) {
    updates_post_layout_snapshots_ = true;
    // As Chrome lays out each frame, one after a change sees it.
    RequestLayoutAtNextChange(LayoutReason::kPostLayoutSnapshots);
  }
  if (reasons.Has(LayoutReason::kFontFaces)) {
    if (style_engine_) {
      style_engine_->GetFontFaceCache().DidPaint();
    }
    RequestLayoutAtNextChange(LayoutReason::kFontFaces);
  }
  if (reasons.Has(LayoutReason::kPluginElements)) {
    GetPluginUpdates().UpdateLayout();
  }
  if (reasons.Has(LayoutReason::kStyleImages)) {
    RequestLayoutAtNextChange(LayoutReason::kStyleImages);
  }
  if (reasons.Has(LayoutReason::kAnimations)) {
    RequestLayoutAtNextChange(LayoutReason::kAnimations);
  }
  if (reasons.Has(LayoutReason::kLoadingImages) && fetcher_ &&
      fetcher_->DidUpdateImagesInFrame()) {
    RequestLayoutAtNextChange(LayoutReason::kLoadingImages);
  }
  if (reasons.Has(LayoutReason::kFocusedElement)) {
    // Each of Blink's frames lays out, after which the focused element is
    // checked, here after each change while an element has the focus.
    ClearFocusedElementIfNeeded();
    if (focused_element_) {
      RequestLayoutAtNextChange(LayoutReason::kFocusedElement);
    }
  }
  if (reasons.Has(LayoutReason::kPositionFallbacks) ||
      layout_reasons_.Has(LayoutReason::kPositionFallbacks) ||
      (box_tree_ && box_tree_->HasNewScrollOffsets())) {
    updates_position_fallbacks_ = true;
  }
  if (reasons.Has(LayoutReason::kIntersectionObservers)) {
    needs_intersection_update_ = true;
    if (IntersectionObserverController::IsTrackingInFramesOf(*this)) {
      RequestLayoutAtNextChange(LayoutReason::kIntersectionObservers);
    }
  }
  if (reasons.Has(LayoutReason::kDisplayLocks)) {
    RequestLayoutAtNextChange(LayoutReason::kDisplayLocks);
  }
  // A frame around this one, or a scroll, moves an element too, for which the
  // second is there.
  needs_display_lock_update_ |=
      reasons.Has(LayoutReason::kDisplayLocks) ||
      reasons.Has(LayoutReason::kIntersectionObservers);
  if (reasons.Has(LayoutReason::kPaintTiming)) {
    paint_timing_->DidUpdateLayoutInFrame();
  }
  if (reasons.Has(LayoutReason::kLayoutShift)) {
    layout_shift_tracker_->DidUpdateLayoutInFrame();
  }
  if (reasons.Has(LayoutReason::kMediaQueriesOfFrames) &&
      MediaQueryMatcher::IsListenedToInFramesOf(*this)) {
    RequestLayoutAtNextChange(LayoutReason::kMediaQueriesOfFrames);
  }
  if (reasons.Has(LayoutReason::kScrollSnapping)) {
    RequestLayoutAtNextChange(LayoutReason::kScrollSnapping);
  }
  if (reasons.Has(LayoutReason::kScrollOffsets) ||
      reasons.Has(LayoutReason::kResize)) {
    EnsureFrameScrolling().RequestLayouts();
  }
  if (reasons.Has(LayoutReason::kSizesOfFrames) && window_ &&
      HasFrameThatAwaitsResize(*window_, FramesIn::kDocument)) {
    RequestLayoutAtNextChange(LayoutReason::kSizesOfFrames);
  }
  if (reasons.Has(LayoutReason::kNavigationScroll) &&
      NeedsLayoutFor(LayoutReason::kNavigationScroll)) {
    // Each of Blink's layouts looks again.
    RequestLayoutAtNextChange(LayoutReason::kNavigationScroll);
  }
  if (frame_scrolling_) {
    // What it asked of the end of a frame would come one frame late, as this is
    // that end.
    frame_scrolling_->ProcessDeferredScrollEvents();
  }
}

bool Document::UpdatePositionFallbacksInFrame() {
  if (!std::exchange(updates_position_fallbacks_, false) || !box_tree_) {
    return false;
  }
  if (box_tree_->UpdateLastSuccessfulFallbacks()) {
    RequestLayoutInFrame(LayoutReason::kPositionFallbacks);
    return true;
  }
  // As Chrome lays out each frame, one after a change sees what fits then, also
  // if no script reads the layout.
  if (box_tree_->HasPositionTryFallbacks()) {
    RequestLayoutAtNextChange(LayoutReason::kPositionFallbacks);
  }
  return false;
}

// Upstream: third_party/blink/renderer/core/frame/local_frame.cc
void Document::AddPostLayoutSnapshotClient(PostLayoutSnapshotClient& client) {
  post_layout_snapshot_clients_.PushBackInPlaceOfGone(&client);
  may_have_other_snapshots_ = true;
}

void Document::RemovePostLayoutSnapshotClient(
    const PostLayoutSnapshotClient& client) {
  post_layout_snapshot_clients_.EraseIf(
      [&client](const PostLayoutSnapshotClient* each) {
        return !each || each == &client;
      });
}

bool Document::UpdatePostLayoutSnapshots() {
  has_scrolled_since_snapshots_ = false;
  bool is_invalidated = false;
  // Those that are there now, as one may make the boxes of another go.
  for (const cppgc::Member<PostLayoutSnapshotClient>& client :
       post_layout_snapshot_clients_.ToVector()) {
    is_invalidated |= client && client->UpdateSnapshot();
  }
  may_have_other_snapshots_ = is_invalidated || is_catching_up_;
  if (is_invalidated && box_tree_) {
    box_tree_->KeepHiddenContentOpen();
  }
  return is_invalidated;
}

bool Document::LeavesSnapshotToNextFrame(Element& element) {
  if (!is_catching_up_ || (!element.BoxState().is_hidden_content_open &&
                           !WasHiddenByAncestor(element, kPseudoIdNone))) {
    return false;
  }
  RequestLayoutInFrame(LayoutReason::kPostLayoutSnapshots);
  return true;
}

bool Document::UpdatePostLayoutSnapshotsInFrame() {
  if (!updates_post_layout_snapshots_ && may_have_other_snapshots_ &&
      !post_layout_snapshot_clients_.empty()) {
    const base::AutoReset<bool> is_updating_layout_in_frame(
        &is_updating_layout_in_frame_, true);
    UpdateStyleAndLayout();
    updates_post_layout_snapshots_ = true;
    RequestLayoutAtNextChange(LayoutReason::kPostLayoutSnapshots);
  }
  if (!updates_post_layout_snapshots_ || !UpdatePostLayoutSnapshots()) {
    return false;
  }
  RequestLayoutInFrame(LayoutReason::kPostLayoutSnapshots);
  return true;
}

void Document::ScheduleNextPostLayoutSnapshots() {
  if (std::exchange(updates_post_layout_snapshots_, false)) {
    RequestNextPostLayoutSnapshots();
  }
}

void Document::RequestNextPostLayoutSnapshots() {
  for (size_t i = 0; i < post_layout_snapshot_clients_.size(); ++i) {
    const PostLayoutSnapshotClient* const client =
        post_layout_snapshot_clients_[i];
    if (client && client->ShouldScheduleNextService()) {
      RequestLayoutInFrame(LayoutReason::kPostLayoutSnapshots);
      return;
    }
  }
}

void Document::DidScroll() {
  if (!post_layout_snapshot_clients_.empty()) {
    has_scrolled_since_snapshots_ = true;
    if (!is_updating_layout_in_frame_) {
      RequestLayoutInFrame(LayoutReason::kPostLayoutSnapshots);
    }
  }
  RequestLayoutForReasonsOfPlaces();
  // What a frame in the document would paint goes by where the frame is.
  RequestLooksInFrames({LayoutReason::kPaintTiming});
}

void Document::RequestLayoutForReasonsOfPlaces() {
  for (const LayoutReason reason :
       {LayoutReason::kIntersectionObservers, LayoutReason::kPaintTiming,
        LayoutReason::kLayoutShift}) {
    if (layout_reasons_at_next_change_.Has(reason)) {
      RequestLayoutInFrame(reason);
    }
  }
}

void Document::RequestLooksInFrames(LayoutReasons reasons) {
  const Frame* const frame = GetFrame();
  for (size_t i = 0; frame && i < frame->ChildCount(); ++i) {
    const Window* const child = frame->ChildAt(i)->DomWindow();
    if (!child || !child->HasDocument()) {
      continue;
    }
    Document& document = child->GetDocument();
    for (const LayoutReason reason :
         base::Intersection(document.layout_reasons_at_next_change_, reasons)) {
      document.RequestLayoutInFrame(reason);
    }
    document.RequestLooksInFrames(reasons);
  }
}

void Document::RequireIntersectionUpdate() {
  requires_intersection_update_ = true;
  RequestLayoutForObserver(LayoutReason::kIntersectionObservers);
}

void Document::UpdateLayoutForRequiredIntersections() {
  if (!std::exchange(requires_intersection_update_, false)) {
    return;
  }
  const AnimationFrameController* const frames =
      window_ ? window_->GetAnimationFrames() : nullptr;
  if (frames && frames->LifecycleUpdatesDeferred() &&
      RunInWindowContext(window_, [this] { UpdateStyleAndLayout(); })) {
    needs_intersection_update_ = true;
  }
}

bool Document::TakeNeedsIntersectionUpdate() {
  return std::exchange(needs_intersection_update_, false);
}

bool Document::TakeNeedsDisplayLockUpdate() {
  return std::exchange(needs_display_lock_update_, false);
}

void Document::UpdateLayoutForResizeObservers() {
  const AnimationFrameController* const frames =
      window_ ? window_->GetAnimationFrames() : nullptr;
  if (!frames) {
    // Document::Shutdown(): it has no boxes any more, now that its frame is
    // gone.
    UpdateStyleAndLayoutTree();
    return;
  }
  if (!frames->LifecycleUpdatesDeferred()) {
    UpdateStyleAndLayout();
  }
  RequestLayoutAtNextChange(LayoutReason::kResizeObservers);
}

bool Document::NeedsLayoutFor(LayoutReason reason) const {
  switch (reason) {
    case LayoutReason::kPluginElements:
    case LayoutReason::kStyleImages:
    case LayoutReason::kLazyVideos:
    case LayoutReason::kMediaQueriesOfFrames:
    // A scroller's focusability lays the boxes out itself.
    case LayoutReason::kFocusedElement:
    case LayoutReason::kAnimations:
    case LayoutReason::kUseShadowTrees:
      return false;
    case LayoutReason::kPositionFallbacks:
    case LayoutReason::kPostLayoutSnapshots:
    case LayoutReason::kScrollOffsets:
    case LayoutReason::kResize:
    case LayoutReason::kSizesOfFrames:
    case LayoutReason::kResizeObservers:
    case LayoutReason::kIntersectionObservers:
    case LayoutReason::kPaintTiming:
    case LayoutReason::kLayoutShift:
      return true;
    case LayoutReason::kLoadingImages:
      return fetcher_ && fetcher_->NeedsLayoutForImages();
    case LayoutReason::kFontFaces:
      return NeedsLayoutForFonts();
    case LayoutReason::kScrollSnapping:
      return HasScrollSnapping();
    case LayoutReason::kDisplayLocks:
      return display_lock_document_state_ != nullptr;
    case LayoutReason::kNavigationScroll:
      return navigation_scroll_ && navigation_scroll_->AwaitsLayout();
  }
  NOTREACHED();
}

DocumentViewTransitions& Document::EnsureViewTransitions() {
  if (!view_transitions_) {
    view_transitions_ =
        bindings::MakeGarbageCollected<DocumentViewTransitions>(*this);
  }
  return *view_transitions_;
}

bool Document::NeedsStyleOrLayoutUpdate() const {
  const LayoutView* const view = GetLayoutView();
  return (style_engine_ && style_engine_->AwaitsUpdate()) ||
         (view && view->NeedsLayout());
}

ViewTransition* Document::StartViewTransition(
    bindings::ExceptionState& exception_state) {
  return DocumentViewTransitions::Start(DocumentElement(), {}, {});
}

ViewTransition* Document::StartViewTransition(
    v8::Local<v8::Function> update,
    bindings::ExceptionState& exception_state) {
  return DocumentViewTransitions::Start(DocumentElement(), update, {});
}

ViewTransition* Document::StartViewTransition(
    const bindings::ViewTransitionOptions& options,
    bindings::ExceptionState& exception_state) {
  return DocumentViewTransitions::Start(
      DocumentElement(), options.update,
      options.types.value_or(std::vector<std::u16string>()));
}

ViewTransition* Document::ActiveViewTransition() const {
  return DocumentViewTransitions::ActiveOf(*this);
}

// LocalFrameView::PerformLayout()'s `first_layout_with_body_`.
//
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
bool Document::IsFirstLayoutWithBody() {
  if (did_first_layout_with_body_ || !Body()) {
    return false;
  }
  did_first_layout_with_body_ = true;
  return true;
}

bool Document::NeedsLayoutForFonts() const {
  return style_engine_ && (style_engine_->MayLoadFonts() ||
                           (fonts_ && fonts_->HasLoadingFaceOfAnotherWindow()));
}

void Document::DidNameFontSource() {
  names_font_sources_ = true;
  has_new_font_sources_ = true;
  RequestLayoutInFrame(LayoutReason::kFontFaces);
}

base::RepeatingClosure Document::FontSourceCallback() {
  return base::BindRepeating(
      [](const cppgc::WeakPersistent<Document>& document) {
        if (document) {
          document->DidNameFontSource();
        }
      },
      cppgc::WeakPersistent<Document>(this));
}

void Document::SetIsSvgResourceOf(Document& user) {
  is_svg_resource_ = true;
  style_image_names_ = user.StyleImageNames();
  style_animation_use_ = user.StyleAnimationUse();
}

void Document::DidNameDisplayLock() {
  may_lock_display_ = true;
  RequestLayoutInFrame(LayoutReason::kDisplayLocks);
}

base::RepeatingClosure Document::DisplayLockCallback() {
  return base::BindRepeating(
      [](const cppgc::WeakPersistent<Document>& document) {
        if (document) {
          document->DidNameDisplayLock();
        }
      },
      cppgc::WeakPersistent<Document>(this));
}

DisplayLockDocumentState& Document::EnsureDisplayLockDocumentState() {
  if (!display_lock_document_state_) {
    display_lock_document_state_ =
        bindings::MakeGarbageCollected<DisplayLockDocumentState>(*this);
  }
  return *display_lock_document_state_;
}

void Document::DidNameScrollSnapping() {
  may_scroll_snap_ = true;
  RequestLayoutInFrame(LayoutReason::kScrollSnapping);
}

base::RepeatingClosure Document::ScrollSnappingCallback() {
  return base::BindRepeating(
      [](const cppgc::WeakPersistent<Document>& document) {
        if (document) {
          document->DidNameScrollSnapping();
        }
      },
      cppgc::WeakPersistent<Document>(this));
}

void Document::DidNameScrollState() {
  names_scroll_state_ = true;
  RequestLayoutInFrame(LayoutReason::kPostLayoutSnapshots);
}

base::RepeatingClosure Document::ScrollStateCallback() {
  return base::BindRepeating(
      [](const cppgc::WeakPersistent<Document>& document) {
        if (document) {
          document->DidNameScrollState();
        }
      },
      cppgc::WeakPersistent<Document>(this));
}

bool Document::HasScrollSnapping() const {
  const LayoutView* const view = may_scroll_snap_ ? GetLayoutView() : nullptr;
  return view && snap_coordinator::HasScrollSnapping(*view);
}

scoped_refptr<CssImageNames> Document::StyleImageNames() {
  if (!style_image_names_) {
    style_image_names_ =
        base::MakeRefCounted<CssImageNames>(base::BindRepeating(
            [](const cppgc::WeakPersistent<Document>& document) {
              if (document) {
                document->RequestLayoutInFrame(LayoutReason::kStyleImages);
              }
            },
            cppgc::WeakPersistent<Document>(this)));
  }
  return style_image_names_;
}

scoped_refptr<CssAnimationUse> Document::StyleAnimationUse() {
  if (!style_animation_use_) {
    style_animation_use_ = base::MakeRefCounted<CssAnimationUse>(base::BindOnce(
        [](const cppgc::WeakPersistent<Document>& document) {
          if (document) {
            document->WillAnimateStyles();
          }
        },
        cppgc::WeakPersistent<Document>(this)));
  }
  return style_animation_use_;
}

void Document::WillAnimateStyles() {
  // Blink brings all styles up to date in each frame, and a transition starts
  // from those. So if nothing has changed since then, they are made now, before
  // the change that names an animation.
  if (IsCurrentDocumentOfItsWindow()) {
    StyleEngine& engine = EnsureStyleEngineOfWindow();
    engine.WillAnimateStyles(*window_);
    if (!engine.IsInAnimationUpdate() &&
        window_->HasHadTimeForFrameSinceStyleChange()) {
      // In a frame, by the size that its viewport had there, which nobody may
      // have asked for yet.
      window_->UpdateViewportSize();
      UpdateStyleAndLayoutTree();
    }
  }
  RequestLayoutInFrame(LayoutReason::kAnimations);
}

bool Document::MayAnimateStyles() const {
  return style_animation_use_ && style_animation_use_->HasUse();
}

void Document::AddListenerTypeIfNeeded(std::u16string_view type) {
  if (type == u"webkitAnimationStart" || type == u"animationstart") {
    animation_listeners_.Put(AnimationListener::kAnimationStart);
  } else if (type == u"webkitAnimationEnd" || type == u"animationend") {
    animation_listeners_.Put(AnimationListener::kAnimationEnd);
  } else if (type == u"webkitAnimationIteration" ||
             type == u"animationiteration") {
    animation_listeners_.Put(AnimationListener::kAnimationIteration);
    // An animation that runs already is to wake the Page at its next
    // iteration from now on.
    if (document_animations_) {
      document_animations_->ScheduleFrame();
    }
  } else if (type == u"animationcancel") {
    animation_listeners_.Put(AnimationListener::kAnimationCancel);
  } else if (type == u"transitionrun") {
    animation_listeners_.Put(AnimationListener::kTransitionRun);
  } else if (type == u"transitionstart") {
    animation_listeners_.Put(AnimationListener::kTransitionStart);
  } else if (type == u"webkitTransitionEnd" || type == u"transitionend") {
    animation_listeners_.Put(AnimationListener::kTransitionEnd);
  } else if (type == u"transitioncancel") {
    animation_listeners_.Put(AnimationListener::kTransitionCancel);
  }
}

void Document::UpdatePointerRawUpdateNode(Node& node) {
  if (&node.GetDocument() == this &&
      node.HasEventListeners(u"pointerrawupdate")) {
    pointer_raw_update_nodes_.insert(&node);
  } else {
    pointer_raw_update_nodes_.erase(&node);
  }
}

void Document::ProcessPointerRawUpdateNodes(
    const cppgc::LivenessBroker& broker) {
  absl::erase_if(pointer_raw_update_nodes_, [&broker](const Node* node) {
    return !broker.IsHeapObjectAlive(node);
  });
}

void Document::AddAnimationListenersOf(const Document& old_document) {
  animation_listeners_.PutAll(old_document.animation_listeners_);
}

bool Document::NamesStyleImages() const {
  return style_image_names_ && style_image_names_->HasNames();
}

StyleImages& Document::EnsureStyleImages() {
  if (!style_images_) {
    style_images_ = bindings::MakeGarbageCollected<StyleImages>(*this);
  }
  return *style_images_;
}

void Document::UpdateStylesForLoads() {
  if (!MayUpdateLayoutTreeAtLoad()) {
    return;
  }
  // An element that may skip its contents starts so with its first style, of
  // which an event tells, and the fragment may indicate something in there.
  if (NamesStyleImages() || NamesFontSources() || MayAnimateStyles() ||
      delays_load_until_use_shadow_trees_ || may_lock_display_) {
    UpdateStyleAndLayoutTree();
  }
  // Blink's update begins with the documents around, and the frames in each of
  // them take the zoom that their elements have by now, which have their boxes.
  for (const Frame* frame = window_->GetFrame(); frame;
       frame = frame->Parent()) {
    for (size_t index = 0; index < frame->ChildCount(); ++index) {
      if (HTMLFrameOwnerElement* const owner = frame->ChildAt(index)->Owner()) {
        owner->DidUpdateLayoutTreeInBlink();
      }
    }
  }
}

bool Document::IsInFrameWithoutBox() const {
  for (const Frame* frame = window_ ? window_->GetFrame() : nullptr; frame;
       frame = frame->Parent()) {
    HTMLFrameOwnerElement* const owner = frame->Owner();
    if (!owner) {
      continue;
    }
    const ComputedStyle* const style = owner->EnsureComputedStyle();
    if (!style || style->IsEnsuredInDisplayNone() ||
        style->Display() == EDisplay::kNone || IsInHiddenContent(*owner)) {
      return true;
    }
  }
  return false;
}

bool Document::IsInHiddenFrame() const {
  bool is_hidden = false;
  for (const Frame* frame = window_ ? window_->GetFrame() : nullptr; frame;
       frame = frame->Parent()) {
    HTMLFrameOwnerElement* const owner = frame->Owner();
    if (!owner) {
      continue;
    }
    if (!owner->GetLayoutObject() && !owner->BoxState().is_box_hidden) {
      return false;
    }
    const ComputedStyle* const style = owner->EnsureComputedStyle();
    if (!style || style->IsEnsuredInDisplayNone() ||
        style->Display() == EDisplay::kNone) {
      return false;
    }
    is_hidden |= IsInHiddenContent(*owner);
  }
  return is_hidden;
}

bool Document::MayUpdateLayoutTreeAtLoad() const {
  const Frame* const frame = window_ ? window_->GetFrame() : nullptr;
  if (!frame || !HaveRenderBlockingStylesheetsLoaded()) {
    return false;
  }
  return !frame->Parent() || !IsInitialOrSynchronousAboutBlank();
}

void Document::AddToTopLayer(Element& element) {
  if (std::ranges::contains(top_layer_elements_.ToStdVector(), &element)) {
    if (!IsLeavingTopLayer(element)) {
      return;
    }
    // One that opens again while it is leaving goes on top of all others.
    RemoveFromTopLayer(element);
  }
  top_layer_elements_.push_back(&element);
  // Need to force re-attachment in case the element was removed and re-added
  // between two lifecycle updates since the overlay computed value would not
  // change, but the layout object order may have.
  if (box_tree_) {
    SetNeedsReattachLayoutTree(element);
  }
  if (display_lock_document_state_) {
    display_lock_document_state_->ElementAddedToTopLayer(element);
  }
}

void Document::ScheduleForTopLayerRemoval(Element& element,
                                          TopLayerReason reason) {
  if (!std::ranges::contains(top_layer_elements_.ToStdVector(), &element)) {
    return;
  }
  // The next style has `overlay: none` for sure if nothing animates it. Only a
  // display lock tells when the element left.
  if (!MayAnimateStyles() && !display_lock_document_state_) {
    RemoveFromTopLayer(element);
    return;
  }
  if (!IsLeavingTopLayer(element, reason)) {
    (reason == TopLayerReason::kDialog ? dialogs_leaving_top_layer_
                                       : popovers_leaving_top_layer_)
        .push_back(&element);
  }
}

bool Document::IsLeavingTopLayer(const Element& element,
                                 TopLayerReason reason) const {
  const HeapVector<Element>& leaving = reason == TopLayerReason::kDialog
                                           ? dialogs_leaving_top_layer_
                                           : popovers_leaving_top_layer_;
  return !leaving.empty() &&
         std::ranges::contains(leaving.ToStdVector(), &element);
}

bool Document::IsLeavingTopLayer(const Element& element) const {
  return IsLeavingTopLayer(element, TopLayerReason::kDialog) ||
         IsLeavingTopLayer(element, TopLayerReason::kPopover);
}

void Document::RemoveFromTopLayer(Element& element) {
  const auto is_element = [&element](const Element* other) {
    return other == &element;
  };
  const size_t old_size = top_layer_elements_.size();
  top_layer_elements_.EraseIf(is_element);
  if (top_layer_elements_.size() == old_size) {
    return;
  }
  if (display_lock_document_state_) {
    display_lock_document_state_->ElementRemovedFromTopLayer();
  }
  // A popover that leaves has no implicit anchor any more.
  if (element.IsHTMLElement()) {
    if (PopoverData* const popover =
            static_cast<const HTMLElement&>(element).GetPopoverData()) {
      popover->set_implicit_anchor(nullptr);
    }
  }
  if (!IsLeavingTopLayer(element)) {
    return;
  }
  const bool is_dialog = IsLeavingTopLayer(element, TopLayerReason::kDialog);
  ChangeIsInTopLayer(element, [&] {
    dialogs_leaving_top_layer_.EraseIf(is_element);
    popovers_leaving_top_layer_.EraseIf(is_element);
  });
  // Element::SetIsInTopLayer()
  if (element.IsConnected()) {
    element.PseudoStateChanged(is_dialog ? CssPseudoType::kDialogInTopLayer
                                         : CssPseudoType::kPopoverInTopLayer);
  }
}

bool Document::RemoveFinishedTopLayerElements() {
  if (dialogs_leaving_top_layer_.empty() &&
      popovers_leaving_top_layer_.empty()) {
    return false;
  }
  bool has_removed = false;
  for (Element* const element : top_layer_elements_.ToVector()) {
    if (!IsLeavingTopLayer(*element)) {
      continue;
    }
    const ComputedStyle* style = element->BoxStyle();
    if (!style) {
      const ElementAnimations* const animations =
          element->GetElementAnimations();
      const CssAnimations* const css_animations =
          animations ? animations->GetCssAnimations(kPseudoIdNone) : nullptr;
      style = css_animations ? css_animations->StyleWithoutBox() : nullptr;
    }
    if (!style || style->Overlay() == EOverlay::kNone) {
      RemoveFromTopLayer(*element);
      has_removed = true;
    }
  }
  return has_removed;
}

LayoutView* Document::GetLayoutView() const {
  return box_tree_ ? &box_tree_->View() : nullptr;
}

// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
bool Document::HasRunningAnchorTransformAnimation() const {
  const LayoutView* const view = GetLayoutView();
  return view && view->PhysicalFragmentCount() &&
         view->GetPhysicalFragment(0)->HasRunningAnchorTransformAnimation();
}

Element* Document::ViewportDefiningElement() const {
  Element* const root = DocumentElement();
  const ComputedStyle* const root_style = root ? root->BoxStyle() : nullptr;
  if (!root_style) {
    return nullptr;
  }
  if (!root_style->IsOverflowVisibleAlongBothAxes()) {
    return root;
  }
  Element* const body = FirstBodyElement();
  const ComputedStyle* const body_style = body ? body->BoxStyle() : nullptr;
  if (!body_style || root_style->ShouldApplyAnyContainment() ||
      body_style->ShouldApplyAnyContainment()) {
    return root;
  }
  return body;
}

// The styles in a container whose size counts are right only after a layout,
// and those that an anchor or a fallback of position-try has a part in.
// Upstream: third_party/blink/renderer/core/css/layout_upgrade.cc
void Document::UpdateStyleAndLayoutTreeForElement(
    Element& element,
    PseudoId pseudo_id,
    std::u16string_view argument) {
  if (!IsCurrentDocumentOfItsWindow() || !element.IsConnected()) {
    return;
  }
  UpdateScheduledShadowTrees();
  UpdateStyleOfFrameOwner();
  UpdateAnimationTimingIfNeeded();
  EvaluateMediaQueryListIfNeeded();
  // A style starts and ends animations only along with the boxes.
  if (MayAnimateStyles()) {
    UpdateStyleAndLayoutTree();
  }
  StyleEngine& engine = EnsureStyleEngineOfWindow();
  // CSSComputedStyleDeclaration::StyledElement(): a pseudo-element counts if it
  // had a box so far.
  const bool has_pseudo_element = element.GetStyledPseudoElement(pseudo_id);
  const uint64_t made_style_count = engine.MadeStyleCount();
  if (MayAnimateStyles() && box_tree_ && !element.BoxStyle() &&
      WasHiddenByAncestor(element, kPseudoIdNone)) {
    // An update leaves out hidden content, where a read alone starts and ends
    // animations.
    PostStyleUpdateScope animation_update(engine);
    box_tree_->UpdateStylesInHiddenContent(element);
    animation_update.Apply();
  }
  if (engine.AsksForScrollState() && HasStateOfLastFrame()) {
    UpdateStyleAndLayout();
  }
  engine.EnsureComputedStyle(element);
  // Blink brings every style up to date here if that of the element, or of one
  // around it, is out of date, and so loads the images and the fonts before
  // whatever its caller, a script, asks for next. It lays out only as told
  // below.
  const bool has_new_images =
      NamesStyleImages() &&
      (style_image_names_->HasNewNames() ||
       HasNewStyle(element, [this](const ComputedStyle& style) {
         return EnsureStyleImages().NamesNew(style);
       }));
  const auto has_new_fonts = [this, &element] {
    return has_new_font_sources_ ||
           (!style_engine_->GetFontFaceCache().IsEmpty() &&
            HasNewStyle(element, [this](const ComputedStyle& style) {
              return style_engine_->MayLoadFontsOf(style);
            }));
  };
  // Only the rebuild of the boxes gives a ::first-letter its style, which comes
  // from the box around its text.
  const bool has_first_letter =
      pseudo_id == kPseudoIdFirstLetter && element.HasStyleOfFirstLetter();
  if (has_first_letter || has_new_images || has_new_fonts()) {
    UpdateLayoutTreeAndImages(LayoutTreeUpdate::kForOneElement);
    engine.EnsureComputedStyle(element);
  }
  // Only now, as that update can drop the style that this points to.
  const ComputedStyle* const pseudo_style =
      has_pseudo_element
          ? engine.EnsurePseudoElementStyle(element, pseudo_id, argument)
          : nullptr;
  if (!MayAnimateStyles()) {
    rendering_had_begun_for_last_style_update_ =
        !window_->LifecycleUpdatesDeferred();
    engine.DidReadStyle(made_style_count);
  }
  if (!engine.StyleAffectedByLayout()) {
    return;
  }
  // ElementLayoutUpgrade::ShouldUpgrade(). A pseudo-element's style goes by the
  // size of the element too.
  const auto is_interleaving_root = [](const ComputedStyle* style) {
    return style && style->IsInterleavingRoot();
  };
  bool should_upgrade = is_interleaving_root(pseudo_style);
  for (const Element* ancestor = &element; ancestor && !should_upgrade;
       ancestor = ancestor->FlatTreeParentElement()) {
    should_upgrade =
        is_interleaving_root(ancestor->ComputedStyleOf(engine.Version()));
  }
  if (should_upgrade) {
    // For what is hidden too: DisplayLockDocumentState::
    // EnsureMinimumForcedPhase().
    UpdateStyleAndLayoutForNode(element, pseudo_id != kPseudoIdNone);
    engine.EnsureComputedStyle(element);
  }
}

StyleEngine& Document::EnsureStyleEngineOfWindow() {
  // The media values cost more than the look for the engine.
  return style_engine_
             ? *style_engine_
             : EnsureStyleEngine(window_->Start(), MediaValuesFor(*window_));
}

void Document::UpdateStyleOfFrameOwner() {
  const Frame* const frame = window_->GetFrame();
  HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
  if (!owner) {
    return;
  }
  // Chrome's last frame has laid the page around out, if nothing has changed
  // there since, so what goes by the viewport's units goes by that layout.
  const Window* const parent = owner->GetDocument().DefaultView();
  // ParentLayoutUpgrade::ShouldUpgrade(), whose last question the update for
  // the element asks itself.
  StyleEngine& engine = EnsureStyleEngineOfWindow();
  UpdateRulesOfShadowTrees(engine);
  if ((parent && parent->HadFrameSinceStyleChange()) ||
      // Or a frame before the document came, or a layout for it, has given the
      // viewport its size, which nothing has asked for here.
      (!window_->HasLayoutSize() && window_->IsViewportSizeOutdated()) ||
      engine.MayHaveViewportDependentMediaQueries() ||
      engine.HasViewportDependentPropertyRegistrations()) {
    owner->GetDocument().UpdateStyleAndLayout();
  } else {
    owner->GetDocument().UpdateStyleAndLayoutTreeForElement(*owner);
  }
}

bool Document::HasNewStyle(
    const Element& element,
    base::FunctionRef<bool(const ComputedStyle&)> asks_for_load) const {
  const uint64_t version = style_engine_->Version();
  for (const Element* styled = &element; styled;
       styled = styled->FlatTreeParentElement()) {
    const ComputedStyle* const style = styled->ComputedStyleOf(version);
    // An update gives no style to what is in display: none.
    if (style && style != styled->BoxStyle() &&
        !style->IsEnsuredInDisplayNone() && asks_for_load(*style)) {
      return true;
    }
  }
  return false;
}

void Document::ObserveForLazyLoadedAutoSizedImg(HTMLImageElement& image) {
  if (!window_) {
    return;
  }
  if (!lazy_loaded_auto_sized_img_observer_) {
    lazy_loaded_auto_sized_img_observer_ = ResizeObserver::CreateBeforeOthers(
        *window_,
        base::BindRepeating([](Element& target, const LogicalSize& size) {
          static_cast<HTMLImageElement&>(target).OnResize();
        }));
  }
  lazy_loaded_auto_sized_img_observer_->Observe(&image);
}

void Document::UnobserveForLazyLoadedAutoSizedImg(HTMLImageElement& image) {
  if (lazy_loaded_auto_sized_img_observer_) {
    lazy_loaded_auto_sized_img_observer_->Unobserve(&image);
  }
}

void Document::MediaQueryAffectingValueChanged() {
  if (media_query_matcher_) {
    evaluate_media_queries_on_style_recalc_ = true;
    RequestLayoutInFrame(LayoutReason::kMediaQueriesOfFrames);
  }
}

void Document::EvaluateMediaQueryListIfNeeded() {
  if (std::exchange(evaluate_media_queries_on_style_recalc_, false)) {
    media_query_matcher_->MediaFeaturesChanged();
  }
}

void Document::UpdateAnimationTimingIfNeeded() {
  if (document_animations_) {
    document_animations_->UpdateAnimationTimingIfNeeded();
  }
}

void Document::SetMayHaveColorSchemeMeta() {
  may_have_color_scheme_meta_ = true;
}

void Document::RequestResizeResponsiveIframe(
    bindings::ExceptionState& exception_state) {
  if (!IsHTMLDocument() || !responsive_embedded_sizing_) {
    exception_state.ThrowDOMException(
        "NotAllowedError",
        "Requesting resize is allowed only from HTML documents with "
        "`responsive-embedded-sizing` meta tags.");
    return;
  }
  // Blink throws another error in a frame that no element holds, whose
  // document no meta element lets come this far.
  bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->ReportKnownGapOfBehaviour("Window.prototype.requestResize");
}

std::string Document::OutgoingReferrer() const {
  const Window* const window = ExecutionContextWindow();
  return window ? mitto::OutgoingReferrer(*window).spec() : std::string();
}

scoped_refptr<const CssParserContext> Document::MakeCssParserContext(
    CssParserMode mode) const {
  CssParserContext::Options options;
  options.features =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
  options.mode = mode;
  options.base_url = BaseUrl();
  options.encoding = Encoding();
  options.referrer = InlineStyleReferrer();
  options.is_html_document = IsHTMLDocument();
  options.is_secure_context = window_ && window_->IsSecureContext();
  return base::MakeRefCounted<CssParserContext>(std::move(options));
}

bindings::ObservableArray* Document::AdoptedStyleSheets() {
  if (!adopted_style_sheets_) {
    adopted_style_sheets_ =
        bindings::MakeGarbageCollected<AdoptedStyleSheetList>(*this);
  }
  return adopted_style_sheets_.Get();
}

void Document::SetAdoptedStyleSheets(
    const std::vector<CSSStyleSheet*>& sheets,
    bindings::ExceptionState& exception_state) {
  AdoptedStyleSheets();
  adopted_style_sheets_->Assign(sheets, exception_state);
}

// static
std::vector<CSSStyleSheet*> Document::AdoptedStyleSheetsOf(Node& tree_root) {
  const AdoptedStyleSheetList* const sheets =
      tree_root.IsDocumentNode()
          ? static_cast<Document&>(tree_root).adopted_style_sheets_.Get()
          : static_cast<ShadowRoot&>(tree_root).ExistingAdoptedStyleSheets();
  return sheets ? sheets->Sheets() : std::vector<CSSStyleSheet*>();
}

// static
StyleSheetList* Document::ExistingStyleSheetsOf(Node& tree_root) {
  return tree_root.IsDocumentNode()
             ? static_cast<Document&>(tree_root).style_sheets_.Get()
             : static_cast<ShadowRoot&>(tree_root).ExistingStyleSheets();
}

void Document::DidChangeRulesOf(Node& tree_root) {
  may_have_style_sheets_ = true;
  ScopedStyleResolver* const resolver =
      tree_root.IsDocumentNode()
          ? static_cast<Document&>(tree_root).scoped_style_resolver_.Get()
          : static_cast<ShadowRoot&>(tree_root).ExistingScopedStyleResolver();
  if (resolver) {
    resolver->DidChangeStyleSheets();
  }
  if (tree_root.IsShadowRoot() && tree_root.IsConnected()) {
    MarkStyleSheetsDirty(static_cast<ShadowRoot&>(tree_root));
  }
  if (style_engine_ && tree_root.IsConnected()) {
    // IncrementStyleVersion() says so to every document alike.
    style_engine_->DidChangeEverything();
  }
}

void Document::MarkStyleSheetsDirty(ShadowRoot& shadow_root) {
  const Frame* const frame = window_ ? window_->GetFrame() : nullptr;
  if (frame && frame->Owner() && !shadow_root.HasDirtyStyleSheets()) {
    shadow_root.SetHasDirtyStyleSheets(true);
    dirty_shadow_roots_.push_back(&shadow_root);
  }
}

void Document::UpdateRulesOfShadowTrees(StyleEngine& engine) {
  if (dirty_shadow_roots_.empty()) {
    return;
  }
  const HeapValueVector<cppgc::Member<ShadowRoot>> shadow_roots =
      dirty_shadow_roots_.ToVector();
  dirty_shadow_roots_.clear();
  // Of this version, as the rules of an older one do not count.
  engine.UpdateVersion();
  for (const cppgc::Member<ShadowRoot>& shadow_root : shadow_roots) {
    // One may have left since, and be in the list twice then.
    if (shadow_root && shadow_root->HasDirtyStyleSheets() &&
        &shadow_root->GetDocument() == this) {
      shadow_root->SetHasDirtyStyleSheets(false);
      engine.RulesOf(*shadow_root);
    }
  }
}

void Document::DidChangeStyleSheets(Node& tree_root) {
  IncrementStyleVersion();
  if (StyleSheetList* const list = ExistingStyleSheetsOf(tree_root)) {
    list->DidChangeStyleSheets();
  }
  DidChangeRulesOf(tree_root);
}

void Document::DidLoadImportOfCopy(Node& tree_root) {
  IncrementStyleVersion();
  DidChangeRulesOf(tree_root);
}

void Document::DidChangeStyleSheetCandidates(Node& tree_root) {
  IncrementStyleVersion();
  if (StyleSheetList* const list = ExistingStyleSheetsOf(tree_root)) {
    list->DidChangeCandidates();
  }
  DidChangeRulesOf(tree_root);
}

void Document::SetCompatibilityMode(CompatibilityMode mode) {
  if (!compat_mode_locked_) {
    compat_mode_ = mode;
    IncrementStyleVersion();
  }
}

void Document::SetContentLanguage(std::u16string language) {
  content_language_ = std::move(language);
  IncrementStyleVersion();
}

void Document::SetPreferredStyleSheetSetNameIfNotSet(std::u16string_view name) {
  if (preferred_style_sheet_set_name_.empty() && !name.empty()) {
    preferred_style_sheet_set_name_ = name;
    DidChangeStyleSheets(*this);
  }
}

// Upstream: third_party/blink/renderer/core/page/scrolling/element_fragment_anchor.cc
ElementFragmentAnchor* Document::TryCreateFragmentAnchor(const GURL& url,
                                                         bool should_scroll) {
  // With no fragment there is nothing to indicate, but a target that a
  // fragment indicated before goes.
  if (!url.has_ref() && !css_target_) {
    return nullptr;
  }
  // RemoveFragmentDirectives(): what follows ":~:" directs the browser.
  std::string_view fragment = url.ref();
  if (const size_t directives = fragment.find(":~:");
      directives != std::string_view::npos) {
    fragment = fragment.substr(0, directives);
  }
  Node* const anchor = FindAnchor(*this, fragment);
  css_target_ = anchor && anchor->IsElementNode()
                    ? static_cast<Element*>(anchor)
                    : nullptr;
  if (css_target_ && display_lock_document_state_) {
    display_lock_document_state_->ActivateDisplayLocksAround(*css_target_);
  }
  if (css_target_ && may_scroll_snap_) {
    // SetTargetedSnapAreaIdsForSnapContainers().
    EnsureFrameScrolling().SetNeedsSnapUpdate();
  }
  IncrementStyleVersion();
  // The fragment of an SVG document in a frame, or one that indicates no
  // element of it, moves neither the scroll nor the focus.
  if (content_type_ == u"image/svg+xml" &&
      (!css_target_ || !window_ || !window_->GetFrame() ||
       window_->GetFrame()->Parent())) {
    return nullptr;
  }
  // An anchor is only there to scroll, so none is where an offset comes back
  // from history, and then nothing is revealed or gets the focus.
  if (!anchor || !should_scroll) {
    return nullptr;
  }
  RevealAutoExpandableAncestors(*anchor);
  return bindings::MakeGarbageCollected<ElementFragmentAnchor>(*anchor);
}

Element* Document::GetElementById(const std::u16string& id) const {
  if (id.empty()) {
    return nullptr;
  }
  for (Node* node = FirstChild(); node; node = node->NextInTree(this)) {
    if (!node->IsElementNode()) {
      continue;
    }
    const std::u16string* value =
        static_cast<Element*>(node)->FindAttribute(u"id");
    if (value && *value == id) {
      return static_cast<Element*>(node);
    }
  }
  return nullptr;
}

NodeList* Document::GetElementsByName(const std::u16string& name) {
  return EnsureNodeLists().NameNodeList(*this, name);
}

void Document::AddNamedItem(const std::u16string& name) {
  if (name.empty()) {
    return;
  }
  if (named_item_counts_[name]++ == 0) {
    named_items_.push_back(name);
  }
  // As each time an element adds it, which gives the property again if a
  // page deleted it.
  NamedItemAdded(*this, name);
}

void Document::RemoveNamedItem(const std::u16string& name) {
  if (name.empty()) {
    return;
  }
  // Blink's HashCountedSet::erase() does nothing for a name it does not
  // hold: an img counts its ID once when it gets the ID in the tree but twice
  // when it comes in with both, and takes it away twice as it leaves.
  if (const auto found = named_item_counts_.find(name);
      found != named_item_counts_.end() && --found->second == 0) {
    named_item_counts_.erase(found);
    std::erase(named_items_, name);
  }
  NamedItemRemoved(*this, name);
}

bool Document::HasNamedItem(const std::u16string& name) const {
  return named_item_counts_.contains(name);
}

void Document::AddElementById(const std::u16string& id) {
  ++id_counts_[id];
}

void Document::RemoveElementById(const std::u16string& id) {
  if (const auto found = id_counts_.find(id);
      found != id_counts_.end() && --found->second == 0) {
    id_counts_.erase(found);
  }
}

IdTargetObserverRegistry& Document::EnsureIdTargetObserverRegistry() {
  if (!id_target_observer_registry_) {
    id_target_observer_registry_ =
        bindings::MakeGarbageCollected<IdTargetObserverRegistry>();
  }
  return *id_target_observer_registry_;
}

bool Document::HasElementWithId(const std::u16string& id) const {
  return id_counts_.contains(id);
}

bool Document::ContainsMultipleElementsWithId(const std::u16string& id) const {
  const auto found = id_counts_.find(id);
  return found != id_counts_.end() && found->second > 1;
}

HTMLCollection* Document::WindowNamedItems(const std::u16string& name) {
  return EnsureNodeLists().NamedItems(
      *this, HTMLCollection::Type::kWindowNamedItems, name);
}

HTMLCollection* Document::DocumentNamedItems(const std::u16string& name) {
  return EnsureNodeLists().NamedItems(
      *this, HTMLCollection::Type::kDocumentNamedItems, name);
}

Range* Document::CreateRange() {
  return Range::Create(*this);
}

NodeIterator* Document::CreateNodeIterator(Node* root,
                                           uint32_t what_to_show,
                                           v8::Local<v8::Object> filter) {
  return NodeIterator::Create(root, what_to_show, filter);
}

TreeWalker* Document::CreateTreeWalker(Node* root,
                                       uint32_t what_to_show,
                                       v8::Local<v8::Object> filter) {
  return TreeWalker::Create(root, what_to_show, filter);
}

Selection* Document::GetSelection() {
  const Window* const window = DefaultView();
  if (!window || !window->GetFrame()) {
    return nullptr;
  }
  if (!selection_) {
    EnsureFrameSelection();
    selection_ = Selection::Create(*this);
  }
  return selection_.Get();
}

EventHandler& Document::EnsureEventHandler() {
  if (!event_handler_) {
    event_handler_ = bindings::MakeGarbageCollected<EventHandler>(*this);
  }
  return *event_handler_;
}

FrameSelection& Document::EnsureFrameSelection() {
  if (frame_selection_) {
    return *frame_selection_;
  }
  frame_selection_ = bindings::MakeGarbageCollected<FrameSelection>(*this);
  // SelectionEditor::ContextDestroyed().
  if (Window* const window = DefaultView(); window && window->HasContext()) {
    window->AddContextDestroyedCallback(base::BindOnce(
        [](cppgc::WeakPersistent<FrameSelection> selection) {
          if (selection) {
            selection->ContextDestroyed();
          }
        },
        cppgc::WeakPersistent<FrameSelection>(frame_selection_.Get())));
  }
  return *frame_selection_;
}

Editor& Document::EnsureEditor() {
  if (!editor_) {
    editor_ = bindings::MakeGarbageCollected<Editor>();
  }
  return *editor_;
}

AttachedTraversals& Document::Traversals() {
  if (!traversals_) {
    traversals_ = bindings::MakeGarbageCollected<AttachedTraversals>();
  }
  return *traversals_;
}

PluginUpdates& Document::GetPluginUpdates() {
  if (!plugin_updates_) {
    plugin_updates_ = bindings::MakeGarbageCollected<PluginUpdates>(*this);
  }
  return *plugin_updates_;
}

MediaQueryMatcher& Document::EnsureMediaQueryMatcher() {
  if (!media_query_matcher_) {
    media_query_matcher_ =
        bindings::MakeGarbageCollected<MediaQueryMatcher>(*this);
  }
  return *media_query_matcher_;
}

FrameScrolling& Document::EnsureFrameScrolling() {
  if (!frame_scrolling_) {
    frame_scrolling_ = bindings::MakeGarbageCollected<FrameScrolling>(*this);
  }
  return *frame_scrolling_;
}

LazyLoadMediaObserver& Document::EnsureLazyLoadMediaObserver() {
  if (!lazy_load_media_observer_) {
    lazy_load_media_observer_ =
        bindings::MakeGarbageCollected<LazyLoadMediaObserver>();
  }
  return *lazy_load_media_observer_;
}

NavigationScroll& Document::EnsureNavigationScroll() {
  if (!navigation_scroll_) {
    navigation_scroll_ =
        bindings::MakeGarbageCollected<NavigationScroll>(*this);
  }
  return *navigation_scroll_;
}

Element* Document::CreateElement(
    const std::optional<std::u16string>& namespace_uri,
    const std::optional<std::u16string>& prefix,
    const std::u16string& local_name) {
  return CreateElement(namespace_uri, prefix, local_name, std::nullopt);
}

Element* Document::CreateElement(
    const std::optional<std::u16string>& namespace_uri,
    const std::optional<std::u16string>& prefix,
    const std::u16string& local_name,
    const std::optional<std::u16string>& is) {
  return CreateElement(namespace_uri, prefix, local_name, is,
                       CustomElementRegistry());
}

Element* Document::CreateElement(
    const std::optional<std::u16string>& namespace_uri,
    const std::optional<std::u16string>& prefix,
    const std::u16string& local_name,
    const std::optional<std::u16string>& is,
    mitto::CustomElementRegistry* registry) {
  Element* element = nullptr;
  if (namespace_uri == html_names::kXhtmlNamespace &&
      (is || IsValidCustomElementName(local_name))) {
    // The parser's and cloning's element, which an upgrade reaction takes
    // if a definition does.
    saw_elements_in_known_namespaces_ = true;
    return custom_element::CreateElement(*this,
                                         {.prefix = prefix,
                                          .local_name = local_name,
                                          .namespace_uri = namespace_uri},
                                         is, /*asynchronous=*/true, registry);
  }
  if (namespace_uri == html_names::kXhtmlNamespace) {
    element = CreateHTMLElement(*this, local_name);
  } else if (namespace_uri == html_names::kSvgNamespace) {
    element = CreateSVGElement(*this, local_name);
  } else if (namespace_uri == html_names::kMathMlNamespace) {
    element = MathMLElement::Create(*this, local_name);
  } else {
    element = Element::Create(*this, namespace_uri, prefix, local_name);
    custom_element::SetRegistryOfCreatedElement(*element, registry);
    return element;
  }
  saw_elements_in_known_namespaces_ = true;
  if (prefix) {
    element->SetPrefixForCreateElementNS(prefix);
  }
  custom_element::SetRegistryOfCreatedElement(*element, registry);
  return element;
}

Document& Document::EnsureTemplateDocument() {
  if (template_document_host_) {
    return *this;
  }
  if (!template_document_) {
    template_document_ = is_html_ ? CreateHTML() : Create();
    template_document_->template_document_host_ = this;
    // Of the host's execution context, as Blink makes it, whichever window's
    // content getter asked first.
    if (Window* const window = ContextWindow()) {
      template_document_->SetCreator(window);
    }
  }
  return *template_document_;
}

Node* Document::CloneWithoutChildren(Document& document) const {
  Document* const copy = CloneDocumentWithoutChildren();
  // CloneDocumentWithoutChildren() gives the copy the document's execution
  // context, whichever window's cloneNode() made it.
  if (Window* const window = ContextWindow()) {
    copy->SetCreator(window);
  }
  copy->SetCompatibilityMode(compat_mode_);
  // Blink's CloneDataFromDocument() copies the encoding and the MIME type too.
  copy->encoding_ = encoding_;
  copy->content_type_ = content_type_;
  copy->encoding_detected_heuristically_ = encoding_detected_heuristically_;
  return copy;
}

Document* Document::CloneDocumentWithoutChildren() const {
  return is_html_ ? CreateHTML() : Create();
}

DOMImplementation* Document::Implementation() {
  if (!implementation_) {
    implementation_ = DOMImplementation::Create(*this);
  }
  return implementation_;
}

uint16_t Document::GetNodeType() const {
  return kDocumentNode;
}

std::u16string Document::NodeName() const {
  return u"#document";
}

void Document::SetUrl(std::u16string url) {
  url_ = std::move(url);
  url_is_null_ = false;
  url_given_ = true;
  url_origin_.reset();
  UpdateBaseUrl();
}

std::u16string_view Document::UrlScheme() const {
  url::Component scheme;
  if (!url::ExtractScheme(url_, &scheme)) {
    return std::u16string_view();
  }
  return std::u16string_view(url_).substr(static_cast<size_t>(scheme.begin),
                                          static_cast<size_t>(scheme.len));
}

const std::u16string& Document::UrlOrigin() const {
  if (!url_origin_) {
    // A data: URL's origin is opaque whatever document it holds, which is
    // then not parsed.
    url_origin_ =
        UrlScheme() == url::kDataScheme16
            ? u"null"
            : base::UTF8ToUTF16(url::Origin::Create(GURL(url_)).Serialize());
  }
  return *url_origin_;
}

void Document::SetUrlKeepingOrigin(std::u16string url) {
  // Not one that its URL does not say already, which a frame's about:blank or
  // srcdoc inherits, or a sandbox makes opaque.
  url::Origin origin = GetOrigin();
  if (url::Origin::Create(GURL(url_)).IsSameOriginWith(origin) &&
      !url::Origin::Create(GURL(url)).IsSameOriginWith(origin)) {
    origin_ = std::move(origin);
    keeps_origin_of_earlier_url_ = true;
  }
  SetUrl(std::move(url));
}

GURL Document::FallbackBaseUrl() const {
  GURL url(url_);
  if ((url.IsAboutSrcdoc() || url.IsAboutBlank()) &&
      about_base_url_.is_valid()) {
    return about_base_url_;
  }
  return url;
}

GURL Document::CookieUrl() const {
  return cookie_url_.is_empty() ? GURL(url_) : cookie_url_;
}

void Document::SetAboutBaseUrl(GURL url) {
  about_base_url_ = std::move(url);
  ProcessBaseElement();
  UpdateBaseUrl();
}

const GURL& Document::BaseUrl() const {
  static const base::NoDestructor<GURL> kBlank("about:blank");
  return base_url_.is_empty() ? *kBlank : base_url_;
}

GURL Document::CompleteUrl(std::u16string_view url) const {
  // A document with no base URL resolves only an absolute URL, whose query is
  // still in the document's encoding.
  return ResolveUrlWithEncoding(base_url_, url, encoding_);
}

GURL Document::CompleteUrlKeepingFailure(std::u16string_view url) const {
  return ResolveUrlKeepingFailure(base_url_, url, encoding_);
}

std::string Document::UnresolvedUrlSpec(std::u16string_view url) const {
  return ::mitto::UnresolvedUrlSpec(base_url_, url, encoding_);
}

void Document::ProcessBaseElement() {
  // The first href of a base element of the HTML namespace, in tree order.
  const std::u16string* href = nullptr;
  for (Node* node = FirstChild(); node && !href;
       node = node->NextInTree(this)) {
    if (node->IsElementNode()) {
      const auto& element = static_cast<const Element&>(*node);
      if (element.HasHTMLTagName(u"base")) {
        href = element.FindAttribute(u"href");
      }
    }
  }
  GURL base_element_url;
  if (href) {
    const std::u16string_view stripped =
        base::TrimString(*href, u" \t\n\f\r", base::TRIM_ALL);
    if (!stripped.empty()) {
      // KURL(FallbackBaseURL(), href): one that does not resolve keeps the
      // canonicalizer's output, so that a policy names and refuses it.
      base_element_url = ResolveUrlKeepingFailure(FallbackBaseUrl(), stripped);
    }
  }
  // A URL that is not valid has no scheme, as a KURL has none.
  const bool data_or_javascript =
      base_element_url.is_valid() && (base_element_url.SchemeIs("data") ||
                                      base_element_url.SchemeIs("javascript"));
  if (data_or_javascript && window_) {
    window_->AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"'", base_element_url.scheme(),
                      "' URLs may not be used as base URLs for a document."}));
  }
  if (base_element_url == base_element_url_) {
    return;
  }
  // https://html.spec.whatwg.org/multipage/semantics.html#the-base-element
  // > If any of the following are true:
  // > - urlRecord is failure;
  // > - urlRecord's scheme is "data" or "javascript"; or
  // > - running Is base allowed for Document? on urlRecord and document
  // >   returns "Blocked"
  // > then set element's frozen base URL to document's fallback base URL and
  // > return.
  //
  // The policies are those of the document's execution context, its window
  // or the window that made it, as DocumentInit::WithExecutionContext() gives
  // a document that a script makes its creator's. A document of none, such as
  // one whose window has gone on to another or lost its frame, gets the
  // fallback too.
  Window* const context = ExecutionContextWindow();
  base_element_url_ = !data_or_javascript && context &&
                              context->GetContentSecurityPolicy()->AllowBaseURI(
                                  base_element_url)
                          ? base_element_url
                          : FallbackBaseUrl();
  UpdateBaseUrl();
}

void Document::UpdateBaseUrl() {
  base_url_ =
      !base_element_url_.is_empty() ? base_element_url_ : FallbackBaseUrl();
  if (!base_url_.is_valid()) {
    base_url_ = GURL();
  }
  element_sheet_parser_context_ = nullptr;
}

scoped_refptr<const CssParserContext> Document::ElementSheetParserContext() {
  if (!element_sheet_parser_context_) {
    const Window* const window = ExecutionContextWindow();
    CssParserContext::Options options;
    // The parser's own tests have none, where the parts of some controls set
    // their styles all the same.
    if (const bindings::RuntimeFeatureSet* const features =
            bindings::PerIsolateData::FeaturesOf(v8::Isolate::GetCurrent())) {
      options.features = *features;
    }
    options.base_url = base_url_;
    options.referrer = InlineStyleReferrer();
    options.image_names = StyleImageNames();
    options.on_font_source = FontSourceCallback();
    options.animation_use = StyleAnimationUse();
    options.on_scroll_snapping = ScrollSnappingCallback();
    options.on_display_lock = DisplayLockCallback();
    options.is_html_document = IsHTMLDocument();
    options.is_secure_context = window && window->IsSecureContext();
    element_sheet_parser_context_ =
        base::MakeRefCounted<CssParserContext>(std::move(options));
  }
  return element_sheet_parser_context_;
}

PropertyRegistry& Document::EnsurePropertyRegistry() {
  if (!property_registry_) {
    property_registry_ = std::make_unique<PropertyRegistry>();
  }
  return *property_registry_;
}

namespace {

// NavigationControllerImpl::ShouldProtectUrlInNavigationApi().
bool ShouldProtectUrlInNavigationApi(FetchReferrerPolicy policy) {
  return policy == FetchReferrerPolicy::kNoReferrer ||
         policy == FetchReferrerPolicy::kOrigin;
}

}  // namespace

bool Document::ProtectsUrlInNavigationApi() const {
  return ShouldProtectUrlInNavigationApi(policy_container_referrer_policy_);
}

void Document::DidChangeReferrerPolicy() {
  // NavigationControllerImpl::DidChangeReferrerPolicy(): the entry that the
  // document is at keeps its URL from other documents' Navigation API entries
  // as the policy says, and the entries before it stay as they were.
  if (!window_ || &window_->GetDocument() != this) {
    return;
  }
  HistoryItem* const item = window_->MutableCurrentHistoryItem();
  if (!item) {
    return;
  }
  const bool protect = ShouldProtectUrlInNavigationApi(referrer_policy_);
  if (item->protect_url_in_navigation_api == protect) {
    return;
  }
  item->protect_url_in_navigation_api = protect;
  if (NavigationClient* const client = window_->GetNavigationClient()) {
    client->DidChangeProtectUrlInNavigationApi(protect);
  }
}

void Document::ParseAndSetReferrerPolicy(std::u16string_view policy,
                                         ReferrerPolicySource source) {
  FetchReferrerPolicy referrer_policy = FetchReferrerPolicy::kDefault;
  if (source == ReferrerPolicySource::kHttpHeader) {
    referrer_policy =
        FetchReferrerPolicyFromHeaderValue(base::UTF16ToUTF8(policy));
  } else {
    referrer_policy = FetchReferrerPolicyFromStringWithLegacyKeywords(policy);
  }
  if (referrer_policy != FetchReferrerPolicy::kDefault) {
    referrer_policy_ = referrer_policy;
    if (source == ReferrerPolicySource::kHttpHeader) {
      policy_container_referrer_policy_ = referrer_policy;
    }
    DidChangeReferrerPolicy();
    return;
  }
  // A header that names no policy leaves the document's, with no message.
  if (source == ReferrerPolicySource::kHttpHeader || !window_) {
    return;
  }
  const std::string reason =
      policy.find(',') != std::u16string_view::npos
          ? "A policy specified by a meta element must contain only one token."
          : base::StrCat(
                {"The value '", base::UTF16ToUTF8(policy),
                 "' is not one of 'always', 'default', 'never', "
                 "'origin-when-crossorigin', 'no-referrer', "
                 "'no-referrer-when-downgrade', 'origin', "
                 "'origin-when-cross-origin', 'same-origin', 'strict-origin', "
                 "'strict-origin-when-cross-origin', or 'unsafe-url'."});
  window_->AddConsoleMessage(
      ConsoleLevel::kError,
      base::StrCat({"Failed to set referrer policy: ", reason,
                    " The referrer policy has been left unchanged."}));
}

ResourceFetcher& Document::Fetcher() {
  if (!fetcher_) {
    fetcher_ = bindings::MakeGarbageCollected<ResourceFetcher>(*this);
  }
  return *fetcher_;
}

DocumentScriptRunner& Document::GetScriptRunner() {
  if (!script_runner_) {
    script_runner_ =
        bindings::MakeGarbageCollected<DocumentScriptRunner>(*this);
  }
  return *script_runner_;
}

bindings::ScriptWrappable* Document::CurrentScriptForBinding() const {
  if (current_script_stack_.empty()) {
    return nullptr;
  }
  // A script of a shadow tree is none, as Blink's
  // AsV8HTMLOrSVGScriptElement() gives it as it is read.
  Element* const script = current_script_stack_.back();
  return script && !script->IsInShadowTree() ? script : nullptr;
}

void Document::PushCurrentScript(Element* element) {
  current_script_stack_.push_back(element);
}

void Document::PopCurrentScript(Element* element) {
  CHECK_EQ(current_script_stack_.back(), element);
  current_script_stack_.pop_back();
}

void Document::DecrementLoadEventDelayCount() {
  CHECK_GT(load_event_delay_count_, 0);
  if (--load_event_delay_count_ == 0) {
    CheckLoadEventSoon();
  }
}

void Document::CheckLoadEventSoon() {
  // A timer of no delay on the DOM manipulation task source.
  WindowTasks* const tasks = window_ ? window_->GetTasks() : nullptr;
  if (load_event_check_pending_ || !tasks) {
    return;
  }
  load_event_check_pending_ = true;
  tasks->PostTask(TaskType::kDOMManipulation,
                  base::BindOnce(
                      [](const cppgc::WeakPersistent<Document>& document) {
                        if (!document) {
                          return;
                        }
                        document->load_event_check_pending_ = false;
                        document->CheckCompleted();
                      },
                      cppgc::WeakPersistent<Document>(this)));
}

void Document::DecrementLoadEventDelayCountAndCheckLoadEvent() {
  CHECK_GT(load_event_delay_count_, 0);
  if (--load_event_delay_count_ == 0) {
    CheckCompleted();
  }
}

void Document::RestoreScrollPosition() {
  // The entry of any other navigation has nothing to come back to.
  if (load_type_ == FrameLoadType::kBackForward ||
      load_type_ == FrameLoadType::kReload) {
    EnsureNavigationScroll().RestoreScrollPosition();
  }
}

// Upstream: third_party/blink/renderer/core/loader/frame_loader.cc
void Document::DidFinishNavigation() {
  if (sent_did_finish_load_ &&
      !(window_ && window_->Navigation()->HasNonDroppedOngoingNavigation())) {
    DidFinishLoadType();
  }
}

void Document::DidFinishLoadType() {
  if (navigation_scroll_) {
    navigation_scroll_->DidFinishLoading();
  }
  load_type_ = FrameLoadType::kStandard;
}

void Document::CheckDidFinishLoad() {
  // Past the load event, as after a navigation whose beforeunload has run
  // and which went nowhere.
  if (!LoadEventFinished() || !AllDescendantsAreComplete()) {
    return;
  }
  sent_did_finish_load_ = true;
  DidFinishNavigation();
}

void Document::SetLoadTiming(DocumentLoadTiming* timing) {
  load_timing_ = timing;
}

DocumentParser& Document::OpenForNavigation(DocumentParser::Client& client,
                                            DocumentParser::Kind kind) {
  DocumentParser& parser = ImplicitOpen(&client, kind);
  // A window that the document took over has its listeners still, which only
  // the last document has laid out for. Before the parser is there, the
  // document would look like one that has loaded.
  const VisualViewport* const visual_viewport =
      window_ ? window_->ExistingVisualViewport() : nullptr;
  if (window_ &&
      (window_->HasEventListeners(u"resize") ||
       (visual_viewport && visual_viewport->HasEventListeners(u"resize")))) {
    EnsureFrameScrolling().ResizeListenersChanged();
  }
  return parser;
}

DocumentParser& Document::ImplicitOpen(DocumentParser::Client* client,
                                       DocumentParser::Kind kind) {
  RemoveChildren();
  SetCompatibilityMode(CompatibilityMode::kNoQuirks);
  DetachParser();
  // Document::CreateParser(): a document that is not HTML has the XML
  // parser.
  if (!is_html_) {
    kind = DocumentParser::Kind::kXml;
  }
  parser_ = bindings::MakeGarbageCollected<DocumentParser>(*this, client, kind);
  // The parser may run scripts before this returns, so it is held here.
  const cppgc::Persistent<DocumentParser> parser = parser_.Get();
  parsing_state_ = ParsingState::kParsing;
  SetReadiness(Readiness::kLoading);
  if (load_event_progress_ != LoadEventProgress::kLoadEventInProgress &&
      !PageDismissalEventBeingDispatched()) {
    load_event_progress_ = LoadEventProgress::kLoadEventNotRun;
    stopped_loading_ = false;
  }
  return *parser;
}

MarkupPosition Document::EventHandlerPosition() const {
  return parser_ ? parser_->TextPosition() : MarkupPosition();
}

Window* Document::ExecutionContextWindow() const {
  if (window_) {
    return window_->LostFrame() ? nullptr : window_.Get();
  }
  return creator_.Get();
}

std::optional<MarkupPosition> Document::ParserPositionOutsideWrite() const {
  if (!parser_ || !parser_->IsScriptable() || IsInDocumentWrite()) {
    return std::nullopt;
  }
  return parser_->TextPosition();
}

std::optional<MarkupPosition> Document::ParsingLinePosition() const {
  if (!parser_ || !parser_->IsScriptable() || IsInDocumentWrite() ||
      !parser_->IsParsingAtLineNumber()) {
    return std::nullopt;
  }
  return parser_->TextPosition();
}

void Document::DetachParser() {
  if (DocumentParser* const parser = parser_.Release()) {
    parser->Detach();
  }
}

void Document::CancelParsing() {
  // An open() or write() right after a navigation starts does nothing, as
  // Firefox has it and Blink copies, so as not to cancel the navigation.
  if (parser_ && parser_->IsParsing()) {
    ignore_opens_and_writes_for_abort_ = true;
    parser_aborted_ = true;
  }
  DetachParser();
  parsing_state_ = ParsingState::kFinishedParsing;
  SetReadiness(Readiness::kComplete);
  // Its rendering begins no sooner, as Blink's does not: a document stopped
  // before its body never renders, and one stopped later waits on for what
  // still blocks it, but for the scripts and fonts whose fetches the stop
  // ends, which let it go as they fail.
  if (http_refresh_scheduler_) {
    http_refresh_scheduler_->Cancel();
  }
  if (load_event_progress_ < LoadEventProgress::kLoadEventCompleted) {
    load_event_progress_ = LoadEventProgress::kLoadEventCompleted;
  }
  DidFinishLoadType();
  // A navigation that starts, which aborts the document, takes the place of
  // the javascript: URLs that wait, as does window.stop().
  CancelPendingJavaScriptUrls();
}

void Document::FinishedParsing() {
  parsing_state_ = ParsingState::kInDOMContentLoaded;
  // DOMContentLoaded at the document, from the task that ends the parse, as
  // Blink dispatches it, which bubbles to the window.
  DocumentLoadTiming* const timing = load_timing_.Get();
  if (timing && timing->dom_content_loaded_event_start.is_null()) {
    timing->dom_content_loaded_event_start = base::TimeTicks::Now();
  }
  // DocumentXSLT's listener, which its xml-stylesheet processing
  // instruction added as the parser met it, before any of the page's: the
  // transform, which may put another document in its frame's place.
  if (window_) {
    DocumentXslt::DidFinishParsing(*this);
  }
  bindings::EventInit init;
  init.bubbles = true;
  Event* const event = Event::Create(u"DOMContentLoaded", init);
  event->SetTrusted(true);
  DispatchEvent(event);
  if (timing && timing->dom_content_loaded_event_end.is_null()) {
    timing->dom_content_loaded_event_end = base::TimeTicks::Now();
  }
  parsing_state_ = ParsingState::kFinishedParsing;
  v8::MicrotasksScope::PerformCheckpoint(v8::Isolate::GetCurrent());
  // FrameLoader::FinishedParsing(), for a document of a window: its layout
  // tree updates, so that an object or embed starts to load before the load
  // event can fire, then one that never had a body renders now, the fragment
  // of its URL indicates its target, then it may complete.
  if (window_) {
    if (!IsInitialEmptyDocument()) {
      UpdateStylesForLoads();
      UpdateViewportAfterParsing();
    }
    if (PluginUpdates* const plugin_updates = plugin_updates_.Get()) {
      plugin_updates->DidFinishParsing();
    }
    BeginLifecycleUpdatesIfRenderingReady();
    // Without a fragment, a target that one indicated during the parse goes.
    if (const GURL url(UrlForBinding()); url.has_ref() || css_target_) {
      EnsureNavigationScroll().ProcessFragmentOfNewDocument(url);
    }
    CheckCompleted();
  }
  // The parser has taken every preload that it would by now.
  if (fetcher_) {
    fetcher_->ClearSpeculativeMarkupPreloads();
  }
}

void Document::WillInsertBody() {
  // The fetches that wait for the body start.
  if (window_) {
    Fetcher().LoosenLoadThrottlingPolicy();
  }
  if (RenderBlockingResourceManager* const manager =
          render_blocking_resource_manager_.Get()) {
    manager->WillInsertDocumentBody();
  }
  BeginLifecycleUpdatesIfRenderingReady();
}

void Document::OnPrepareToStopParsing() {
  if (RenderBlockingResourceManager* const manager =
          render_blocking_resource_manager_.Get()) {
    manager->ClearPendingParsingElements();
  }
}

void Document::RenderBlockingResourceUnblocked() {
  if (Body()) {
    BeginLifecycleUpdatesIfRenderingReady();
  }
}

void Document::AddPendingBlockingSheet(Node& owner, PendingSheetType type) {
  RenderBlockingResourceManager* const manager =
      render_blocking_resource_manager_.Get();
  const bool is_render_blocking =
      manager && manager->AddPendingStylesheet(owner);
  if (type != PendingSheetType::kBlocking) {
    return;
  }
  ++pending_script_blocking_stylesheets_;
  // One in the body blocks the parser, which needs it for the style of what
  // follows, as HTMLDocumentParser::DidAddPendingParserBlockingStylesheet()
  // waits.
  if (!is_render_blocking) {
    ++pending_parser_blocking_stylesheets_;
    if (DocumentParser* const parser = parser_.Get()) {
      parser->DidAddPendingParserBlockingStylesheet();
    }
  }
}

void Document::RemovePendingBlockingSheet(Node& owner, PendingSheetType type) {
  RenderBlockingResourceManager* const manager =
      render_blocking_resource_manager_.Get();
  const bool was_render_blocking =
      manager && manager->RemovePendingStylesheet(owner);
  if (type != PendingSheetType::kBlocking) {
    return;
  }
  // As in Blink, a sheet that goes though it was never counted leaves a count
  // below zero, so that the next sheet holds back no script, or the parser for
  // good.
  if (!was_render_blocking && --pending_parser_blocking_stylesheets_ == 0) {
    if (DocumentParser* const parser = parser_.Get()) {
      parser->DidLoadAllPendingParserBlockingStylesheets();
    }
  }
  if (--pending_script_blocking_stylesheets_ != 0) {
    return;
  }
  // DidLoadAllScriptBlockingResources(): the scripts that wait for style
  // sheets run from a task of the networking task source.
  WindowTasks* const tasks = window_ ? window_->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  tasks->PostTask(
      TaskType::kNetworking,
      base::BindOnce(
          [](const cppgc::WeakPersistent<Document>& document) {
            if (!document || !document->IsScriptExecutionReady()) {
              return;
            }
            if (DocumentParser* const parser = document->parser_.Get()) {
              parser->ExecuteScriptsWaitingForResources();
            }
          },
          cppgc::WeakPersistent<Document>(this)));
}

bool Document::HaveRenderBlockingStylesheetsLoaded() const {
  return !render_blocking_resource_manager_ ||
         !render_blocking_resource_manager_->HasPendingStylesheets();
}

bool Document::HaveRenderBlockingResourcesLoaded() const {
  return !render_blocking_resource_manager_ ||
         !render_blocking_resource_manager_->HasRenderBlockingResources();
}

void Document::BeginLifecycleUpdatesIfRenderingReady() {
  if (!window_ || !HaveRenderBlockingResourcesLoaded()) {
    return;
  }
  rendering_has_begun_ = true;
  window_->BeginLifecycleUpdates();
  if (!paint_timing_) {
    paint_timing_ = bindings::MakeGarbageCollected<PaintTiming>(*this);
    paint_timing_->DidBeginRendering();
    EnsureLayoutShiftTracker();
    if (had_input_before_rendering_) {
      paint_timing_->NotifyInputEvent();
    }
  }
}

LayoutShiftTracker& Document::EnsureLayoutShiftTracker() {
  if (!layout_shift_tracker_) {
    layout_shift_tracker_ =
        bindings::MakeGarbageCollected<LayoutShiftTracker>(*this);
  }
  return *layout_shift_tracker_;
}

void Document::DidGetInput() {
  if (paint_timing_) {
    paint_timing_->NotifyInputEvent();
  } else {
    had_input_before_rendering_ = true;
  }
}

void Document::CheckCompleted() {
  // Document::ShouldComplete(), with what a Page's documents hold back: the
  // async and in-order scripts, and the frames under the document's that
  // still load (AllDescendantsAreComplete()).
  if (parsing_state_ != ParsingState::kFinishedParsing ||
      IsDelayingLoadEvent() || HasPendingJavaScriptUrls() ||
      load_event_progress_ == LoadEventProgress::kLoadEventInProgress ||
      !AllDescendantsAreComplete()) {
    return;
  }
  SetReadiness(Readiness::kComplete);
  const bool load_event_runs =
      load_event_progress_ == LoadEventProgress::kLoadEventNotRun;
  if (load_event_runs) {
    DispatchLoadEventAndFinalize();
  }
  // Again, for the frames that the load event's listeners started.
  CheckDidFinishLoad();
  // The refresh's delay starts once the load event has finished.
  if (window_ && http_refresh_scheduler_) {
    http_refresh_scheduler_->MaybeStartTimer();
  }
  // FrameLoader::DidFinishNavigation(): once a frame has loaded, its parent
  // checks whether all of its frames have, each time, so that one whose load
  // event ran before a frame under it started holds back no ancestor.
  if (window_) {
    if (Frame* const frame = window_->GetFrame()) {
      if (Frame* const parent = frame->Parent()) {
        // In the parent's own context, so that what its load event starts,
        // such as the top-level document's favicon, is the parent's.
        v8::Isolate* const isolate = v8::Isolate::GetCurrent();
        const v8::HandleScope handle_scope(isolate);
        v8::Local<v8::Context> parent_context;
        if (Window* const parent_window = parent->DomWindow();
            parent_window && parent_window->HasDocument() &&
            parent_window->HasContext() &&
            parent_window->ToV8(isolate)->GetCreationContext(isolate).ToLocal(
                &parent_context)) {
          const v8::Context::Scope context_scope(parent_context);
          parent_window->GetDocument().CheckCompleted();
        }
      }
    }
  }
}

bool Document::AllDescendantsAreComplete() const {
  Frame* const frame = window_ ? window_->GetFrame() : nullptr;
  if (!frame) {
    return true;
  }
  // FrameTree::TraverseNext() over the frame's descendants.
  std::vector<Frame*> pending;
  for (size_t index = frame->ChildCount(); index > 0; --index) {
    pending.push_back(frame->ChildAt(index - 1));
  }
  while (!pending.empty()) {
    Frame* const child = pending.back();
    pending.pop_back();
    if (child->IsLoading()) {
      return false;
    }
    for (size_t index = child->ChildCount(); index > 0; --index) {
      pending.push_back(child->ChildAt(index - 1));
    }
  }
  return true;
}

bool Document::HasViewportDependentMediaQueries() {
  if (!may_have_style_sheets_) {
    return false;
  }
  StyleEngine& engine = EnsureStyleEngineOfWindow();
  UpdateRulesOfShadowTrees(engine);
  return engine.MayHaveViewportDependentMediaQueries();
}

void Document::UpdateViewportAfterParsing() {
  const Frame* const frame = window_->GetFrame();
  const HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
  if (!owner || !MayUpdateLayoutTreeAtLoad()) {
    return;
  }
  const bool sizes_element = SizesElementOfFrame();
  if (!sizes_element && window_->HasHadFirstLayoutSize()) {
    return;
  }
  if (HasViewportDependentMediaQueries()) {
    if (sizes_element || window_->AwaitsFirstLayoutSize()) {
      owner->GetDocument().UpdateStyleAndLayout();
    } else {
      window_->SetHasHadFirstLayoutSizeInBlink();
    }
    return;
  }
  const bool awaits_size = window_->AwaitsFirstLayoutSize();
  const bool may_ask_for_container =
      may_have_style_sheets_ && style_engine_->MayHaveContainerRules();
  if (sizes_element || (!awaits_size && !may_ask_for_container)) {
    return;
  }
  UpdateStyleAndLayoutTree();
  if (!style_engine_ || !style_engine_->HadLayoutUpgradeInBlink()) {
    return;
  }
  if (awaits_size) {
    UpdateStyleAndLayout();
  } else {
    window_->SetHasHadFirstLayoutSizeInBlink();
  }
}

bool Document::SizesElementOfFrame() const {
  const Frame* const frame = window_->GetFrame();
  const HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
  return IsSVGDocument() && owner &&
         DynamicTo<LayoutEmbeddedObject>(owner->GetLayoutObject());
}

void Document::DispatchLoadEventAndFinalize() {
  load_event_progress_ = LoadEventProgress::kLoadEventInProgress;
  stopped_loading_ = true;
  // The parser goes, in case the load event's listeners write.
  DetachParser();
  if (run_before_load_event_) {
    std::move(run_before_load_event_).Run();
  }
  if (Window* const window = window_.Get()) {
    // LocalDOMWindow::DispatchLoadEvent(): load at the window, with the
    // document as its target, its times marked the first time.
    bindings::EventInit init;
    Event* const event = Event::Create(u"load", init);
    event->SetTrusted(true);
    DocumentLoadTiming* const timing = load_timing_.Get();
    if (timing && timing->load_event_start.is_null()) {
      timing->load_event_start = base::TimeTicks::Now();
      window->DispatchEventWithTarget(event, this);
      timing->load_event_end = base::TimeTicks::Now();
    } else {
      window->DispatchEventWithTarget(event, this);
    }
    // Then, while the window has its frame, the navigation's entry for the
    // observers of its type, and the load event of the element that holds
    // the window's frame, which only that element gets.
    if (Frame* const frame = window->GetFrame()) {
      window->Performance()->NotifyNavigationTimingToObservers();
      if (HTMLFrameOwnerElement* const owner = frame->Owner()) {
        owner->DispatchLoad();
      }
    }
    // LocalDOMWindow::DispatchLoadAndPageshowEvents(): pageshow right after
    // load, at the window with the document as its target.
    window->DispatchEventWithTarget(
        PageTransitionEvent::CreateTrusted(u"pageshow", /*persisted=*/false),
        this);
    // The layout after the load event, while the window still has its frame,
    // which attaches what its listeners inserted.
    if (window->GetFrame()) {
      UpdateStylesForLoads();
      if (window->AwaitsFirstLayoutSize() ||
          (frame_scrolling_ && frame_scrolling_->AwaitsResize()) ||
          (navigation_scroll_ && navigation_scroll_->AwaitsLayout() &&
           HaveRenderBlockingResourcesLoaded())) {
        // What waits to scroll does so before the first frame then, and what
        // listens for a new size hears of one that the load event's listeners
        // gave.
        UpdateStyleAndLayout();
      }
    }
    if (PluginUpdates* const plugin_updates = plugin_updates_.Get();
        plugin_updates && window->GetFrame()) {
      plugin_updates->DidDispatchLoadEvent();
    }
  }
  load_event_progress_ = LoadEventProgress::kLoadEventCompleted;
  if (fonts_ && IsCurrentDocumentOfItsWindow()) {
    fonts_->DidLayout();
  }
  load_event_dispatched_ = true;
  if (paint_timing_) {
    paint_timing_->DidDispatchLoadEvent();
  }
  if (window_ && !did_dispatch_load_event_.is_null()) {
    did_dispatch_load_event_.Run();
  }
}

void Document::UpdateFaviconURL() {
  // Blink sends no list while the document parses, document.open()'s parse
  // too, and Chrome's ContentFaviconDriver takes none before the load event
  // has been dispatched, which a load that stopped never tells it of.
  if (load_event_dispatched_ &&
      parsing_state_ == ParsingState::kFinishedParsing &&
      !update_favicon_url_.is_null()) {
    update_favicon_url_.Run();
  }
}

namespace {

// Node::RemoveAllEventListenersRecursively(): in place, as removing a listener
// runs no script and changes no tree, with shadow trees too.
void RemoveListenersOfShadowIncludingDescendants(Node& root) {
  for (Node* node = &root; node; node = node->NextInTree(&root)) {
    node->RemoveAllEventListeners();
    if (node->IsElementNode()) {
      if (ShadowRoot* const shadow_root =
              static_cast<Element*>(node)->GetShadowRoot()) {
        RemoveListenersOfShadowIncludingDescendants(*shadow_root);
      }
    }
  }
}

}  // namespace

void Document::RemoveAllEventListenersRecursively() {
  {
    const ScriptForbiddenScope forbid_script;
    RemoveListenersOfShadowIncludingDescendants(*this);
  }
  if (window_) {
    window_->RemoveAllEventListeners();
  }
}

Document* Document::Open(const std::u16string& type,
                         const std::u16string& replace,
                         bindings::ExceptionState& exception_state) {
  // The type is ignored, and "replace" only counted, as in Blink.
  Open(Window::Entered(), exception_state);
  return this;
}

Window* Document::Open(const std::u16string& url,
                       const std::u16string& name,
                       const std::u16string& features,
                       bindings::ExceptionState& exception_state) {
  if (!window_) {
    exception_state.ThrowDOMException("InvalidAccessError",
                                      "The document has no window associated.");
    return nullptr;
  }
  return window_->Open(url, name, features, exception_state);
}

void Document::Open(Window* entered_window,
                    bindings::ExceptionState& exception_state) {
  if (!is_html_) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "Only HTML documents support open().");
    return;
  }
  if (throw_on_dynamic_markup_insertion_count_) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "Custom Element constructor should not use open().");
    return;
  }
  if (entered_window && !entered_window->HasContext()) {
    return;
  }
  // The document's origin must be the entered window's, as a frame's parent
  // has it when it opens the frame's document.
  if (entered_window && window_ &&
      !window_->GetSecurityOrigin().IsSameOriginWith(
          entered_window->GetSecurityOrigin())) {
    exception_state.ThrowDOMException(
        "SecurityError", "Can only call open() on same-origin documents.");
    return;
  }
  // A parser that runs a script it reached keeps the document.
  if (parser_ && parser_->IsParsing() && parser_->IsExecutingScript()) {
    return;
  }
  if (ignore_opens_during_unload_count_ || ignore_opens_and_writes_for_abort_) {
    return;
  }
  // A document of a window takes the entered window's URL, without its
  // fragment if that is another window, and its cookie URL then, while it is
  // its window's document and the window has its frame, as Blink's document
  // has its window only until it shuts down, so not the document of a
  // removed frame, of a window that a navigation replaced, or of a frame
  // under a document that a navigation replaced.
  if (window_ && entered_window && entered_window->Document() &&
      IsCurrentDocumentOfItsWindow() && window_->GetFrame()) {
    GURL url(entered_window->Document()->UrlForBinding());
    if (entered_window != window_) {
      cookie_url_ = entered_window->Document()->CookieUrl();
      if (url.has_ref()) {
        GURL::Replacements replacements;
        replacements.ClearRef();
        url = url.ReplaceComponents(replacements);
      }
    }
    const std::u16string spec = base::UTF8ToUTF16(url.possibly_invalid_spec());
    // Not for an about:srcdoc opener, whose frame's content its URL is not.
    if (!url.IsAboutSrcdoc()) {
      if (spec != url_) {
        SetUrlKeepingOrigin(spec);
      }
      // Document::SetURL() gives a document of no URL about:blank, though that
      // is what it reports already, even where the opener has none either.
      url_is_null_ = false;
      url_given_ = true;
    }
    // DidOpenDocumentInputStream(): the browser takes what the opener gave
    // the document.
    if (entered_window != window_) {
      if (NavigationClient* const client = window_->GetNavigationClient()) {
        client->DidOpenDocument(*entered_window);
      }
      // Its window takes the entered window's SecurityOrigin, which the two
      // then share, so that a domain that document.domain sets on one is the
      // other's too, unless DocumentOpenOriginAliasRemoval is on, as it is
      // not in Chrome 157.
      if (!bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
               ->features()
               .IsEnabled(
                   bindings::RuntimeFeature::kDocumentOpenOriginAliasRemoval)) {
        AliasOriginOf(entered_window->GetDocument());
      }
    }
  }
  Open();
}

void Document::Open() {
  // A navigation that a document started and that waits for its response,
  // or a refresh due now, stops, with the document's loading, as
  // FrameLoader::StopAllLoaders() has it, unless an unload event is being
  // dispatched. Canceling form submissions, and the unload of child frames,
  // come with the forms and frames that a page cannot have yet.
  NavigationClient* const navigation =
      window_ ? window_->GetNavigationClient() : nullptr;
  if (navigation &&
      (navigation->HasProvisionalNavigation() ||
       (http_refresh_scheduler_ &&
        http_refresh_scheduler_->IsScheduledWithin(base::TimeDelta()))) &&
      !PageDismissalEventBeingDispatched()) {
    navigation->StopAllLoaders(/*reopens=*/true);
  }
  // The javascript: URLs that wait run no more, nor a form submission planned
  // for the frame.
  CancelPendingJavaScriptUrls();
  if (window_ && window_->GetFrame()) {
    window_->CancelFormSubmission();
  }
  // Every listener of the document's nodes and its window goes, then a
  // script-created parser loads the document anew.
  RemoveAllEventListenersRecursively();
  ImplicitOpen(nullptr);
  // Calling document.open() counts as committing the first real document
  // load, so a frame's document that a script opens holds back its parent's
  // load until its own.
  initial_empty_ = false;
  opened_ = true;
}

std::optional<uint64_t> Document::AddPendingJavaScriptUrl(
    std::u16string source) {
  pending_javascript_urls_.push_back(std::move(source));
  if (javascript_url_task_posted_) {
    return std::nullopt;
  }
  javascript_url_task_posted_ = true;
  return ++javascript_url_task_;
}

std::optional<std::vector<std::u16string>> Document::TakePendingJavaScriptUrls(
    uint64_t task) {
  if (!javascript_url_task_posted_ || task != javascript_url_task_) {
    return std::nullopt;
  }
  javascript_url_task_posted_ = false;
  return std::exchange(pending_javascript_urls_, {});
}

void Document::CancelPendingJavaScriptUrls() {
  pending_javascript_urls_.clear();
  javascript_url_task_posted_ = false;
}

void Document::Close(bindings::ExceptionState& exception_state) {
  if (!is_html_) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "Only HTML documents support close().");
    return;
  }
  if (throw_on_dynamic_markup_insertion_count_) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "Custom Element constructor should not use close().");
    return;
  }
  Close();
}

void Document::Close() {
  // Nothing without a script-created parser that is parsing.
  if (!parser_ || !parser_->WasCreatedByScript() || !parser_->IsParsing()) {
    return;
  }
  // The explicit end of the parser's input.
  const cppgc::Persistent<DocumentParser> parser = parser_.Get();
  parser->Finish();
  if (!parser_ || !parser_->IsParsing()) {
    SetReadiness(Readiness::kComplete);
  }
  CheckCompleted();
}

void Document::SetContent(const std::u16string& content,
                          const StreamingSanitizer* sanitizer) {
  // Only once the document is ready for it.
  if (parser_ && parser_->IsParsing() && parser_->IsExecutingScript()) {
    return;
  }
  if (ignore_opens_during_unload_count_) {
    return;
  }
  content_sanitizer_ = sanitizer;
  Open();
  if (const cppgc::Persistent<DocumentParser> parser = parser_.Get()) {
    parser->Insert(content);
  }
  Close();
  if (sanitizer) {
    sanitizer->DidParseDocument(*this);
  }
  content_sanitizer_ = nullptr;
}

namespace {

// Blink's Document::Write(), steps 1 to 4: the strings as one, which, unless
// each was a TrustedHTML, Trusted Types hold as the sink `sink` of Document;
// nothing once that threw.
std::optional<std::u16string> WrittenString(
    const std::vector<bindings::TrustedString>& text,
    ExecutionContext* context,
    std::string_view sink,
    bindings::ExceptionState& exception_state) {
  std::u16string string;
  bool is_trusted = true;
  for (const bindings::TrustedString& piece : text) {
    string += piece.value;
    is_trusted = is_trusted && piece.is_trusted;
  }
  if (is_trusted) {
    return string;
  }
  std::u16string compliant;
  const std::u16string& checked = TrustedTypesCheckForHTML(
      string, context, "Document", sink, compliant, exception_state);
  if (exception_state.HadException()) {
    return std::nullopt;
  }
  return &checked == &string ? std::move(string) : std::move(compliant);
}

}  // namespace

void Document::Write(const std::vector<bindings::TrustedString>& text,
                     bindings::ExceptionState& exception_state) {
  std::optional<std::u16string> string = WrittenString(
      text, TrustedTypesContextOf(*this), "write", exception_state);
  if (!string) {
    return;
  }
  Write(*string, Window::Entered(), exception_state);
}

void Document::Writeln(const std::vector<bindings::TrustedString>& text,
                       bindings::ExceptionState& exception_state) {
  std::optional<std::u16string> string = WrittenString(
      text, TrustedTypesContextOf(*this), "writeln", exception_state);
  if (!string) {
    return;
  }
  // Step 5, after the default policy, which may see the string.
  *string += u'\n';
  Write(*string, Window::Entered(), exception_state);
}

void Document::Write(const std::u16string& text,
                     Window* entered_window,
                     bindings::ExceptionState& exception_state) {
  if (!is_html_) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "Only HTML documents support write().");
    return;
  }
  if (throw_on_dynamic_markup_insertion_count_) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "Custom Element constructor should not use write().");
    return;
  }
  if (entered_window && !entered_window->HasContext()) {
    return;
  }
  if (entered_window && window_ &&
      !window_->GetSecurityOrigin().IsSameOriginWith(
          entered_window->GetSecurityOrigin())) {
    exception_state.ThrowDOMException(
        "SecurityError", "Can only call write() on same-origin documents.");
    return;
  }
  if (ignore_opens_and_writes_for_abort_) {
    return;
  }
  // Writes nested deeper than Blink's 21 do nothing, nor do the writes
  // within them once one has been too deep.
  const NestingLevelIncrementer nesting_level(write_recursion_depth_);
  write_recursion_is_too_deep_ =
      (write_recursion_depth_ > 1 && write_recursion_is_too_deep_) ||
      write_recursion_depth_ > kMaxWriteRecursionDepth;
  if (write_recursion_is_too_deep_) {
    return;
  }
  if (!parser_ || !parser_->HasInsertionPoint()) {
    if (ignore_destructive_write_count_) {
      if (window_) {
        window_->AddConsoleMessage(
            ConsoleLevel::kWarning,
            "Failed to execute 'write' on 'Document': It isn't possible to "
            "write into a document from an asynchronously-loaded external "
            "script unless it is explicitly opened.");
      }
      return;
    }
    if (ignore_opens_during_unload_count_) {
      return;
    }
    Open(entered_window, exception_state);
    if (exception_state.HadException()) {
      return;
    }
  }
  if (!parser_) {
    return;
  }
  const cppgc::Persistent<DocumentParser> parser = parser_.Get();
  parser->Insert(text);
}

Node* EventTargetNodeForDocument(const Document& document) {
  Node* node = document.FocusedElement();
  if (!node && document.IsHTMLDocument()) {
    node = document.Body();
  }
  return node ? node : document.DocumentElement();
}

}  // namespace mitto
