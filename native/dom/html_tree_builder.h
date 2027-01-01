// Copyright (C) 2010 Google, Inc. All Rights Reserved.
// Copyright (C) 2011, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
// Copyright (C) 2013 Google, Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY GOOGLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL GOOGLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

// The tree construction stage of the HTML Standard's parser, on the HTML
// tokenizer, as Blink's HTMLTreeBuilder and HTMLConstructionSite have it:
// https://html.spec.whatwg.org/multipage/parsing.html#tree-construction
//
// It has every insertion mode, foster parenting, the list of active formatting
// elements with the adoption agency algorithm, framesets, and SVG and MathML
// elements, templates with their contents, and parses fragments for any
// context element, with the scripting flag on or off, processing instructions,
// declarative shadow roots, and the patching of `<template for>`. A parse with
// a sanitizer sanitizes each node as it inserts it, as Blink's
// StreamingSanitizer does.
//
// Upstream: third_party/blink/renderer/core/html/parser/html_tree_builder.h
// Upstream: third_party/blink/renderer/core/html/parser/html_tree_builder.cc
// Upstream: third_party/blink/renderer/core/html/parser/html_construction_site.cc
// Upstream: third_party/blink/renderer/core/html/parser/fragment_parser.cc
// Upstream: third_party/blink/renderer/core/html/parser/html_element_stack.cc
// Upstream: third_party/blink/renderer/core/html/parser/html_formatting_element_list.cc
// Upstream: third_party/blink/renderer/core/html/parser/html_parser_options.cc
// Upstream: third_party/blink/renderer/core/html/parser/patch.cc

#ifndef MITTO_DOM_HTML_TREE_BUILDER_H_
#define MITTO_DOM_HTML_TREE_BUILDER_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/markup_position.h"
#include "mitto/dom/node.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CustomElementRegistry;
class Document;
class Element;
class HtmlTokenizer;
struct HtmlToken;
class HtmlTreeBuilder;
struct StreamingSanitizer;

// What Blink's HTMLParserOptions holds of a parse.
struct HtmlParserOptions {
  // The options for a parse into `document`, as HTMLParserOptions(Document*)
  // gives them: the scripting flag is on for a document that has a window,
  // whose scripts a Page always runs, and off for one of no window, such as
  // createHTMLDocument()'s or a template's contents.
  static HtmlParserOptions ForDocument(const Document& document);

  // The HTML Standard's scripting flag. On, noscript holds raw text. Off, its
  // contents are markup, with the "in head noscript" insertion mode.
  bool scripting_flag = false;
  // Whether a template with a shadowrootmode attaches a declarative shadow
  // root: a document's does, but one's that DOMParser makes, as Blink's
  // HTMLDocumentParser reads its DeclarativeShadowRootAllowState, and a
  // fragment's does only for setHTMLUnsafe() (FragmentParserOptions()).
  bool include_shadow_roots = true;
  // A fragment's custom element registry, which its elements look their
  // definitions up in and keep, unless what they go in has another, as
  // Blink's FragmentParserConfig gives HTMLConstructionSite one: the
  // context's (FragmentParserOptions()), or that of the shadow root whose
  // children it parses.
  CPPGC_PLUGIN_IGNORE("The fragment's context or its target holds it.")
  raw_ptr<CustomElementRegistry> fragment_registry = nullptr;
  // The sanitizer of setHTML() and of the HTML-setting methods' options that
  // name one, which the builder asks about each node as it inserts it, as
  // Blink's HTMLConstructionSite does, or none. It outlives the parse.
  raw_ptr<const StreamingSanitizer> sanitizer = nullptr;
};

// What a tree builder refers to: its document and every node that it holds,
// as Blink's HTMLTreeBuilder traces them, for the builder's owner to trace or
// to hold. A parser that a document holds traces these, rather than holding
// them with Persistents, which would keep the document from the collector
// (document_parser.h).
class HtmlTreeBuilderReferences final
    : public cppgc::GarbageCollected<HtmlTreeBuilderReferences> {
 public:
  explicit HtmlTreeBuilderReferences(Document& document);
  ~HtmlTreeBuilderReferences();

  void Trace(cppgc::Visitor* visitor) const;

  Document& document() const { return *document_; }
  // Keeps `node` while the builder may refer to it.
  void Keep(Node* node);
  // Keeps `nodes` alone, without allocating on the C++ heap, so that none of
  // them can go meanwhile.
  void KeepOnly(const std::vector<Node*>& nodes);
  size_t size() const { return nodes_.size(); }

 private:
  cppgc::Member<Document> document_;
  HeapVector<Node> nodes_;
};

// Parses a document's markup into a Document, which must have no children, as
// the markup arrives.
class HtmlDocumentParser {
 public:
  // What the tree builder refers to stays in `references`, which outlives
  // this, or, with none, in references that this holds. The options are the
  // document's, HtmlParserOptions::ForDocument(), unless given.
  explicit HtmlDocumentParser(Document& document,
                              HtmlTreeBuilderReferences* references = nullptr);
  HtmlDocumentParser(Document& document,
                     const HtmlParserOptions& options,
                     HtmlTreeBuilderReferences* references = nullptr);
  HtmlDocumentParser(const HtmlDocumentParser&) = delete;
  HtmlDocumentParser& operator=(const HtmlDocumentParser&) = delete;
  ~HtmlDocumentParser();

  // Adds markup, in pieces of any size.
  void Append(std::u16string_view markup);
  // Ends the markup.
  void Finish();
  bool HasSeenEndOfFile() const;
  // Where the tokenizer is, as Blink's HTMLDocumentParser::GetTextPosition()
  // gives it.
  MarkupPosition TextPosition() const;

  // The insertion point of document.write(), which the tokenizer keeps
  // (HtmlTokenizer::PushInsertionPoint()): Insert() adds markup there, or at
  // the end of the markup while none is set.
  void PushInsertionPoint();
  void PopInsertionPoint();
  bool HasInsertionPoint() const;
  void Insert(std::u16string_view markup);
  // What of the markup the tokenizer has not read yet.
  std::u16string_view UnreadInput() const;

  // Builds the tree from the markup so far. Returns the script element whose
  // end tag it reached, where the standard would run the script before it
  // goes on, or null once it needs more markup or has reached the end. Call
  // it again to go on.
  Element* Pump();
  // What Pump() asks after each token, to stop before the next when it says
  // so, as Blink's parser stops for a style sheet in the body that it
  // waits for.
  void SetShouldPause(base::RepeatingCallback<bool()> should_pause) {
    should_pause_ = std::move(should_pause);
  }

  // TextDocumentParser::InsertFakePreElement(): the start of a text
  // document, a meta of its color scheme and a pre whose text the rest of the
  // input is, as Blink's parser of a text file makes them before its first
  // piece.
  void StartTextDocument();

 private:
  base::RepeatingCallback<bool()> should_pause_;
  const cppgc::Persistent<HtmlTreeBuilderReferences> own_references_;
  std::unique_ptr<HtmlTokenizer> tokenizer_;
  std::unique_ptr<HtmlTreeBuilder> tree_builder_;
};

// Parses a fragment's markup into a container as the markup arrives, as
// Blink's HTMLDocumentParser does for a fragment with a
// ParserRootInsertionPoint, which the stream methods make (html_stream.h):
// the markup is parsed for `context` as the fragment parsing algorithm parses
// it, but what the fragment's root would take goes straight into `target`,
// before `ref_node` while that is still its child, or at its end. Each piece
// is parsed as soon as its owner pumps the parser, as kForceSynchronousParsing
// has it. The fragment is made in `target`'s document, and its script
// elements are the parser's and already started, unless its owner runs them.
class HtmlStreamParser {
 public:
  // What the tree builder refers to stays in `references`, which outlives
  // this and was made for `target`'s document.
  HtmlStreamParser(HtmlTreeBuilderReferences& references,
                   Element& context,
                   Node& target,
                   Node* ref_node,
                   const HtmlParserOptions& options);
  HtmlStreamParser(const HtmlStreamParser&) = delete;
  HtmlStreamParser& operator=(const HtmlStreamParser&) = delete;
  ~HtmlStreamParser();

  // For runScripts: the script elements are the parser's but not already
  // started (HtmlTreeBuilder's SetScriptsMarkedAsParserInserted()).
  void SetScriptsMarkedAsParserInserted();
  // Adds `markup` at the end of the input, unless the parse stopped.
  void Append(std::u16string_view markup);
  // Ends the input, unless the parse stopped.
  void Finish();
  // Builds the tree from the input so far. Returns the script element whose
  // end tag it reached, where the stream's script runner prepares it, or
  // null once it needs more input or, after Finish(), has reached the end.
  // Call it again to go on. Nothing happens once the parse stopped.
  Element* Pump();
  // Blink's StopParsing(): parses nothing more, an open script element has
  // already started, and every open element leaves the stack.
  void Stop();
  bool IsStopped() const { return stopped_; }

 private:

  bool stopped_ = false;
  std::unique_ptr<HtmlTokenizer> tokenizer_;
  std::unique_ptr<HtmlTreeBuilder> tree_builder_;
};

// Parses all of `markup` into `document`, which must have no children. The
// options are the document's, HtmlParserOptions::ForDocument(), unless given.
void ParseHtmlDocument(Document& document, std::u16string_view markup);
void ParseHtmlDocument(Document& document,
                       std::u16string_view markup,
                       const HtmlParserOptions& options);

// The options of a fragment parse for `context`, as Blink's fragment parser
// gives them: those of the document that the fragment is made in, which for a
// template is the template's contents' document, without declarative shadow
// roots.
HtmlParserOptions FragmentParserOptions(const Element& context);

// What a fragment's script elements are, as Blink's ParserContentPolicy has
// it: the parser's and already started, so that they never run, as innerHTML's
// are, or neither, so that they run once the DOM connects them, as
// createContextualFragment()'s do
// (kAllowScriptingContentAndDoNotMarkAlreadyStarted).
enum class FragmentScripts { kAlreadyStarted, kRunnable };

// The HTML Standard's fragment parsing algorithm for `context`, of any
// namespace, which innerHTML, outerHTML and insertAdjacentHTML() use: the nodes
// that `markup` makes, with no parent. The options are
// FragmentParserOptions(context), unless given, and the scripts already
// started, unless `scripts` says otherwise. A parse with a sanitizer goes into
// the template document of the context's document, as Blink's
// ForceInertTemplate has it.
NodeVector ParseHtmlFragment(Element& context, std::u16string_view markup);
NodeVector ParseHtmlFragment(
    Element& context,
    std::u16string_view markup,
    const HtmlParserOptions& options,
    FragmentScripts scripts = FragmentScripts::kAlreadyStarted);

// Blink's IsForeignContentBreakoutStartTag(): whether a start tag ends
// foreign content, as the preload scanner asks too.
bool IsForeignContentBreakoutStartTag(const HtmlToken& token);

}  // namespace mitto

#endif  // MITTO_DOM_HTML_TREE_BUILDER_H_
