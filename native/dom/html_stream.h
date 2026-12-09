// Copyright 2026 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The stream methods of the HTML-setting methods, as Blink's HTMLStream has
// them: a WritableStream whose sink parses the strings written to it as one
// fragment's markup, as each comes, and puts what it makes straight into an
// element, a shadow root or a template's contents, at one place among its
// children (html_tree_builder.h's HtmlStreamParser).
//
// Upstream: third_party/blink/renderer/core/html/html_stream.h
// Upstream: third_party/blink/renderer/core/html/html_stream.cc
// Upstream: third_party/blink/renderer/core/dom/container_node.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc

#ifndef MITTO_DOM_HTML_STREAM_H_
#define MITTO_DOM_HTML_STREAM_H_

#include "mitto/dom/sanitizer.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

struct HtmlSettingOptions;
class Node;
class WritableStream;

// Where a stream method puts what its markup makes: in place of the
// container's children, at their end or start, or before, after or in place
// of the node.
enum class HtmlStreamPosition {
  kReplaceChildren,
  kAppend,
  kPrepend,
  kBefore,
  kAfter,
  kReplaceWith,
};

// Blink's ContainerNode::streamHTML(), streamAppendHTML() and
// streamPrependHTML() of `node`, an element or a shadow root, and
// Node::streamBeforeHTML(), streamAfterHTML() and streamReplaceWithHTML() of
// `node`, an element or character data, safe or unsafe by `mode`: a new
// WritableStream of the current realm, whose sink parses each string written
// to it as Blink's HTMLSink does, into the container's target, a template's
// contents for a template, or the node's parent. Once the stream is made, the
// container's children go, or the node, for the methods that replace them.
// Throws Blink's errors and gives null for a parent that a stream cannot go
// in, a script element, or a Sanitizer that is not valid.
//
// With runScripts, the markup's scripts run as Blink's HTMLParserScriptRunner
// runs a stream's: each as the parse reaches its end tag, a deferred one once
// the stream closes, and one that blocks the parser pausing it until it has
// run. Otherwise they have already started, and never run.
WritableStream* StreamHTMLAt(Node& node,
                             HtmlStreamPosition position,
                             SanitizerConfiguration::Mode mode,
                             const HtmlSettingOptions& options,
                             bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_HTML_STREAM_H_
