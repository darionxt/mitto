// Copyright (C) 2010 Google, Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2022 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2000 Peter Kelly (pmk@post.com)
// Copyright (C) 2005, 2006, 2008, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Holger Hans Peter Freyther
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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

#include "mitto/dom/document_parser.h"

#include <algorithm>
#include <utility>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ref.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/timer/elapsed_timer.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_kinds.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/html_preload_scanner.h"
#include "mitto/dom/html_script_element.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/libxml_tree_builder.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/script_element_base.h"
#include "mitto/dom/script_loader.h"
#include "mitto/dom/text.h"
#include "mitto/dom/transform_source.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/dom/xml_tree_builder.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

namespace mitto {
namespace {

// HTMLDocumentParser's timed budget: 10 milliseconds for each of the first
// six yields, and 500 after them, as Chrome has it off Android.
constexpr int kNumYieldsWithDefaultBudget = 6;
constexpr base::TimeDelta kDefaultParserBudget = base::Milliseconds(10);
constexpr base::TimeDelta kLongParserBudget = base::Milliseconds(500);

// The HTML Standard's perform a microtask checkpoint, as Blink's event loop
// performs one before the parser prepares a script.
void PerformMicrotaskCheckpoint() {
  v8::MicrotasksScope::PerformCheckpoint(v8::Isolate::GetCurrent());
}

bool IsFeatureEnabled(bindings::RuntimeFeature feature) {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return features && features->IsEnabled(feature);
}

using HeldParser = cppgc::Persistent<DocumentParser>;
using WeakParser = cppgc::WeakPersistent<DocumentParser>;

// HeapDeque::TakeFirst().
PendingScript* TakeFirst(HeapVector<PendingScript>& scripts) {
  PendingScript* const first = scripts[0];
  bool taken = false;
  scripts.EraseIf(
      [&taken](PendingScript*) { return !std::exchange(taken, true); });
  return first;
}

}  // namespace

// The budget of a pump that may yield: since when it parses, for how long,
// whether it looks at the clock after the next token, whether the document
// had a body as that token began, which it waits for, and whether it found
// the budget run out.
struct DocumentParser::PumpBudget {
  const base::ElapsedTimer timer;
  base::TimeDelta budget;
  bool check_after_next_token = false;
  bool body_before_next_token = false;
  bool should_yield = false;
};

// A counter that is one higher while the scope lasts, as Blink's
// ShouldCompleteScope, EndIfDelayedForbiddenScope and NestingLevelIncrementer
// keep theirs.
class DocumentParser::ScopedCounter {
 public:
  explicit ScopedCounter(int& counter) : counter_(counter) { ++*counter_; }
  ScopedCounter(const ScopedCounter&) = delete;
  ScopedCounter& operator=(const ScopedCounter&) = delete;
  ~ScopedCounter() { --*counter_; }

 private:
  const raw_ref<int> counter_;
};

// Blink's InsertionPointRecord: an insertion point just before the next input
// character while the scope lasts, and the one before after it.
class DocumentParser::InsertionPointRecord {
 public:
  explicit InsertionPointRecord(HtmlDocumentParser& tree) : tree_(tree) {
    tree_->PushInsertionPoint();
  }
  InsertionPointRecord(const InsertionPointRecord&) = delete;
  InsertionPointRecord& operator=(const InsertionPointRecord&) = delete;
  ~InsertionPointRecord() { tree_->PopInsertionPoint(); }

 private:
  const raw_ref<HtmlDocumentParser> tree_;
};

DocumentParser::DocumentParser(Document& document, Client* client, Kind kind)
    : document_(&document),
      kind_(kind),
      client_(client),
      created_by_script_(!client),
      references_(
          bindings::MakeGarbageCollected<HtmlTreeBuilderReferences>(document)),
      tree_(std::make_unique<HtmlDocumentParser>(document, references_.Get())) {
  // XMLDocumentParserRs's script runner exists only for a document of a
  // frame, and a document of no window marks its scripts already started.
  if (kind_ == Kind::kXml) {
    // Document::CreateParser(): the Rust xml crate's reader with
    // XMLParsingRust, or with XMLRustForNonXslt for a document of no frame or
    // an SVG document, and libxml2 for any other.
    const bool no_window = !document.DefaultView();
    if (IsFeatureEnabled(bindings::RuntimeFeature::kXMLParsingRust) ||
        (IsFeatureEnabled(bindings::RuntimeFeature::kXMLRustForNonXslt) &&
         (no_window || document.ContentType() == u"image/svg+xml"))) {
      xml_ = std::make_unique<XmlTreeBuilder>(
          *references_, /*scripts_already_started=*/no_window);
    } else {
      xml_ = std::make_unique<LibxmlTreeBuilder>(
          *references_, /*scripts_already_started=*/no_window);
    }
  }
  // The tree stops after the token that added a style sheet that blocks the
  // parser, which owns it, or that stopped the parser, as a custom element's
  // callback that calls document.open() does, as Blink's pump checks
  // IsStopped() after each token, and after the token that follows a script
  // once the pump's budget has run out.
  tree_->SetShouldPause(base::BindRepeating(
      [](DocumentParser* parser) {
        return parser->added_pending_parser_blocking_stylesheet_ ||
               parser->IsStopped() || parser->ShouldYieldAfterToken();
      },
      base::Unretained(this)));
}

DocumentParser::~DocumentParser() = default;

void DocumentParser::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(json_pre_);
  visitor->Trace(image_resource_);
  visitor->Trace(references_);
  visitor->Trace(parser_blocking_script_);
  visitor->Trace(scripts_after_parsing_);
}

MarkupPosition DocumentParser::TextPosition() const {
  return xml_ ? xml_->TextPosition() : tree_->TextPosition();
}

void DocumentParser::DidReceiveData() {
  // HTMLDocumentParser::Append() and FinishAppend(): the parser takes what
  // came from a task, as Chrome's ProcessHtmlDataImmediately is off. While it
  // waits for a script or a style sheet, what came goes into its input now,
  // where the preload scanner reads it.
  if (IsStopped()) {
    return;
  }
  if (IsPaused() && client_ && !InPumpSession()) {
    while (!IsStopped() && IsPaused() && client_->FeedParser()) {
    }
  }
  // XMLDocumentParser::Append(): the XML parser parses each piece as it
  // comes, and so does its end, which may run its scripts and end the parse.
  // While it waits for a script, what came is its pending source, which it
  // parses once the script has run; within a pump or a script that it runs,
  // what came waits for the pump on the stack, or the one after the script.
  if (xml_) {
    if (!IsStopped() && !IsPaused() && !InPumpSession() &&
        !IsExecutingScript()) {
      const HeldParser protect(this);
      const ScopedCounter should_complete(should_complete_);
      PumpTokenizerIfPossible();
    }
    return;
  }
  // A parser forced to be synchronous takes it at once.
  if (force_synchronous_ && !InPumpSession()) {
    PumpTokenizerIfPossible();
    return;
  }
  SchedulePumpTokenizer();
}

void DocumentParser::AppendBytes(const std::string& bytes) {
  if (IsDetached()) {
    return;
  }
  if (kind_ == Kind::kText && !started_) {
    started_ = true;
    tree_->StartTextDocument();
    return;
  }
  if (kind_ != Kind::kImage) {
    return;
  }
  if (!image_resource_) {
    started_ = true;
    image_resource_ = bindings::MakeGarbageCollected<Resource>(
        ResourceType::kImage, GURL(document_->UrlForBinding()),
        FetchMode::kNoCors, FetchCredentialsMode::kOmit);
    BuildImageDocument(*document_, *image_resource_);
    if (IsStopped()) {
      return;
    }
    // The response's type and URL; an image takes no notice of its status.
    FetchResponseHead head;
    head.url = base::UTF16ToUTF8(document_->UrlForBinding());
    head.unencoded_digests = std::move(image_unencoded_digests_);
    image_resource_->ResponseReceived(
        std::move(head), base::UTF16ToUTF8(document_->ContentType()));
  }
  // Nothing more goes to an image that has failed to decode.
  if (image_resource_->GetStatus() != ResourceStatus::kDecodeError) {
    image_resource_->AppendData(bytes);
  }
}

void DocumentParser::AppendData(std::u16string_view text) {
  if (IsDetached()) {
    return;
  }
  switch (kind_) {
    case Kind::kHtml:
      // HTMLDocumentParser::Append(): the preload scanner takes each piece
      // from the first on, and scans the first, and any while the parser
      // waits.
      if (!preload_scanner_ && HasPreloader() && !IsSynchronous()) {
        preload_scanner_ = std::make_unique<HtmlPreloadScanner>(
            *document_, TokenPreloadScanner::ScannerType::kMainDocument);
      }
      if (preload_scanner_) {
        preload_scanner_->AppendToEnd(text);
        if (IsPaused() || !seen_first_byte_) {
          ScanAndPreload(*preload_scanner_);
        }
      }
      tree_->Append(text);
      seen_first_byte_ = true;
      return;
    case Kind::kText:
      // TextDocumentParser scans nothing, as kDisallowPrefetching has it.
      tree_->Append(text);
      return;
    case Kind::kXml:
      // DecodedDataDocumentParser gives the parser no empty piece.
      if (!text.empty()) {
        // XMLDocumentParser::Append(): the source as it comes until the first
        // element, and all of it after an xml-stylesheet processing
        // instruction of XSLT before that, whose transform reads it, and
        // which the reader reads no more of.
        if (xml_->SawXslTransform() || !xml_->SawFirstElement()) {
          original_source_for_transform_.append(text);
        }
        if (!xml_->SawXslTransform()) {
          xml_->Append(text);
        }
      }
      return;
    case Kind::kJson:
      // Each piece that decodes to text is a text node of its own, as
      // insertAdjacentText() adds it.
      if (!text.empty()) {
        if (!started_) {
          started_ = true;
          json_pre_ = &BuildJsonDocument(*document_);
        }
        json_pre_->ParserAppendChild(
            Text::Create(*document_, std::u16string(text)));
      }
      return;
    case Kind::kImage:
    case Kind::kMedia:
      return;
  }
}

bool DocumentParser::HasPreloader() const {
  return document_ && document_->DefaultView() &&
         document_->DefaultView()->HasContext() &&
         !document_->ExpectsNoLinkedResources();
}

void DocumentParser::ScanAndPreload(HtmlPreloadScanner& scanner) {
  HtmlPreloadScanner::Result result =
      scanner.Scan(document_->ValidBaseElementUrl());
  seen_csp_meta_tags_ += result.csp_meta_tag_count;
  for (PreloadRequest& request : result.requests) {
    queued_preloads_.push_back(std::move(request));
  }
  // MaybeFetchQueuedPreloads(): AllowPreloadingWithCSPMetaTag is off, so the
  // queue waits for good once a CSP meta element has been seen.
  if (queued_preloads_.empty() || seen_csp_meta_tags_) {
    return;
  }
  std::vector<PreloadRequest> preloads = std::move(queued_preloads_);
  queued_preloads_.clear();
  const cppgc::Persistent<Document> document = document_.Get();
  for (const PreloadRequest& preload : preloads) {
    preload.Start(*document);
  }
}

void DocumentParser::FinishData() {
  if (IsDetached()) {
    return;
  }
  // A media document builds its tree at the end, and an image or JSON
  // document that has started its tree takes no end of input, which would
  // make the HTML parser's: an empty JSON body gives what HTML's empty input
  // gives, and an empty image a document with no children, as in Chrome.
  if (kind_ == Kind::kMedia) {
    BuildMediaDocument(*document_);
    return;
  }
  if (kind_ == Kind::kImage) {
    if (image_resource_) {
      // ImageDocumentParser::Finish(): all of the body is the image's.
      const cppgc::Persistent<Resource> content = image_resource_.Get();
      content->Finish(0);
      if (!IsDetached()) {
        ImageDocumentLoaded(*document_, *content);
      }
    }
    return;
  }
  if (kind_ == Kind::kJson && started_) {
    return;
  }
  if (xml_) {
    xml_->Finish();
    return;
  }
  tree_->Finish();
}

void DocumentParser::Finish() {
  const HeldParser protect(this);
  const ScopedCounter should_complete(should_complete_);
  const ScopedCounter end_if_delayed_forbidden(end_if_delayed_forbidden_);
  if (IsDetached()) {
    return;
  }
  // The explicit end of the input of a script-created parser. The client of
  // a response's parser ends its input once it has given all of the body.
  if (created_by_script_ && xml_ && !xml_->HasSeenEndOfFile()) {
    xml_->Finish();
  } else if (created_by_script_ && !xml_ && !tree_->HasSeenEndOfFile()) {
    tree_->Finish();
  }
  should_attempt_to_end_on_eof_ = true;
  if (IsScheduled()) {
    return;
  }
  AttemptToEnd();
}

bool DocumentParser::HasInsertionPoint() const {
  if (!tree_) {
    return false;
  }
  // Blink models the explicit end of the input of a script-created parser as
  // it models the network's end, which the FIXME there says may differ from
  // the standard.
  if (xml_) {
    return created_by_script_ && !xml_->HasSeenEndOfFile();
  }
  return tree_->HasInsertionPoint() ||
         (created_by_script_ && !tree_->HasSeenEndOfFile());
}

void DocumentParser::Insert(std::u16string_view source) {
  // An XML document's content starts its parser even when empty, as
  // XMLDocumentParser::DoWrite() makes its context then.
  if (IsStopped() || (source.empty() && !xml_)) {
    return;
  }
  const HeldParser protect(this);
  if (xml_) {
    // What DOMParser and setting a document's content give an XML document.
    xml_->Append(source);
  } else {
    tree_->Insert(source);
  }
  // Everything that can be parsed now is, without a yield.
  const ScopedCounter should_complete(should_complete_);
  const ScopedCounter end_if_delayed_forbidden(end_if_delayed_forbidden_);
  PumpTokenizerIfPossible();
  // What was written, scanned with a scanner of its own while the parser
  // waits, as the main scanner cannot take an insertion.
  if (IsPaused() && HasPreloader()) {
    if (!insertion_scanner_) {
      insertion_scanner_ = std::make_unique<HtmlPreloadScanner>(
          *document_, TokenPreloadScanner::ScannerType::kInsertion);
    }
    insertion_scanner_->AppendToEnd(source);
    ScanAndPreload(*insertion_scanner_);
  }
  EndIfDelayed();
}

void DocumentParser::Detach() {
  if (IsDetached()) {
    return;
  }
  const HeldParser protect(this);
  scheduled_ = Scheduled::kNotScheduled;
  state_ = State::kDetached;
  // HTMLParserScriptRunner::Detach(): the scripts that it holds go.
  if (PendingScript* const script = parser_blocking_script_.Release()) {
    script->Dispose();
  }
  for (PendingScript* const script : scripts_after_parsing_.ToVector()) {
    script->Dispose();
  }
  scripts_after_parsing_.clear();
  preload_scanner_.reset();
  insertion_scanner_.reset();
  queued_preloads_.clear();
  document_ = nullptr;
  // An XML reader that a pump on the stack uses builds nothing more.
  if (xml_) {
    xml_->Detach();
  }
  // The tokenizer and the tree builder go now, unless a pump or a script that
  // is still on the stack uses them, in which case they go with the parser.
  if (!InPumpSession() && !IsExecutingScript() && !tree_->HasInsertionPoint()) {
    tree_.reset();
    xml_.reset();
  }
  if (Client* const client = std::exchange(client_, nullptr)) {
    client->ParserDetached();
  }
}

void DocumentParser::PostTask(TaskType type, void (DocumentParser::*method)()) {
  Window* const window = document_ ? document_->DefaultView() : nullptr;
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  tasks->PostTask(
      type, base::BindOnce(
                [](const HeldParser& parser, void (DocumentParser::*method)()) {
                  (parser.Get()->*method)();
                },
                HeldParser(this), method));
}

void DocumentParser::SchedulePumpTokenizer() {
  DCHECK(!IsStopped());
  DCHECK(!InPumpSession());
  DCHECK(!ShouldComplete());
  if (IsScheduled()) {
    return;
  }
  PostTask(TaskType::kNetworking,
           &DocumentParser::DeferredPumpTokenizerIfPossible);
  scheduled_ = Scheduled::kScheduled;
}

void DocumentParser::ScheduleEndIfDelayed() {
  DCHECK(!IsStopped());
  DCHECK(!InPumpSession());
  DCHECK(!ShouldComplete());
  if (!IsScheduled()) {
    PostTask(TaskType::kNetworking,
             &DocumentParser::DeferredPumpTokenizerIfPossible);
  }
  // A pump that is already scheduled ends the parse if it was delayed too.
  scheduled_ = Scheduled::kScheduledWithEndIfDelayed;
}

void DocumentParser::DeferredPumpTokenizerIfPossible() {
  if (!IsScheduled()) {
    return;
  }
  const bool end_if_delayed =
      scheduled_ == Scheduled::kScheduledWithEndIfDelayed;
  scheduled_ = Scheduled::kNotScheduled;
  if (!end_if_delayed) {
    PumpTokenizerIfPossible();
    return;
  }
  const ScopedCounter end_if_delayed_forbidden(end_if_delayed_forbidden_);
  PumpTokenizerIfPossible();
  EndIfDelayed();
}

void DocumentParser::PumpTokenizerIfPossible() {
  bool yielded = false;
  if (!IsStopped() && (!IsPaused() || ShouldEndIfDelayed())) {
    yielded = PumpTokenizer();
  }
  if (yielded) {
    SchedulePumpTokenizer();
  } else if (should_attempt_to_end_on_eof_) {
    // Finish() was called while the parser had input to go: it ends once it
    // has taken all of it.
    AttemptToEnd();
  } else if (ShouldEndIfDelayed()) {
    if (ShouldComplete() || IsStopped() || IsStopping()) {
      EndIfDelayed();
    } else {
      ScheduleEndIfDelayed();
    }
  }
}

bool DocumentParser::PumpTokenizer() {
  DCHECK(!IsStopped());
  const ScopedCounter pump_session(pump_session_nesting_level_);
  // Within a write, in a nested pump and in a script-created parser, it takes
  // all that it can.
  // Blink's XML parser takes all that it has.
  const bool should_run_until_completion =
      ShouldComplete() || IsSynchronous() || InNestedPumpSession() || xml_;
  // Once the document has a body, the parser yields when its budget has run
  // out, which it checks after each piece of the body and after the first
  // token that follows each script and begins with a body, as Blink's
  // PumpTokenizer(), which checks after each such token, first does after a
  // script: CanTakeNextToken() runs the script, and the check follows the next
  // token. A pump within this one, as a write's, has its own, and none while
  // it takes all that it can.
  PumpBudget budget{.budget = times_yielded_ <= kNumYieldsWithDefaultBudget
                                  ? kDefaultParserBudget
                                  : kLongParserBudget};
  const base::AutoReset<raw_ptr<PumpBudget>> current_budget(
      &pump_budget_, should_run_until_completion ? nullptr : &budget);
  while (!IsStopped() && !IsPaused()) {
    Element* const script = xml_ ? xml_->Pump() : tree_->Pump();
    // The XML parser's tree builder has looked.
    if (!xml_) {
      CheckIfBlockingStylesheetAdded();
    }
    if (IsPaused() && !script) {
      break;
    }
    if (script) {
      ProcessScriptElement(*script);
      if (IsStopped() || IsPaused()) {
        break;
      }
      // After a script in the body, the parser yields within the default
      // budget at the latest, even in its longer budget.
      if (document_->Body()) {
        budget.budget = std::min(budget.budget,
                                 budget.timer.Elapsed() + kDefaultParserBudget);
      }
      budget.check_after_next_token = true;
      budget.body_before_next_token = document_->Body() != nullptr;
      continue;
    }
    // The tree stopped after the token that followed a script, for the pump
    // to yield.
    if (budget.should_yield) {
      break;
    }
    // The tokenizer has given what it has. A response's parser takes the
    // next piece of the body, but not within a write, which reads only what
    // the scripts wrote.
    if (!client_ || tree_->HasInsertionPoint() || InNestedPumpSession() ||
        !client_->FeedParser()) {
      break;
    }
    // After a script, the parser looks at the clock only once it has taken
    // the next token, which may be in this piece.
    if (!budget.check_after_next_token && ShouldYield()) {
      break;
    }
  }
  // A parser that waits for a script or a style sheet has its preload
  // scanner read ahead, from where the parser stopped if it had none.
  if (!IsStopped() && IsPaused() && HasPreloader()) {
    if (!preload_scanner_) {
      preload_scanner_ = std::make_unique<HtmlPreloadScanner>(
          *document_, TokenPreloadScanner::ScannerType::kMainDocument);
      preload_scanner_->AppendToEnd(tree_->UnreadInput());
    }
    ScanAndPreload(*preload_scanner_);
  }
  if (budget.should_yield) {
    ++times_yielded_;
  }
  return budget.should_yield;
}

bool DocumentParser::ShouldYield() {
  return pump_budget_ && document_->Body() && BudgetRanOut();
}

bool DocumentParser::BudgetRanOut() {
  if (IsPaused()) {
    return false;
  }
  pump_budget_->should_yield =
      pump_budget_->timer.Elapsed() >= pump_budget_->budget;
  return pump_budget_->should_yield;
}

// Blink's pump yields only once it has exited the header, which it marks as a
// token begins with a body in the document: so after a script in the head, it
// first looks after the token that follows the one that made the body, and it
// yields even if that token took the body away.
bool DocumentParser::ShouldYieldAfterToken() {
  if (!pump_budget_ || !pump_budget_->check_after_next_token) {
    return false;
  }
  if (!pump_budget_->body_before_next_token) {
    pump_budget_->body_before_next_token = document_->Body() != nullptr;
    return false;
  }
  pump_budget_->check_after_next_token = false;
  return BudgetRanOut();
}

void DocumentParser::CheckIfBlockingStylesheetAdded() {
  if (added_pending_parser_blocking_stylesheet_) {
    added_pending_parser_blocking_stylesheet_ = false;
    waiting_for_stylesheets_ = true;
  }
}

void DocumentParser::ExecuteScriptsWaitingForResources() {
  if (IsStopped()) {
    return;
  }
  waiting_for_stylesheets_ = false;
  if (IsStopping()) {
    AttemptToRunDeferredScriptsAndEnd();
    return;
  }
  // HTMLParserScriptRunner::ExecuteScriptsWaitingForResources().
  if (parser_blocking_script_ && !IsExecutingScript()) {
    ExecuteParsingBlockingScripts();
  }
  if (!IsPaused()) {
    ResumeParsingAfterPause();
  }
}

void DocumentParser::ResumeParsingAfterPause() {
  DCHECK(!IsExecutingScript());
  if (IsStopped() || IsPaused()) {
    return;
  }
  insertion_scanner_.reset();
  // XMLDocumentParser::ResumeParsing() goes on at once.
  if (!xml_ && !IsSynchronous() && !ShouldComplete() && !InPumpSession()) {
    SchedulePumpTokenizer();
    return;
  }
  const ScopedCounter should_complete(should_complete_);
  PumpTokenizerIfPossible();
}

bool DocumentParser::ShouldDelayEnd() const {
  return InPumpSession() || IsPaused() || IsExecutingScript() || IsScheduled();
}

void DocumentParser::AttemptToEnd() {
  DCHECK(should_attempt_to_end_on_eof_);
  // Blink's AttemptToEndForbiddenScope: from now on, EndIfDelayed() ends it.
  should_attempt_to_end_on_eof_ = false;
  if (ShouldDelayEnd()) {
    end_was_delayed_ = true;
    return;
  }
  PrepareToStopParsing();
}

void DocumentParser::EndIfDelayed() {
  const ScopedCounter should_complete(should_complete_);
  const ScopedCounter end_if_delayed_forbidden(end_if_delayed_forbidden_);
  if (IsDetached() || !end_was_delayed_ || ShouldDelayEnd()) {
    return;
  }
  end_was_delayed_ = false;
  PrepareToStopParsing();
}

void DocumentParser::PrepareToStopParsing() {
  if (IsDetached()) {
    return;
  }
  DCHECK(!tree_->HasInsertionPoint());
  const HeldParser protect(this);
  {
    // What is left is the characters that the tokenizer holds, and the end of
    // a response's body that the client has not given yet.
    const ScopedCounter should_complete(should_complete_);
    const ScopedCounter end_if_delayed_forbidden(end_if_delayed_forbidden_);
    PumpTokenizerIfPossible();
  }
  if (IsStopped()) {
    return;
  }
  if (IsPaused()) {
    // Blink cannot get here, as the end waits for a pump that is scheduled.
    end_was_delayed_ = true;
    return;
  }
  state_ = State::kStopping;
  const cppgc::Persistent<Document> document = document_.Get();
  // XMLDocumentParserRs::EndInternal(): the text that waits, or the block of
  // the errors, before the document is interactive.
  if (xml_) {
    xml_->End();
    document->SetWellFormed(!xml_->SawError());
    // XMLDocumentParser::DoEnd(): that source, parsed whole, is the tree that
    // the transform reads, which DOMContentLoaded may start.
    if (xml_->SawXslTransform()) {
      document->SetTransformSource(std::make_unique<TransformSource>(
          XmlDocPtrForString(document.Get(), original_source_for_transform_,
                             base::UTF16ToUTF8(document->UrlForBinding()))));
      original_source_for_transform_.clear();
    }
  }
  document->SetReadiness(Document::Readiness::kInteractive);
  // Its readystatechange may have detached the parser.
  if (IsDetached()) {
    return;
  }
  // HTMLDocumentParser::PrepareToStopParsing()'s, which the XML parser has
  // not.
  if (!xml_) {
    document->OnPrepareToStopParsing();
  }
  AttemptToRunDeferredScriptsAndEnd();
}

void DocumentParser::AttemptToRunDeferredScriptsAndEnd() {
  DCHECK(IsStopping());
  DCHECK(!tree_->HasInsertionPoint());
  if (!ExecuteScriptsWaitingForParsing()) {
    return;
  }
  End();
}

void DocumentParser::End() {
  DCHECK(!IsDetached());
  // HTMLTreeBuilder::Finished(), then DocumentParser::StopParsing().
  const HeldParser protect(this);
  const cppgc::Persistent<Document> document = document_.Get();
  document->FinishedParsing();
  StopParsing();
}

void DocumentParser::StopParsing() {
  if (!IsDetached()) {
    state_ = State::kStopped;
  }
  scheduled_ = Scheduled::kNotScheduled;
}

void DocumentParser::ProcessScriptElement(Element& element) {
  ProcessScriptElementInternal(element);
  // A microtask of the checkpoint may have detached the parser, as
  // document.open() does.
  if (!document_) {
    return;
  }
  if (!parser_blocking_script_) {
    return;
  }
  // Within a script that runs, the parser stops here and goes on once the
  // outermost script is done, as the HTML Standard's nested tokenizer does.
  if (IsExecutingScript()) {
    return;
  }
  ExecuteParsingBlockingScripts();
}

void DocumentParser::ProcessScriptElementInternal(Element& element) {
  // The HTML Standard's script end tag: a microtask checkpoint unless a
  // script runs, then, with the insertion point just after the end tag,
  // prepare the script element at a script nesting level one deeper, which
  // may run a script that writes into the parser.
  if (!IsExecutingScript()) {
    PerformMicrotaskCheckpoint();
  }
  const InsertionPointRecord insertion_point(*tree_);
  const ScopedCounter nesting_level(script_nesting_level_);
  PendingScript* const pending_script =
      ToScriptElement(element)->Loader().PrepareScript(
          script_nesting_level_ == 1
              ? ScriptLoader::ParserBlockingInlineOption::kAllow
              : ScriptLoader::ParserBlockingInlineOption::kDeny);
  if (!pending_script) {
    return;
  }
  // XMLParserScriptRunner::ProcessScriptElement(): the XML parser takes no
  // deferred script, so it drops a module script that waits for the end of
  // parsing, which never runs, as in Chrome.
  if (xml_ && pending_script->IsModule()) {
    if (Window* const window = document_->DefaultView()) {
      window->AddConsoleMessage(ConsoleLevel::kError,
                                "Module scripts in XML documents are currently "
                                "not supported. See crbug.com/717643");
    }
    return;
  }
  switch (pending_script->scheduling_type()) {
    case ScriptSchedulingType::kDefer:
      // The XML parser's script runner takes a deferred script as one that
      // blocks the parser.
      if (!xml_) {
        scripts_after_parsing_.push_back(pending_script);
        break;
      }
      [[fallthrough]];
    case ScriptSchedulingType::kParserBlocking:
    case ScriptSchedulingType::kParserBlockingInline:
      // The XML parser's script runner does not look at the style sheets that
      // block scripts.
      if (xml_ && pending_script->scheduling_type() ==
                      ScriptSchedulingType::kParserBlockingInline) {
        pending_script->ExecuteScriptBlock();
        break;
      }
      CHECK(!parser_blocking_script_);
      parser_blocking_script_ = pending_script;
      // The caller runs it at once if it is ready.
      if (!pending_script->IsReady()) {
        pending_script->WatchForLoad(base::BindOnce(
            [](const WeakParser& parser) {
              if (parser) {
                parser->PendingScriptFinished();
              }
            },
            WeakParser(this)));
      }
      break;
    default:
      NOTREACHED();
  }
}

void DocumentParser::ExecuteParsingBlockingScripts() {
  // The HTML Standard's script end tag, "otherwise": while the pending
  // parsing-blocking script is ready, it runs with the insertion point just
  // before the next input character.
  while (parser_blocking_script_ && parser_blocking_script_->IsReady() &&
         document_ && (xml_ || document_->IsScriptExecutionReady())) {
    DCHECK(!IsExecutingScript());
    const InsertionPointRecord insertion_point(*tree_);
    ExecutePendingParserBlockingScriptAndDispatchEvent();
  }
}

void DocumentParser::ExecutePendingParserBlockingScriptAndDispatchEvent() {
  const cppgc::Persistent<PendingScript> pending_script =
      parser_blocking_script_.Get();
  pending_script->StopWatchingForLoad();
  if (!IsExecutingScript()) {
    PerformMicrotaskCheckpoint();
    if (!document_ || (!xml_ && !document_->IsScriptExecutionReady())) {
      return;
    }
  }
  parser_blocking_script_ = nullptr;
  const ScopedCounter nesting_level(script_nesting_level_);
  pending_script->ExecuteScriptBlock();
}

void DocumentParser::PendingScriptFinished() {
  if (IsDetached()) {
    return;
  }
  // XMLParserScriptRunner::PendingScriptFinished(): the XML parser runs the
  // script that it waits for once it is ready, in that task, and goes on
  // (XMLDocumentParser::NotifyScriptExecuted()).
  if (xml_) {
    const HeldParser protect(this);
    NotifyScriptLoaded();
    return;
  }
  // The script that the parser waits for is ready: the parser goes on from a
  // task of a very high priority, as Blink posts NotifyScriptLoaded().
  PostTask(TaskType::kInternalContinueScriptLoading,
           &DocumentParser::NotifyScriptLoaded);
}

void DocumentParser::NotifyScriptLoaded() {
  DCHECK(!IsExecutingScript());
  if (IsStopped()) {
    return;
  }
  if (IsStopping()) {
    AttemptToRunDeferredScriptsAndEnd();
    return;
  }
  ExecuteParsingBlockingScripts();
  // XMLDocumentParser::NotifyScriptExecuted() goes on whatever style sheet it
  // waited for.
  if (xml_ && !parser_blocking_script_) {
    waiting_for_stylesheets_ = false;
  }
  // The HTML parser goes on from a later task, the XML parser at once.
  if (!IsPaused()) {
    ResumeParsingAfterPause();
  }
}

bool DocumentParser::ExecuteScriptsWaitingForParsing() {
  // SeparateDeferModuleScriptTasks, which stable has on: one deferred script
  // in each task.
  if (scripts_after_parsing_.empty()) {
    return true;
  }
  DCHECK(!IsExecutingScript());
  DCHECK(!parser_blocking_script_);
  if (!document_->IsScriptExecutionReady()) {
    return false;
  }
  PendingScript* const first = scripts_after_parsing_[0];
  if (!first->IsReady()) {
    if (!first->IsWatchingForLoad()) {
      first->WatchForLoad(base::BindOnce(
          [](const WeakParser& parser) {
            if (parser) {
              parser->PendingScriptFinished();
            }
          },
          WeakParser(this)));
    }
    return false;
  }
  const cppgc::Persistent<PendingScript> script =
      TakeFirst(scripts_after_parsing_);
  script->StopWatchingForLoad();
  if (!IsExecutingScript()) {
    PerformMicrotaskCheckpoint();
  }
  script->ExecuteScriptBlock();
  if (!document_) {
    return false;
  }
  if (scripts_after_parsing_.empty()) {
    return true;
  }
  PostTask(TaskType::kInternalContinueScriptLoading,
           &DocumentParser::ContinueScriptsWaitingForParsing);
  return false;
}

void DocumentParser::ContinueScriptsWaitingForParsing() {
  if (ExecuteScriptsWaitingForParsing()) {
    NotifyScriptLoaded();
  }
}

}  // namespace mitto
