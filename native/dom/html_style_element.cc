// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. All rights reserved.
//           (C) 2007 Rob Buis (buis@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. ALl rights reserved.
// Copyright (C) 2006, 2007 Rob Buis
// Copyright (C) 2008 Apple, Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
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

#include "mitto/dom/html_style_element.h"

#include <string_view>

#include "base/functional/bind.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_style_element.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/event.h"
#include "mitto/dom/media_list.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

void FireSimpleEvent(EventTarget& target, const std::u16string& type) {
  bindings::EventInit init;
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  target.DispatchEvent(event);
}

}  // namespace

// static
HTMLStyleElement* HTMLStyleElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLStyleElement>(document);
}

HTMLStyleElement::HTMLStyleElement(Document& document)
    : HTMLElement(document, u"style") {}

HTMLStyleElement::~HTMLStyleElement() = default;

const bindings::WrapperTypeInfo* HTMLStyleElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLStyleElement::kWrapperTypeInfo;
}

void HTMLStyleElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(sheet_);
  HTMLElement::Trace(visitor);
}

bool HTMLStyleElement::Disabled() const {
  return sheet_ && sheet_->Disabled();
}

void HTMLStyleElement::SetDisabled(bool disabled) {
  if (sheet_) {
    sheet_->SetDisabled(disabled);
  }
}

void HTMLStyleElement::SetCreatedByParser() {
  created_by_parser_ = true;
  has_finished_parsing_children_ = false;
  start_position_ = GetDocument().ParserPositionOutsideWrite();
}

void HTMLStyleElement::SetCreatedByXmlParser() {
  has_finished_parsing_children_ = false;
  start_position_ = GetDocument().ParserPositionOutsideWrite();
}

void HTMLStyleElement::FinishParsingChildren() {
  const ProcessingResult result = Process();
  has_finished_parsing_children_ = true;
  if (result == ProcessingResult::kFatalError) {
    ScheduleEvent(/*loaded=*/false);
  }
}

Node::InsertionNotificationRequest HTMLStyleElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);
  if (IsConnected()) {
    GetDocument().DidChangeStyleSheetCandidates(TreeRoot());
    // StyleElement::ProcessStyleSheet(): one the parser makes waits for the
    // end of its text.
    if (has_finished_parsing_children_) {
      ProcessAndNotify();
    }
  }
  return InsertionNotificationRequest::kInsertionDone;
}

void HTMLStyleElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  if (insertion_point.IsConnected()) {
    GetDocument().DidChangeStyleSheetCandidates(
        IsInShadowTree() ? TreeRoot() : insertion_point.TreeRoot());
    if (sheet_) {
      ClearSheet();
    }
  }
}

void HTMLStyleElement::ChildrenChanged(ChildrenChangeType type,
                                       Node& child,
                                       bool by_parser) {
  HTMLElement::ChildrenChanged(type, child, by_parser);
  if (has_finished_parsing_children_) {
    ProcessAndNotify();
  }
}

void HTMLStyleElement::AttributeChanged(const QualifiedName& name,
                                        const std::u16string* old_value,
                                        const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"title") {
    if (sheet_ && IsInDocumentTree()) {
      sheet_->SetTitle(new_value ? *new_value : std::u16string());
    }
  } else if (name.local_name == u"media") {
    // StyleElement::MediaAttributeChanged(), which fetches nothing.
    if (sheet_ && IsConnected() &&
        GetDocument().IsCurrentDocumentOfItsWindow()) {
      sheet_->SetMediaQueries(
          ParseMediaText(new_value ? *new_value : std::u16string()));
    }
  } else if (name.local_name == u"type") {
    // StyleElement::ChildrenChanged().
    if (has_finished_parsing_children_) {
      Process();
    }
  } else if (name.local_name == u"blocking") {
    // BlockingAttributeChanged(): a sheet that a script inserted, and that
    // no longer asks to block rendering, blocks nothing more.
    if (pending_sheet_type_ ==
            Document::PendingSheetType::kDynamicRenderBlocking &&
        !IsPotentiallyRenderBlocking()) {
      GetDocument().RemovePendingBlockingSheet(*this, pending_sheet_type_);
      pending_sheet_type_ = Document::PendingSheetType::kNonBlocking;
    }
  }
}

void HTMLStyleElement::ProcessAndNotify() {
  if (Process() == ProcessingResult::kFatalError) {
    ScheduleEvent(/*loaded=*/false);
  }
}

bool HTMLStyleElement::AllowInlineStyle(ContentSecurityPolicy& csp,
                                        const std::u16string& text) {
  ContentSecurityPolicy::ContextLocation location;
  if (start_position_) {
    location = {.url = GetDocument().url(),
                .line = start_position_->line + 1,
                .column = start_position_->column + 1};
  }
  return csp.AllowInline(ContentSecurityPolicy::InlineType::kStyle, this, text,
                         Nonce(), location);
}

HTMLStyleElement::ProcessingResult HTMLStyleElement::Process() {
  if (!IsConnected()) {
    return ProcessingResult::kSuccessful;
  }
  // StyleElement::CreateSheetOrModule(). A Page has no declarative CSS
  // modules, which Chrome 157 does not enable, so the policies check only
  // its text as style, whatever its type. CSP is bypassed for style elements
  // in user agent shadow DOM, of which a Page has none. A document of no
  // execution context, such as one whose window has gone on to another or
  // been closed, has no policies to ask and refuses it.
  const std::u16string* type = FindAttribute(u"type");
  const bool is_css = !type || type->empty() ||
                      base::EqualsCaseInsensitiveASCII(*type, u"text/css");
  Window* const context = GetDocument().ExecutionContextWindow();
  ContentSecurityPolicy* const csp =
      context ? context->GetContentSecurityPolicy() : nullptr;
  const bool asks_policies = csp && !csp->GetParsedPolicies().empty();
  // A sheet of another type that no policy checks reads none of its text.
  std::u16string text;
  if (is_css || asks_policies) {
    text = ChildTextContent();
  }
  const bool passes_content_security_policy_checks =
      context && (!asks_policies || AllowInlineStyle(*csp, text));
  if (sheet_) {
    ClearSheet();
  }
  if (!passes_content_security_policy_checks || !is_css) {
    return passes_content_security_policy_checks
               ? ProcessingResult::kSuccessful
               : ProcessingResult::kFatalError;
  }
  Document& document = GetDocument();
  const std::u16string* media = FindAttribute(u"media");
  const bool media_matches = !media || MediaAttributeMatches(document, *media);
  // ComputePendingSheetTypeAndRenderBlockingBehavior(), as a link's sheet
  // has it. A document of no window, as DOMParser's, has no scripts or
  // rendering to hold back, and its parser goes on past a sheet whose import
  // waits, as in Chrome.
  Document::PendingSheetType sheet_type =
      Document::PendingSheetType::kNonBlocking;
  bool render_blocking = false;
  if (media_matches && document.DefaultView()) {
    if (created_by_parser_) {
      HTMLElement* const body = document.Body();
      sheet_type = Document::PendingSheetType::kBlocking;
      render_blocking = !body || !body->IsInclusiveAncestorOf(*this);
    } else if (IsPotentiallyRenderBlocking()) {
      sheet_type = Document::PendingSheetType::kDynamicRenderBlocking;
      render_blocking = true;
    }
  }
  pending_sheet_type_ = sheet_type;
  // StyleEngine::CreateSheet(): the sheet counts as pending before it
  // parses, and its imports resolve against the document's URL and go with
  // the document's referrer and encoding.
  loading_ = true;
  if (sheet_type != Document::PendingSheetType::kNonBlocking) {
    document.AddPendingBlockingSheet(*this, sheet_type);
  }
  auto* const contents = bindings::MakeGarbageCollected<StyleSheetContents>(
      document, document.BaseUrl(), GURL(), StyleSheetReferrer(),
      document.Encoding(), this, nullptr);
  sheet_ = bindings::MakeGarbageCollected<CSSStyleSheet>(*contents, *this);
  contents->SetRenderBlocking(render_blocking);
  contents->ParseAuthorStyleSheet(text);
  contents->SetInlineStyleSheet(
      document.GetInlineStyleSheetCache().Share(*contents, text));
  const std::u16string* const title = FindAttribute(u"title");
  if (title && !title->empty() && !IsInShadowTree()) {
    sheet_->SetTitle(*title);
    document.SetPreferredStyleSheetSetNameIfNotSet(*title);
  }
  if (media) {
    sheet_->SetMediaQueries(ParseMediaText(*media));
  }
  loading_ = false;
  contents->CheckLoaded();
  return ProcessingResult::kSuccessful;
}

void HTMLStyleElement::ClearSheet() {
  if (sheet_->Contents().IsLoading()) {
    if (pending_sheet_type_ != Document::PendingSheetType::kNonBlocking &&
        pending_sheet_type_ != Document::PendingSheetType::kNone) {
      GetDocument().RemovePendingBlockingSheet(*this, pending_sheet_type_);
    }
    pending_sheet_type_ = Document::PendingSheetType::kNone;
  }
  CSSStyleSheet* const sheet = sheet_.Get();
  sheet_ = nullptr;
  sheet->ClearOwnerNode();
}

bool HTMLStyleElement::IsLoading() const {
  return loading_ || (sheet_ && sheet_->Contents().IsLoading());
}

bool HTMLStyleElement::IsPotentiallyRenderBlocking() const {
  if (const std::u16string* blocking = FindAttribute(u"blocking")) {
    for (const std::u16string_view token :
         base::SplitStringPiece(*blocking, u" \t\n\f\r", base::KEEP_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY)) {
      if (token == u"render") {
        return true;
      }
    }
  }
  return created_by_parser_;
}

bool HTMLStyleElement::SheetLoaded(bool error) {
  // StyleElement::SheetLoaded(), then the element's events.
  if (IsLoading()) {
    return false;
  }
  if (pending_sheet_type_ != Document::PendingSheetType::kNonBlocking &&
      pending_sheet_type_ != Document::PendingSheetType::kNone) {
    GetDocument().RemovePendingBlockingSheet(*this, pending_sheet_type_);
  }
  pending_sheet_type_ = Document::PendingSheetType::kNone;
  GetDocument().DidChangeStyleSheets(TreeRoot());
  ScheduleEvent(/*loaded=*/!error);
  return true;
}

void HTMLStyleElement::SetToPendingState() {
  pending_sheet_type_ = Document::PendingSheetType::kBlocking;
  GetDocument().AddPendingBlockingSheet(*this, pending_sheet_type_);
}

void HTMLStyleElement::DidLoadImportOfCopy() {
  GetDocument().DidChangeStyleSheets(TreeRoot());
}

void HTMLStyleElement::ScheduleEvent(bool loaded) {
  Document& document = GetDocument();
  // The old document of a window that a navigation has replaced fires
  // nothing. One of no window, as DOMImplementation and DOMParser make,
  // fires from the tasks of the window whose script made it, as Blink's
  // Document::GetTaskRunner() takes its execution context's.
  Window* const window = document.DefaultView();
  if (window &&
      (!window->HasContext() || &window->GetDocument() != &document)) {
    return;
  }
  WindowTasks* const tasks = document.GetTasks();
  if (!tasks) {
    return;
  }
  // From the networking task source, so that the sheet applies before the
  // next script loads, holding a window's load event back until it fires.
  const bool delays_load_event = window != nullptr;
  if (delays_load_event) {
    document.IncrementLoadEventDelayCount();
  }
  tasks->PostTask(
      TaskType::kNetworking,
      base::BindOnce(
          [](const cppgc::Persistent<HTMLStyleElement>& style,
             const cppgc::WeakPersistent<Document>& document, bool loaded,
             bool delays_load_event) {
            FireSimpleEvent(*style, loaded ? u"load" : u"error");
            if (delays_load_event && document) {
              document->DecrementLoadEventDelayCountAndCheckLoadEvent();
            }
          },
          cppgc::Persistent<HTMLStyleElement>(this),
          cppgc::WeakPersistent<Document>(&document), loaded,
          delays_load_event));
}

}  // namespace mitto
