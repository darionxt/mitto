// Copyright 2026 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the HTML-setting methods give the parser, as Blink's fragment parser
// takes it: the options of setHTML() and its kin, which say whether the
// scripts of the markup run and which Sanitizer cleans it, and the parse of a
// fragment with them, which sanitizes as it goes (html_tree_builder.h), in the
// context's template document when it sanitizes, so that what goes nowhere
// fetches nothing and runs no constructor.
//
// Upstream: third_party/blink/renderer/core/html/parser/fragment_parser.h
// Upstream: third_party/blink/renderer/core/html/parser/fragment_parser.cc
// Upstream: third_party/blink/renderer/core/sanitizer/sanitizer_api.cc

#ifndef MITTO_DOM_FRAGMENT_PARSER_H_
#define MITTO_DOM_FRAGMENT_PARSER_H_

#include <optional>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/node.h"
#include "mitto/dom/sanitizer.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CustomElementRegistry;
class Element;
class Node;
class TrustedHTMLParserOptions;

// The options of the HTML-setting methods, as Blink's parser takes them:
// whether the scripts run, which SetHTMLCanRunScripts, on for stable, lets
// runScripts ask, and the Sanitizer that the options name, if any.
struct HtmlSettingOptions {
  STACK_ALLOCATED();

 public:
  HtmlSettingOptions();
  explicit HtmlSettingOptions(const bindings::SetHTMLOptions& options);
  explicit HtmlSettingOptions(const bindings::SetHTMLUnsafeOptions& options);
  explicit HtmlSettingOptions(const bindings::ParseHTMLUnsafeOptions& options);
  // Blink's FragmentParserOptions::From(): the options of an unsafe
  // positional method.
  explicit HtmlSettingOptions(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options);
  // Blink's FragmentParserOptions(TrustedHTMLParserOptions*): what a policy's
  // createParserOptions() vetted.
  explicit HtmlSettingOptions(const TrustedHTMLParserOptions& options);
  HtmlSettingOptions(const HtmlSettingOptions&);
  HtmlSettingOptions& operator=(const HtmlSettingOptions&);
  ~HtmlSettingOptions();

  bool WillSanitize() const {
    return sanitizer_init.has_value() || vetted_sanitizer;
  }

  bool run_scripts = false;
  std::optional<bindings::SanitizerOrSanitizerConfigOrSanitizerPresets>
      sanitizer_init;
  // Whether a policy's createParserOptions() vetted them, as Blink's
  // IsTrusted() says.
  bool trusted = false;
  // Blink's RequiresDefaultPolicy(): whether options that no policy vetted ask
  // for what a page's default policy has to vet once Trusted Types hold the
  // document, scripts that run or a Sanitizer that is not empty, even for a
  // TrustedHTML.
  bool requires_default_policy = false;
  // The configuration of a TrustedHTMLParserOptions' Sanitizer, if it names
  // one, which the options hold for as long as the call that takes them.
  raw_ptr<const SanitizerConfiguration> vetted_sanitizer;
};

// Blink's SanitizerAPI::CreateStreamingSanitizer(): none for an unsafe method
// that names no Sanitizer; otherwise the one that the options name, or the
// built-in default of `mode`, a copy with removeUnsafe() in safe mode. Gives
// nothing once it threw Blink's TypeError for a configuration that is not
// valid, with `exception_state` holding it.
std::optional<StreamingSanitizer> CreateStreamingSanitizer(
    SanitizerConfiguration::Mode mode,
    const HtmlSettingOptions& options,
    bindings::ExceptionState& exception_state);

// Blink's ParseHTMLFragment() of FragmentParserConfig::ForContainer(): the
// markup parsed as HTML in any document, for `context`, with declarative
// shadow roots, the scripts runnable for runScripts, and sanitized as the
// options and `mode` say. Nothing once it threw, and nothing in safe mode for
// a script element's context, which Blink's AllowMutatingRootElement()
// refuses quietly.
std::optional<NodeVector> ParseFragmentForHTMLMethod(
    Element& context,
    std::u16string_view markup,
    SanitizerConfiguration::Mode mode,
    const HtmlSettingOptions& options,
    bindings::ExceptionState& exception_state);
// The same with the custom element registry that the fragment's elements
// take, as ForContainer() gives the container's: the context's own for the
// one above, a template's too, and a shadow root's for its markup.
std::optional<NodeVector> ParseFragmentForHTMLMethod(
    Element& context,
    CustomElementRegistry* registry,
    std::u16string_view markup,
    SanitizerConfiguration::Mode mode,
    const HtmlSettingOptions& options,
    bindings::ExceptionState& exception_state);

// Where the positional HTML-setting methods put what the markup makes.
enum class HtmlPosition { kAppend, kPrepend, kBefore, kAfter, kReplaceWith };

// Blink's ContainerNode::appendHTML() and prependHTML() of `node`, an element
// or a shadow root, and Node::beforeHTML(), afterHTML() and replaceWithHTML()
// of `node`, an element or character data, safe or unsafe by `mode`: the
// markup parsed as ParseFragmentForHTMLMethod() parses it for the container,
// or a shadow root's host, and its nodes inserted as one fragment in the
// container's target, a template's contents for a template. The container of
// the last three is the node's parent as Blink's ParentForHTMLInsertion()
// takes it: nothing happens with none, a child of a template's contents has
// the template, and a template's own child or any other parent throws Blink's
// HierarchyRequestError.
void InsertHTMLAt(Node& node,
                  HtmlPosition position,
                  std::u16string_view markup,
                  SanitizerConfiguration::Mode mode,
                  const HtmlSettingOptions& options,
                  bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_FRAGMENT_PARSER_H_
