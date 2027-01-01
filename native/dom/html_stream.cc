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

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/notreached.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/element.h"
#include "mitto/dom/fragment_parser.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_template_element.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/script_element_base.h"
#include "mitto/dom/script_loader.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/stream_algorithms.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/dom/writable_stream.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// The name of the unsafe streaming method that puts its nodes at `position`.
const char* StreamMethodName(HtmlStreamPosition position) {
  switch (position) {
    case HtmlStreamPosition::kReplaceChildren:
      return "streamHTMLUnsafe";
    case HtmlStreamPosition::kAppend:
      return "streamAppendHTMLUnsafe";
    case HtmlStreamPosition::kPrepend:
      return "streamPrependHTMLUnsafe";
    case HtmlStreamPosition::kBefore:
      return "streamBeforeHTMLUnsafe";
    case HtmlStreamPosition::kAfter:
      return "streamAfterHTMLUnsafe";
    case HtmlStreamPosition::kReplaceWith:
      return "streamReplaceWithHTMLUnsafe";
  }
  NOTREACHED();
}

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

// The HTML Standard's perform a microtask checkpoint, as Blink's event loop
// performs one before the parser prepares a script.
void PerformMicrotaskCheckpoint() {
  v8::MicrotasksScope::PerformCheckpoint(v8::Isolate::GetCurrent());
}

// Blink's HTMLSink: the parse that the stream's strings feed, with, for
// runScripts, Blink's HTMLParserScriptRunner as HTMLDocumentParser drives it
// for a fragment with kForceSynchronousParsing. A script whose end tag the
// parse reaches is prepared at once: an inline one runs there, a deferred
// one runs after the stream closes and the parse ends, one at a time from
// tasks, and one that blocks the parser pauses it, with what is written
// meanwhile kept, until the script has loaded and run from a task of a very
// high priority, as Blink posts NotifyScriptLoaded().
class HtmlSink final : public cppgc::GarbageCollected<HtmlSink> {
 public:
  HtmlSink(Node& target,
           Node* ref_node,
           std::optional<StreamingSanitizer> sanitizer,
           bool run_scripts)
      : references_(bindings::MakeGarbageCollected<HtmlTreeBuilderReferences>(
            target.GetDocument())),
        target_(&target),
        ref_node_(ref_node),
        sanitizer_(std::move(sanitizer)),
        run_scripts_(run_scripts) {}

  // Makes the parser, for `context`, with `options` and the sanitizer.
  void Start(Element& context, HtmlParserOptions options) {
    options.sanitizer = sanitizer_ ? &*sanitizer_ : nullptr;
    parser_ = std::make_unique<HtmlStreamParser>(
        *references_, context, *target_, ref_node_.Get(), options);
    if (run_scripts_) {
      parser_->SetScriptsMarkedAsParserInserted();
    }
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
    if (parser_ && !parser_->IsStopped()) {
      parser_->Append(text);
      PumpTokenizer();
    }
    return bindings::ResolvedUndefinedPromise(isolate);
  }

  // HTMLSink::close(): the markup ends, and the parse ends once it has taken
  // all of it and the deferred scripts have run.
  v8::Local<v8::Promise> Close(v8::Isolate* isolate) {
    if (parser_ && !parser_->IsStopped()) {
      finish_requested_ = true;
      parser_->Finish();
      PumpTokenizer();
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
    visitor->Trace(parser_blocking_script_);
    visitor->Trace(scripts_after_parsing_);
  }

 private:
  using HeldSink = cppgc::Persistent<HtmlSink>;
  using WeakSink = cppgc::WeakPersistent<HtmlSink>;

  bool IsExecutingScript() const { return script_nesting_level_ > 0; }
  // IsWaitingForScripts(): a script that blocks the parser holds it.
  bool IsPaused() const { return parser_blocking_script_; }
  bool IsParsing() const { return parser_ && !parser_->IsStopped() && !ended_; }

  // HTMLDocumentParser::PumpTokenizer() of a synchronous parser: all that
  // it can, preparing each script whose end tag it reaches, until a script
  // pauses it; then, if the stream has closed, the end.
  void PumpTokenizer() {
    if (!IsParsing() || IsPaused() || IsExecutingScript() || stopping_) {
      return;
    }
    const HeldSink protect(this);
    while (IsParsing() && !IsPaused()) {
      Element* const script = parser_->Pump();
      if (!script) {
        break;
      }
      if (run_scripts_) {
        ProcessScriptElement(*script);
      }
    }
    if (IsParsing() && !IsPaused() && finish_requested_) {
      AttemptToRunDeferredScriptsAndEnd();
    }
  }

  // HTMLParserScriptRunner::ProcessScriptElement(): a microtask checkpoint
  // unless a script runs, then the script element is prepared at a script
  // nesting level one deeper, which may give a script to wait for or to run
  // after the parse.
  void ProcessScriptElement(Element& element) {
    if (!IsExecutingScript()) {
      PerformMicrotaskCheckpoint();
      if (!IsParsing()) {
        return;
      }
    }
    PendingScript* pending_script = nullptr;
    {
      const base::AutoReset<int> nesting_level(&script_nesting_level_,
                                               script_nesting_level_ + 1);
      pending_script = ToScriptElement(element)->Loader().PrepareScript(
          script_nesting_level_ == 1
              ? ScriptLoader::ParserBlockingInlineOption::kAllow
              : ScriptLoader::ParserBlockingInlineOption::kDeny);
    }
    if (!pending_script || !IsParsing()) {
      return;
    }
    switch (pending_script->scheduling_type()) {
      case ScriptSchedulingType::kDefer:
        scripts_after_parsing_.push_back(pending_script);
        return;
      case ScriptSchedulingType::kParserBlocking:
      case ScriptSchedulingType::kParserBlockingInline:
        CHECK(!parser_blocking_script_);
        parser_blocking_script_ = pending_script;
        if (!pending_script->IsReady()) {
          pending_script->WatchForLoad(base::BindOnce(
              [](const WeakSink& sink) {
                if (sink) {
                  sink->PendingScriptFinished();
                }
              },
              WeakSink(this)));
        }
        break;
      default:
        NOTREACHED();
    }
    if (IsExecutingScript()) {
      return;
    }
    ExecuteParsingBlockingScripts();
  }

  // HTMLParserScriptRunner::ExecuteParsingBlockingScripts(): while the
  // script that blocks the parser is ready, it runs.
  void ExecuteParsingBlockingScripts() {
    while (parser_blocking_script_ && parser_blocking_script_->IsReady() &&
           target_->GetDocument().IsScriptExecutionReady()) {
      const cppgc::Persistent<PendingScript> pending_script =
          parser_blocking_script_.Get();
      pending_script->StopWatchingForLoad();
      if (!IsExecutingScript()) {
        PerformMicrotaskCheckpoint();
        if (!IsParsing()) {
          return;
        }
      }
      parser_blocking_script_ = nullptr;
      const base::AutoReset<int> nesting_level(&script_nesting_level_,
                                               script_nesting_level_ + 1);
      pending_script->ExecuteScriptBlock();
    }
  }

  // The script that the parse waits for, or the deferred one that the end
  // waits for, is ready: the parse goes on from a task of a very high
  // priority.
  void PendingScriptFinished() {
    Window* const window = target_->GetDocument().DefaultView();
    WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
    if (!tasks) {
      return;
    }
    tasks->PostTask(
        TaskType::kInternalContinueScriptLoading,
        base::BindOnce([](const HeldSink& sink) { sink->NotifyScriptLoaded(); },
                       HeldSink(this)));
  }

  // HTMLDocumentParser::NotifyScriptLoaded().
  void NotifyScriptLoaded() {
    if (!IsParsing()) {
      return;
    }
    if (stopping_) {
      AttemptToRunDeferredScriptsAndEnd();
      return;
    }
    ExecuteParsingBlockingScripts();
    if (!IsPaused()) {
      PumpTokenizer();
    }
  }

  // AttemptToRunDeferredScriptsAndEnd(): once the deferred scripts have run,
  // the parse ends, and the parser lets go of what it held.
  void AttemptToRunDeferredScriptsAndEnd() {
    stopping_ = true;
    if (!ExecuteScriptsWaitingForParsing()) {
      return;
    }
    ended_ = true;
    parser_.reset();
  }

  // HTMLParserScriptRunner::ExecuteScriptsWaitingForParsing(): the first
  // deferred script runs once it is ready, and the next from a task of its
  // own, as SeparateDeferModuleScriptTasks has it. Returns whether none is
  // left.
  bool ExecuteScriptsWaitingForParsing() {
    if (scripts_after_parsing_.empty()) {
      return true;
    }
    if (!target_->GetDocument().IsScriptExecutionReady()) {
      return false;
    }
    PendingScript* const first = scripts_after_parsing_[0];
    if (!first->IsReady()) {
      if (!first->IsWatchingForLoad()) {
        first->WatchForLoad(base::BindOnce(
            [](const WeakSink& sink) {
              if (sink) {
                sink->PendingScriptFinished();
              }
            },
            WeakSink(this)));
      }
      return false;
    }
    const cppgc::Persistent<PendingScript> script = first;
    bool taken = false;
    scripts_after_parsing_.EraseIf(
        [&taken](PendingScript*) { return !std::exchange(taken, true); });
    script->StopWatchingForLoad();
    if (!IsExecutingScript()) {
      PerformMicrotaskCheckpoint();
    }
    {
      const base::AutoReset<int> nesting_level(&script_nesting_level_,
                                               script_nesting_level_ + 1);
      script->ExecuteScriptBlock();
    }
    if (!IsParsing()) {
      return false;
    }
    if (scripts_after_parsing_.empty()) {
      return true;
    }
    PendingScriptFinished();
    return false;
  }

  // StopParsing() of a fragment: the parse stops, its open scripts never
  // run, and the script runner drops what it waits for
  // (HTMLParserScriptRunner::Detach()).
  void Stop() {
    if (parser_) {
      parser_->Stop();
    }
    if (parser_blocking_script_) {
      parser_blocking_script_->StopWatchingForLoad();
      parser_blocking_script_->Dispose();
      parser_blocking_script_ = nullptr;
    }
    for (PendingScript* const script : scripts_after_parsing_.ToVector()) {
      script->StopWatchingForLoad();
      script->Dispose();
    }
    scripts_after_parsing_.clear();
  }

  const cppgc::Member<HtmlTreeBuilderReferences> references_;
  const cppgc::Member<Node> target_;
  const cppgc::Member<Node> ref_node_;
  // What the parser asks about each node, which it outlives.
  const std::optional<StreamingSanitizer> sanitizer_;
  const bool run_scripts_;
  std::unique_ptr<HtmlStreamParser> parser_;
  // HTMLParserScriptRunner's.
  cppgc::Member<PendingScript> parser_blocking_script_;
  HeapVector<PendingScript> scripts_after_parsing_;
  // The HTML Standard's script nesting level, one deeper while a script that
  // the stream prepares runs.
  int script_nesting_level_ = 0;
  // Whether the stream has closed, whether the parse has taken all the
  // markup and waits for the deferred scripts, and whether it has ended.
  bool finish_requested_ = false;
  bool stopping_ = false;
  bool ended_ = false;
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
      *target, ref_node, std::move(sanitizer), options.run_scripts);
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
                             const HtmlSettingOptions& requested_options,
                             bindings::ExceptionState& exception_state) {
  // An unsafe method's options go through Trusted Types first, as Blink's
  // TrustedTypesCheckForStreaming(), named as the method of Element or
  // ShadowRoot, or for one around the node, of Node.
  std::optional<HtmlSettingOptions> resolved_options = requested_options;
  if (mode == SanitizerConfiguration::Mode::kUnsafe) {
    const bool around = position == HtmlStreamPosition::kBefore ||
                        position == HtmlStreamPosition::kAfter ||
                        position == HtmlStreamPosition::kReplaceWith;
    resolved_options = TrustedTypesCheckForStreaming(
        requested_options, TrustedTypesContextOf(node.GetDocument()),
        around ? "Node" : (node.IsElementNode() ? "Element" : "ShadowRoot"),
        StreamMethodName(position), exception_state);
    if (!resolved_options) {
      return nullptr;
    }
  }
  const HtmlSettingOptions& options = *resolved_options;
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
