// Copyright 2026 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/html_stream.cc

#include "mitto/dom/html_stream.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/containers/span.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/element.h"
#include "mitto/dom/fragment_parser.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_template_element.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/stream_algorithms.h"
#include "mitto/dom/writable_stream.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

constexpr char kHierarchyRequestError[] = "HierarchyRequestError";

bool IsTemplate(const Node& node) {
  return node.IsElementNode() &&
         static_cast<const Element&>(node).HasHTMLTagName(u"template");
}

// Blink's Element::IsScriptElement(): a script element of HTML or SVG.
bool IsScriptElement(const Element& element) {
  return element.LocalName() == u"script" &&
         (element.NamespaceURI() == html_names::kXhtmlNamespace ||
          element.NamespaceURI() == html_names::kSvgNamespace);
}

// Blink's HTMLSink: the parse that the stream's strings feed.
class HtmlSink final : public cppgc::GarbageCollected<HtmlSink> {
 public:
  HtmlSink(Node& target,
           Node* ref_node,
           std::optional<StreamingSanitizer> sanitizer)
      : references_(bindings::MakeGarbageCollected<HtmlTreeBuilderReferences>(
            target.GetDocument())),
        target_(&target),
        ref_node_(ref_node),
        sanitizer_(std::move(sanitizer)) {}

  // Makes the parser, for `context`, with `options` and the sanitizer.
  void Start(Element& context, HtmlParserOptions options) {
    options.sanitizer = sanitizer_ ? &*sanitizer_ : nullptr;
    parser_ = std::make_unique<HtmlStreamParser>(
        *references_, context, *target_, ref_node_.Get(), options);
  }

  // HTMLSink::write().
  v8::Local<v8::Promise> Write(v8::Isolate* isolate,
                               v8::Local<v8::Value> chunk) {
    std::u16string text;
    {
      const v8::TryCatch try_catch(isolate);
      bindings::ExceptionState exception_state(isolate);
      if (chunk->IsSymbol()) {
        Stop();
        exception_state.ThrowTypeError("Cannot stream symbols into HTML");
        return bindings::RejectedPromise(isolate, try_catch.Exception());
      }
      if (!bindings::FromV8String(isolate, chunk, &text)) {
        Stop();
        return bindings::RejectedPromise(isolate, try_catch.Exception());
      }
      if (ref_node_ && ref_node_->ParentNode() != target_) {
        Stop();
        exception_state.ThrowDOMException(
            kHierarchyRequestError,
            "The ref_node is no longer a child of the target.");
        return bindings::RejectedPromise(isolate, try_catch.Exception());
      }
    }
    if (parser_) {
      parser_->Append(text);
    }
    return bindings::ResolvedUndefinedPromise(isolate);
  }

  // HTMLSink::close(): the markup ends.
  v8::Local<v8::Promise> Close(v8::Isolate* isolate) {
    if (parser_) {
      parser_->Finish();
    }
    return bindings::ResolvedUndefinedPromise(isolate);
  }

  // HTMLSink::abort(): the parse stops, and the parser lets go of what it
  // held (Detach()).
  v8::Local<v8::Promise> Abort(v8::Isolate* isolate) {
    Stop();
    parser_.reset();
    return bindings::ResolvedUndefinedPromise(isolate);
  }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(references_);
    visitor->Trace(target_);
    visitor->Trace(ref_node_);
  }

 private:
  // StopParsing().
  void Stop() {
    if (parser_) {
      parser_->Stop();
    }
  }

  const cppgc::Member<HtmlTreeBuilderReferences> references_;
  const cppgc::Member<Node> target_;
  const cppgc::Member<Node> ref_node_;
  // What the parser asks about each node, which it outlives.
  const std::optional<StreamingSanitizer> sanitizer_;
  std::unique_ptr<HtmlStreamParser> parser_;
};

// The sink's algorithms, as the stream's controller holds them.
class WriteAlgorithm final : public StreamAlgorithm {
 public:
  explicit WriteAlgorithm(HtmlSink* sink) : sink_(sink) {}

  v8::Local<v8::Promise> Run(
      v8::Isolate* isolate,
      base::span<v8::Local<v8::Value>> arguments) override {
    CHECK_EQ(arguments.size(), 1u);
    return sink_->Write(isolate, arguments[0]);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(sink_);
    StreamAlgorithm::Trace(visitor);
  }

 private:
  const cppgc::Member<HtmlSink> sink_;
};

class CloseAlgorithm final : public StreamAlgorithm {
 public:
  explicit CloseAlgorithm(HtmlSink* sink) : sink_(sink) {}

  v8::Local<v8::Promise> Run(
      v8::Isolate* isolate,
      base::span<v8::Local<v8::Value>> arguments) override {
    return sink_->Close(isolate);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(sink_);
    StreamAlgorithm::Trace(visitor);
  }

 private:
  const cppgc::Member<HtmlSink> sink_;
};

class AbortAlgorithm final : public StreamAlgorithm {
 public:
  explicit AbortAlgorithm(HtmlSink* sink) : sink_(sink) {}

  v8::Local<v8::Promise> Run(
      v8::Isolate* isolate,
      base::span<v8::Local<v8::Value>> arguments) override {
    return sink_->Abort(isolate);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(sink_);
    StreamAlgorithm::Trace(visitor);
  }

 private:
  const cppgc::Member<HtmlSink> sink_;
};

// Blink's HTMLStream::Create(): the stream that parses into `target`, before
// `ref_node`, its child, or at its end.
WritableStream* CreateHtmlStream(Node* target,
                                 Node* ref_node,
                                 SanitizerConfiguration::Mode mode,
                                 const HtmlSettingOptions& options,
                                 bindings::ExceptionState& exception_state) {
  CHECK(!ref_node || ref_node->ParentNode() == target);
  if (!target) {
    exception_state.ThrowDOMException(
        kHierarchyRequestError,
        "Cannot stream before/after a node with a null parent");
    return nullptr;
  }
  if (IsTemplate(*target)) {
    exception_state.ThrowDOMException(
        kHierarchyRequestError,
        "Cannot stream around a direct child of a template element.");
    return nullptr;
  }
  // A template's contents, whose host is the template, as a shadow root's
  // is its host.
  Element* const template_host =
      target->IsDocumentFragmentNode() && !target->IsShadowRoot()
          ? static_cast<DocumentFragment*>(target)->Host()
          : nullptr;
  if (!target->IsElementNode() && !target->IsShadowRoot() && !template_host) {
    exception_state.ThrowDOMException(kHierarchyRequestError,
                                      "Cannot stream before/after a node that "
                                      "is not an element or shadow root");
    return nullptr;
  }
  if (target->IsElementNode() &&
      IsScriptElement(static_cast<Element&>(*target))) {
    exception_state.ThrowDOMException("NotSupportedError",
                                      "Cannot stream into a script element");
    return nullptr;
  }
  // The context of the fragment parse, and the registry of its top-level
  // custom elements: an element's own; a shadow root's host and the root's
  // registry, which may be a scoped one; and a template's contents' host,
  // with none, as their document constructs no custom element.
  Element* context = nullptr;
  CustomElementRegistry* registry = nullptr;
  if (target->IsElementNode()) {
    context = static_cast<Element*>(target);
    registry = context->CustomElementRegistry();
  } else if (target->IsShadowRoot()) {
    context = static_cast<ShadowRoot*>(target)->Host();
    registry = static_cast<ShadowRoot*>(target)->CustomElementRegistry();
  } else {
    context = template_host;
  }
  CHECK(context);
  std::optional<StreamingSanitizer> sanitizer =
      CreateStreamingSanitizer(mode, options, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  // The fragment parser's options for a stream: those of the target's
  // document, which for a template's contents has no window, with
  // declarative shadow roots, as a root insertion point allows them, and the
  // registry above. It sanitizes in the target's document, not a template
  // document.
  HtmlParserOptions parser_options =
      template_host ? HtmlParserOptions()
                    : HtmlParserOptions::ForDocument(target->GetDocument());
  parser_options.include_shadow_roots = true;
  parser_options.fragment_registry = registry;
  HtmlSink* const sink = bindings::MakeGarbageCollected<HtmlSink>(
      *target, ref_node, std::move(sanitizer));
  sink->Start(*context, parser_options);
  // WritableStream::CreateWithCountQueueingStrategy() with a high water mark
  // of one.
  return WritableStream::Create(
      exception_state.GetIsolate(), CreateTrivialStartAlgorithm(),
      bindings::MakeGarbageCollected<WriteAlgorithm>(sink),
      bindings::MakeGarbageCollected<CloseAlgorithm>(sink),
      bindings::MakeGarbageCollected<AbortAlgorithm>(sink), 1,
      CreateDefaultSizeAlgorithm(), exception_state);
}

}  // namespace

WritableStream* StreamHTMLAt(Node& node,
                             HtmlStreamPosition position,
                             SanitizerConfiguration::Mode mode,
                             const HtmlSettingOptions& options,
                             bindings::ExceptionState& exception_state) {
  // The target and the child before which the nodes go, as Blink's methods
  // take them: a container's TargetForHTMLInsertion(), a template's contents
  // for a template, and the node's parent around it.
  Node* target = &node;
  Node* ref_node = nullptr;
  switch (position) {
    case HtmlStreamPosition::kReplaceChildren:
    case HtmlStreamPosition::kAppend:
    case HtmlStreamPosition::kPrepend:
      if (IsTemplate(node)) {
        target = static_cast<HTMLTemplateElement&>(node).Content();
      }
      if (position == HtmlStreamPosition::kPrepend) {
        ref_node = target->FirstChild();
      }
      break;
    case HtmlStreamPosition::kBefore:
      target = node.ParentNode();
      ref_node = &node;
      break;
    case HtmlStreamPosition::kAfter:
    case HtmlStreamPosition::kReplaceWith:
      target = node.ParentNode();
      ref_node = node.NextSibling();
      break;
  }
  WritableStream* const stream =
      CreateHtmlStream(target, ref_node, mode, options, exception_state);
  if (!stream) {
    return nullptr;
  }
  // Blink's on_start.
  if (position == HtmlStreamPosition::kReplaceChildren) {
    target->RemoveChildren();
  } else if (position == HtmlStreamPosition::kReplaceWith) {
    node.Remove(exception_state);
  }
  return stream;
}

}  // namespace mitto
