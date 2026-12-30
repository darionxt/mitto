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
//
// A document's HTML parser with the scripts that it reaches, as Blink's
// HTMLDocumentParser, HTMLParserScriptRunner and HTMLDocumentParserState have
// them: the parser of a navigation's response, or the script-created parser
// that document.open() makes, which document.write() feeds.
//
// The parser of a response takes the body from tasks of the networking task
// source, and yields after a budget of time, as Chrome's does. It runs an
// inline script as soon as it reaches its end tag, and waits for a
// parser-blocking one, which goes on from a task of a very high priority once
// the script is ready, and the parser after it from a later task. Deferred
// scripts run after parsing, each from a task of its own, then the document
// finishes parsing (Document::FinishedParsing()). A script-created parser
// parses what it is given at once, as Blink's kForceSynchronousParsing does.
//
// An XML document's parser, as Blink's XMLDocumentParser and
// XMLParserScriptRunner, posts no task: it parses each piece of the body and
// its end as they come, and runs a parser-blocking script once it is ready,
// in that task, then parses what came meanwhile, and ends if the body has.
//
// While a script that the parser reached runs, the parser has an insertion
// point just after the script's end tag, and its script nesting level is one
// deeper: what the script writes goes in there and is parsed at once, with any
// scripts in it, before the script goes on. A parser-blocking script that a
// script writes makes the parser wait once the scripts around it are done.
//
// Upstream: third_party/blink/renderer/core/html/parser/html_document_parser.cc
// Upstream: third_party/blink/renderer/core/html/parser/html_document_parser_state.h
// Upstream: third_party/blink/renderer/core/html/parser/html_input_stream.h
// Upstream: third_party/blink/renderer/core/html/parser/html_parser_reentry_permit.h
// Upstream: third_party/blink/renderer/core/script/html_parser_script_runner.cc
// Upstream: third_party/blink/renderer/core/dom/document_parser.cc
// Upstream: third_party/blink/renderer/core/xml/parser/xml_document_parser.cc
// Upstream: third_party/blink/renderer/core/script/xml_parser_script_runner.cc

#ifndef MITTO_DOM_DOCUMENT_PARSER_H_
#define MITTO_DOM_DOCUMENT_PARSER_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/markup_position.h"
#include "mitto/dom/subresource_integrity.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class XmlReader;
class Element;
class HtmlDocumentParser;
class HtmlPreloadScanner;
class HtmlTreeBuilderReferences;
class PendingScript;
class Resource;
struct PreloadRequest;

class DocumentParser final : public cppgc::GarbageCollected<DocumentParser> {
 public:
  // What feeds the parser of a navigation's response: the Page's loader,
  // which decodes the body only as the parser takes it.
  class Client {
   public:
    virtual ~Client() = default;
    // Gives the parser, through AppendData(), the next piece of the body that
    // has arrived, or once all of it has, what the decoder still held, then
    // calls FinishData(). Returns false if nothing waits.
    virtual bool FeedParser() = 0;
    // The parser has stopped for good, and takes no more of the body.
    virtual void ParserDetached() = 0;
  };

  // What the parser makes of its input, as Blink's parsers of each kind of
  // document: HTML; a text document, HTML's parser after a pre of the text
  // (TextDocumentParser); JSON's text in a pre (JSONDocumentParser); and an
  // image or media document, which builds its tree and reads none of the body
  // (RawDataDocumentParser), the image's on its first piece and the media's
  // at its end (document_kinds.h).
  enum class Kind {
    kHtml,
    kText,
    kJson,
    kImage,
    kMedia,
    // XML, on libxml2 (libxml_tree_builder.h) or on the Rust xml crate's
    // reader (xml_tree_builder.h), as Blink's Document::CreateParser() picks
    // XMLDocumentParser or XMLDocumentParserRs by the runtime-enabled
    // features, whose scripts run as Blink's XMLParserScriptRunner runs them.
    kXml,
  };

  // The parser of `document`'s response, which `client` feeds, and which the
  // document holds until it has loaded.
  DocumentParser(Document& document, Client* client, Kind kind = Kind::kHtml);
  ~DocumentParser();

  void Trace(cppgc::Visitor* visitor) const;

  // For the client.
  //
  // More of the body has arrived (HTMLDocumentParser::Append()): the parser
  // takes it from a task of the networking task source, and the XML parser at
  // once, which may run scripts before this returns.
  void DidReceiveData();
  // In FeedParser(): a piece of the body that is not empty has come, before
  // it is decoded, which starts a text or an image document's tree, and is an
  // image document's image, as ImageDocumentParser::AppendBytes() feeds it.
  void AppendBytes(const std::string& bytes);
  // ImageDocumentParser hands the navigation's response to its image, whose
  // body is held to the digests that its Unencoded-Digest line asserts.
  void SetImageUnencodedDigests(std::vector<IntegrityMetadata> digests) {
    image_unencoded_digests_ = std::move(digests);
  }
  // In FeedParser(): adds what was decoded, and ends the input.
  void AppendData(std::u16string_view text);
  void FinishData();

  // HTMLDocumentParser::Finish(): no more input comes, so the parser ends
  // once it has taken all of it, as the end of the body does for the parser
  // of a response and document.close() for a script-created one.
  void Finish();

  // What document.write() and document.open() ask.
  //
  // Whether the parser was made by document.open().
  bool WasCreatedByScript() const { return created_by_script_; }
  // kForceSynchronousParsing for a response's parser, as Blink parses the
  // result of an XSLT transform: what its client gives is parsed at once,
  // with no yield.
  void SetForceSynchronousParsing() { force_synchronous_ = true; }
  // The HTML Standard's insertion point is defined: while a script that the
  // parser reached runs, and in a script-created parser until its input
  // ends.
  bool HasInsertionPoint() const;
  // HTMLDocumentParser::insert(): parses `source` at the insertion point,
  // with the scripts that it holds.
  void Insert(std::u16string_view source);
  // Whether the parser's script nesting level is above zero.
  bool IsExecutingScript() const { return script_nesting_level_ > 0; }
  // DocumentParser's states: parsing until the end begins, then stopping
  // until the document has finished parsing, then stopped, and detached once
  // it has let go of its document.
  bool IsParsing() const { return state_ == State::kParsing; }
  // Where the parser is in the markup (HTMLDocumentParser::GetTextPosition()).
  MarkupPosition TextPosition() const;
  // Whether Blink's parser of this kind is a ScriptableDocumentParser, which
  // GetScriptableDocumentParser() gives: all but an image's or a media's
  // RawDataDocumentParser.
  bool IsScriptable() const {
    return kind_ != Kind::kImage && kind_ != Kind::kMedia;
  }
  // ScriptableDocumentParser::IsParsingAtLineNumber(): parsing, and neither
  // waiting for a script nor running one.
  bool IsParsingAtLineNumber() const {
    return IsParsing() && !IsPaused() && !IsExecutingScript();
  }
  bool IsStopping() const { return state_ == State::kStopping; }
  bool IsStopped() const { return state_ >= State::kStopped; }
  bool IsDetached() const { return state_ == State::kDetached; }
  // HTMLDocumentParser::Detach(): stops for good, drops the scripts it waits
  // for, and lets go of the document.
  void Detach();

  // A style sheet that blocks the parser came, in the body or in an XML
  // document, or the last such went: the parser waits once the token that added
  // one ends, which the XML parser's tree builder finds at a processing
  // instruction or an end tag, as Blink's CheckIfBlockingStylesheetAdded()
  // stops it.
  void DidAddPendingParserBlockingStylesheet() {
    added_pending_parser_blocking_stylesheet_ = true;
  }
  void DidLoadAllPendingParserBlockingStylesheets() {
    added_pending_parser_blocking_stylesheet_ = false;
  }
  void CheckIfBlockingStylesheetAdded();
  bool IsWaitingForStyleSheets() const { return waiting_for_stylesheets_; }
  // HTMLDocumentParser::ExecuteScriptsWaitingForResources(): no style sheet
  // blocks scripts any more, so the script that waits runs, and the parser
  // goes on.
  void ExecuteScriptsWaitingForResources();

 private:
  enum class State {
    kParsing,
    kStopping,
    kStopped,
    kDetached,
  };

  // HTMLDocumentParserState's DeferredParserState.
  enum class Scheduled {
    kNotScheduled,
    kScheduled,
    kScheduledWithEndIfDelayed,
  };

  class ScopedCounter;
  class InsertionPointRecord;
  struct PumpBudget;

  // HTMLDocumentParserState's.
  bool IsSynchronous() const {
    return created_by_script_ || force_synchronous_;
  }
  // A synchronous parser always completes what it can, as a mode other than
  // kAllowDeferredParsing has it, so its end never waits for a task.
  bool ShouldComplete() const {
    return should_complete_ > 0 || IsSynchronous();
  }
  bool ShouldEndIfDelayed() const { return end_if_delayed_forbidden_ == 0; }
  bool InPumpSession() const { return pump_session_nesting_level_ > 0; }
  bool InNestedPumpSession() const { return pump_session_nesting_level_ > 1; }
  bool IsScheduled() const { return scheduled_ != Scheduled::kNotScheduled; }

  // Whether the parser waits for a parser-blocking script. Blink's parser
  // pause flag is never set in the Engine Release.
  bool IsPaused() const {
    return parser_blocking_script_ || waiting_for_stylesheets_;
  }
  // Whether Blink's parser would have an HTMLResourcePreloader: for a
  // document of a window, unless ShouldSkipPreloadScan(), as its response's
  // Document-Policy expects no linked resources.
  bool HasPreloader() const;
  // ScanAndPreload(): what `scanner` finds goes on the queue, which is
  // fetched unless a CSP meta element has been seen.
  void ScanAndPreload(HtmlPreloadScanner& scanner);

  void PostTask(TaskType type, void (DocumentParser::*method)());
  void SchedulePumpTokenizer();
  void ScheduleEndIfDelayed();
  void DeferredPumpTokenizerIfPossible();
  void PumpTokenizerIfPossible();
  // Returns whether the parser yielded.
  bool PumpTokenizer();
  // Whether the pump that runs now yields here: once the document has a body,
  // when its budget has run out.
  bool ShouldYield();
  // Whether the budget of the pump that runs now has run out where it is not
  // paused, which says that it yields.
  bool BudgetRanOut();
  // What the tree asks after each token: whether the pump yields there, which
  // it asks after the first token that follows a script and begins with a
  // body in the document.
  bool ShouldYieldAfterToken();
  void ResumeParsingAfterPause();
  // ShouldDelayEnd(), AttemptToEnd(), EndIfDelayed().
  bool ShouldDelayEnd() const;
  void AttemptToEnd();
  void EndIfDelayed();
  // The HTML Standard's "the end", once the parser has taken all of its
  // input: interactive, the deferred scripts, each from a task of its own,
  // then the document finishes parsing.
  void PrepareToStopParsing();
  void AttemptToRunDeferredScriptsAndEnd();
  void End();
  void StopParsing();

  // HTMLParserScriptRunner's.
  void ProcessScriptElement(Element& element);
  void ProcessScriptElementInternal(Element& element);
  void ExecuteParsingBlockingScripts();
  void ExecutePendingParserBlockingScriptAndDispatchEvent();
  void PendingScriptFinished();
  // HTMLDocumentParser::NotifyScriptLoaded(), from a task of a very high
  // priority, or for the XML parser in the task where the script became
  // ready.
  void NotifyScriptLoaded();
  // Returns whether every deferred script has run.
  bool ExecuteScriptsWaitingForParsing();
  void ContinueScriptsWaitingForParsing();

  cppgc::Member<Document> document_;
  const Kind kind_;
  // Whether a text, JSON or image document has started its tree, and JSON's
  // pre.
  bool started_ = false;
  cppgc::Member<Element> json_pre_;
  // An image document's image, the response's body, and the digests that
  // the response asserts of it.
  cppgc::Member<Resource> image_resource_;
  std::vector<IntegrityMetadata> image_unencoded_digests_;
  // The loader that feeds the parser of a response, which outlives it while
  // it is attached; null for a script-created parser.
  raw_ptr<Client> client_;
  const bool created_by_script_;
  bool force_synchronous_ = false;
  // What the tree builder refers to, which this traces, so that the document
  // that holds this can go to the collector.
  cppgc::Member<HtmlTreeBuilderReferences> references_;
  // The tokenizer and the tree builder, until the parser is detached and
  // nothing on the stack uses them, as a script that runs may still have an
  // insertion point in them once the parser has stopped.
  std::unique_ptr<HtmlDocumentParser> tree_;
  // The XML parser's tree builder, which takes the place of the tokenizer
  // and the HTML tree builder for an XML document.
  std::unique_ptr<XmlReader> xml_;
  // XMLDocumentParser's original_source_for_transform_: what the XML reader
  // was given until its first element, and all after an xml-stylesheet
  // processing instruction of XSLT before that (document_xslt.h).
  std::u16string original_source_for_transform_;
  // The preload scanner of the markup, from its first piece on, and that of
  // what writes gave while the parser waits, until the parser goes on, as
  // Blink's HTMLDocumentParser keeps them; and the requests that they found,
  // which wait while a CSP meta element has been seen.
  std::unique_ptr<HtmlPreloadScanner> preload_scanner_;
  std::unique_ptr<HtmlPreloadScanner> insertion_scanner_;
  std::vector<PreloadRequest> queued_preloads_;
  int seen_csp_meta_tags_ = 0;
  bool seen_first_byte_ = false;
  State state_ = State::kParsing;

  // HTMLDocumentParserState.
  Scheduled scheduled_ = Scheduled::kNotScheduled;
  int end_if_delayed_forbidden_ = 0;
  int should_complete_ = 0;
  int pump_session_nesting_level_ = 0;
  // How often the parser has yielded, after which it has a longer budget.
  int times_yielded_ = 0;
  // The budget of the pump that runs now, or null while it takes all that it
  // can.
  raw_ptr<PumpBudget> pump_budget_ = nullptr;
  bool should_attempt_to_end_on_eof_ = false;
  bool end_was_delayed_ = false;

  // HTMLParserReentryPermit's script nesting level.
  int script_nesting_level_ = 0;

  // HTMLParserScriptRunner's: the script that the parser waits for, and the
  // scripts that run after parsing, in document order.
  cppgc::Member<PendingScript> parser_blocking_script_;
  bool added_pending_parser_blocking_stylesheet_ = false;
  bool waiting_for_stylesheets_ = false;
  HeapVector<PendingScript> scripts_after_parsing_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOCUMENT_PARSER_H_
