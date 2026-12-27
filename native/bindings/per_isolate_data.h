// Copyright (C) 2009 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the bindings keep for a Page's isolate: its features, the template of
// each interface, made once, the dictionaries being converted, how to make a
// DOMException and the tasks that wait for the end of a microtask checkpoint.
//
// Upstream: third_party/blink/renderer/platform/bindings/v8_per_isolate_data.h
// Upstream: third_party/blink/renderer/platform/scheduler/common/event_loop.cc

#ifndef MITTO_BINDINGS_PER_ISOLATE_DATA_H_
#define MITTO_BINDINGS_PER_ISOLATE_DATA_H_

#include <stdint.h>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/wrapper_type_info.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-template.h"

namespace mitto::bindings {

struct ExposedConstructInfo;
class ReceiverRealmScope;
class ScriptWrappable;

class PerIsolateData {
 public:
  // What the bindings need of DOMException, whose class is the DOM's, which
  // the bindings themselves cannot see.
  struct DOMExceptionHooks {
    // Makes a DOMException with `name` and `message`.
    v8::Local<v8::Value> (*create)(v8::Isolate* isolate,
                                   std::string_view name,
                                   std::string_view message) = nullptr;
    // Puts the context of a call in front of the message of `exception`, and
    // returns true, if it is a DOMException.
    bool (*add_context)(v8::Isolate* isolate,
                        v8::Local<v8::Value> exception,
                        v8::ExceptionContext context_type,
                        std::string_view class_name,
                        std::string_view property_name) = nullptr;
  };

  // Reports an exception that a page's callback threw and nothing caught, as
  // Blink's V8Initializer::MessageHandlerInMainThread() does: the window's
  // error event, and then the console. `message` is V8's message of it, which
  // says where it was thrown, and `text` what the message says, as V8 gives it
  // its message listeners (ReportException() in v8_conversions.h). An error
  // that no script threw has neither exception nor message.
  using ExceptionReporter =
      base::RepeatingCallback<void(v8::Local<v8::Value> exception,
                                   v8::Local<v8::Message> message,
                                   std::u16string text)>;

  // Tells the Session that a document reached a Known Gap, named as the
  // listing names it, such as "Navigator.prototype.getBattery".
  using KnownGapReporter = base::RepeatingCallback<void(std::string_view name)>;

  // Adds a warning to the console of the current context, as Blink's bindings
  // add one for a value set to an attribute of an enumeration that is none of
  // its strings.
  using ConsoleWarningReporter =
      base::RepeatingCallback<void(std::string_view message)>;

  // How the bindings make an object of an interface without a C++ class whose
  // nearest ancestor with a class is EventTarget, Event or UIEvent: an object
  // of that class whose wrapper is of `info`, which the DOM makes, since the
  // bindings cannot see its classes. An event takes its class's members of
  // `init`, the converted init dictionary of its constructor, which is empty
  // for one that no constructor makes.
  struct ObjectHooks {
    ScriptWrappable* (*create_event_target)(const WrapperTypeInfo& info) =
        nullptr;
    ScriptWrappable* (*create_event)(const WrapperTypeInfo& info,
                                     const std::u16string& type,
                                     v8::Local<v8::Object> init) = nullptr;
    // The handler of the event handler attribute for `type` of `receiver`,
    // into `handler`, null for none. Returns false for a receiver that has no
    // EventTarget behind it.
    bool (*get_event_handler)(v8::Isolate* isolate,
                              v8::Local<v8::Object> receiver,
                              const std::u16string& type,
                              v8::Local<v8::Value>* handler) = nullptr;
    // Sets it, null for anything that is not an object. Returns false for a
    // receiver that has no EventTarget behind it.
    bool (*set_event_handler)(v8::Isolate* isolate,
                              v8::Local<v8::Object> receiver,
                              const std::u16string& type,
                              v8::Local<v8::Value> handler) = nullptr;
    // [HTMLConstructor]: the HTMLElement() call of a custom element's
    // constructor, of an element of `wrapper_type_info`'s interface, which
    // the DOM's custom elements answer. Without it, the call throws "Illegal
    // constructor", as with no custom element defined for new.target.
    void (*html_constructor)(const v8::FunctionCallbackInfo<v8::Value>& info,
                             const WrapperTypeInfo& wrapper_type_info) =
        nullptr;
  };

  // A dictionary being converted, and the member it reads.
  struct DictionaryContext {
    std::string dictionary_name;
    std::string property_name;
  };

  // Gives `isolate` its data, with the features of its Page. The data lasts as
  // long as the returned object, which must outlive every use of the bindings
  // in the isolate.
  static std::unique_ptr<PerIsolateData> Create(v8::Isolate* isolate,
                                                RuntimeFeatureSet features);
  static PerIsolateData* From(v8::Isolate* isolate);
  // The features of the isolate's Page, or null for an isolate with no
  // PerIsolateData, such as the tree builder's test has.
  static const RuntimeFeatureSet* FeaturesOf(v8::Isolate* isolate);

  PerIsolateData(const PerIsolateData&) = delete;
  PerIsolateData& operator=(const PerIsolateData&) = delete;
  ~PerIsolateData();

  const RuntimeFeatureSet& features() const { return features_; }

  // Where ReportException() sends what it reports. Without one, it goes to
  // standard error.
  const ExceptionReporter& exception_reporter() const {
    return exception_reporter_;
  }
  void SetExceptionReporter(ExceptionReporter reporter) {
    exception_reporter_ = std::move(reporter);
  }

  // Whether the isolate's current context is a secure context, which decides
  // whether it gets the members that Web IDL's [SecureContext] puts behind
  // one (IsSecureContext() in per_context_data.h).
  bool secure_context() const;
  // Whether the isolate's current context is cross-origin isolated
  // (IsCrossOriginIsolated() in per_context_data.h).
  bool cross_origin_isolated() const;

  // The innermost ReceiverRealmScope, or null.
  ReceiverRealmScope* receiver_realm_scope() const {
    return receiver_realm_scope_;
  }
  void set_receiver_realm_scope(ReceiverRealmScope* scope) {
    receiver_realm_scope_ = scope;
  }

  // Whether the isolate's current context is a window's, for what [Exposed]
  // puts on windows alone. A Page's main thread has windows' contexts and
  // those of their worklets (IsWorklet() in per_context_data.h), and each
  // worker's thread has the worker's.
  bool is_window() const;
  void set_worker() { window_ = false; }

  // The template of an interface or a callback interface, which this makes
  // the first time.
  v8::Local<v8::FunctionTemplate> InterfaceTemplate(
      v8::Isolate* isolate,
      const WrapperTypeInfo* info);

  // The template of the plain objects that wrap a C++ object of the bindings'
  // own, such as the data of a ScriptFunction's function, which this makes the
  // first time.
  v8::Local<v8::ObjectTemplate> HolderTemplate(v8::Isolate* isolate);

  // The template of a namespace, which this makes the first time.
  v8::Local<v8::ObjectTemplate> NamespaceTemplate(v8::Isolate* isolate,
                                                  const WrapperTypeInfo* info);

  // The template of a [LegacyFactoryFunction], which this makes the first
  // time, as Blink's CreateLegacyFactoryFunctionFunction() does: its function
  // can be called with `new`, takes the factory's name and length, and
  // inherits from its interface's template.
  v8::Local<v8::FunctionTemplate> FactoryFunctionTemplate(
      v8::Isolate* isolate,
      const ExposedConstructInfo& construct);

  // The template of the function that a caller of another origin gets for a
  // [CrossOrigin] member, which `key` names, or an empty handle before
  // AddCrossOriginFunctionTemplate() has given it one, as Blink's
  // V8PerIsolateData keeps them for GetCrossOriginFunction()
  // (cross_origin_properties.h).
  v8::Local<v8::FunctionTemplate> FindCrossOriginFunctionTemplate(
      v8::Isolate* isolate,
      const void* key) const;
  void AddCrossOriginFunctionTemplate(
      v8::Isolate* isolate,
      const void* key,
      v8::Local<v8::FunctionTemplate> function_template);

  // Whether `value` is an object of the interface or of one that inherits from
  // it.
  bool HasInstance(v8::Isolate* isolate,
                   const WrapperTypeInfo& info,
                   v8::Local<v8::Value> value) const;

  // Where the bindings report Known Gaps. Without one, they report nothing.
  void SetKnownGapReporter(KnownGapReporter reporter) {
    known_gap_reporter_ = std::move(reporter);
  }

  // Where the bindings add their warnings to the console. Without one, they
  // add none.
  void SetConsoleWarningReporter(ConsoleWarningReporter reporter) {
    console_warning_reporter_ = std::move(reporter);
  }
  void ReportConsoleWarning(std::string_view message) const {
    if (console_warning_reporter_) {
      console_warning_reporter_.Run(message);
    }
  }

  // Whether the Known Gap of `number` is reached for the first time in this
  // document, which then remembers it, as Blink's UseCounter counts a feature
  // once for each document.
  bool FirstReachOfKnownGap(uint16_t number);
  // Reports a Known Gap, once for each document.
  void ReportKnownGap(uint16_t number, std::string_view name);
  // Reports a Known Gap inside a member's behaviour, which has no number of
  // the generator's, by the name the listing gives the member, such as
  // "new WebSocket", once for each document.
  void ReportKnownGapOfBehaviour(std::string_view name);
  // Forgets the Known Gaps reported, for a new document.
  void StartDocument() {
    reported_known_gaps_.clear();
    reported_behaviour_gaps_.clear();
  }

  // The private symbol under which an object keeps what the setter of the
  // Known Gap of `number` stored, or the object its getter gave.
  v8::Local<v8::Private> KnownGapPrivate(v8::Isolate* isolate, uint16_t number);

  void SetObjectHooks(ObjectHooks hooks) { object_hooks_ = hooks; }
  const ObjectHooks& object_hooks() const { return object_hooks_; }

  void SetDOMExceptionHooks(DOMExceptionHooks hooks) {
    dom_exception_hooks_ = hooks;
  }
  const DOMExceptionHooks& dom_exception_hooks() const {
    return dom_exception_hooks_;
  }

  // What OmitExceptionContextScope sets: whether an error that leaves a
  // binding call now gets no context in front of its message.
  void set_omit_exception_context(bool omit) { omit_exception_context_ = omit; }
  bool omit_exception_context() const { return omit_exception_context_; }

  // The context that ScriptRegexp compiles and runs its regular expressions
  // in, which this makes the first time, as Blink's
  // EnsureScriptRegexpContext() does, so that an isolate that never matches
  // one makes none.
  v8::Local<v8::Context> EnsureScriptRegexpContext();

  // Runs `task` once the isolate's next microtask checkpoint has run its
  // microtasks. Blink's event loop has these tasks, but goes with its isolate.
  // The Page's outlives it, and a task may hold handles of the isolate's heap,
  // so the tasks that no checkpoint ran go with this.
  void EnqueueEndOfMicrotaskCheckpointTask(base::OnceClosure task);

  // What DictionaryConversionScope keeps.
  void PushDictionaryContext(std::string_view dictionary_name);
  void SetDictionaryPropertyName(std::string_view property_name);
  void PopDictionaryContext();
  std::vector<DictionaryContext> dictionary_contexts_innermost_first() const;

 private:
  PerIsolateData(v8::Isolate* isolate, RuntimeFeatureSet features);

  static void RunEndOfMicrotaskCheckpointTasks(v8::Isolate* isolate,
                                               void* data);

  const raw_ptr<v8::Isolate> isolate_;
  const RuntimeFeatureSet features_;
  ExceptionReporter exception_reporter_;
  raw_ptr<ReceiverRealmScope> receiver_realm_scope_ = nullptr;
  bool window_ = true;
  std::map<const WrapperTypeInfo*, v8::Eternal<v8::Template>> templates_;
  v8::Eternal<v8::ObjectTemplate> holder_template_;
  std::map<const ExposedConstructInfo*, v8::Eternal<v8::FunctionTemplate>>
      factory_function_templates_;
  std::map<const void*, v8::Eternal<v8::FunctionTemplate>>
      cross_origin_function_templates_;
  DOMExceptionHooks dom_exception_hooks_;
  KnownGapReporter known_gap_reporter_;
  ConsoleWarningReporter console_warning_reporter_;
  std::vector<bool> reported_known_gaps_;
  std::set<std::string, std::less<>> reported_behaviour_gaps_;
  std::vector<v8::Eternal<v8::Private>> known_gap_privates_;
  ObjectHooks object_hooks_;
  std::vector<DictionaryContext> dictionary_contexts_;
  bool omit_exception_context_ = false;
  v8::Global<v8::Context> script_regexp_context_;
  std::vector<base::OnceClosure> end_of_microtask_checkpoint_tasks_;
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_PER_ISOLATE_DATA_H_
