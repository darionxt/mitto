// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The operators of Observable that give an Observable and need no inner
// subscription: takeUntil(), map(), filter(), take(), drop(), inspect() and
// finally(), as Blink's. Each gives an Observable whose subscribe steps are a
// SubscribeDelegate: on each subscription, it subscribes to the source with
// an internal observer of its own, unsubscribed by the new subscriber's
// signal, which gives on to that subscriber what the source gives, as the
// operator changes it. The callbacks it takes are made when the operator is
// called, as Blink's bindings make them, so that each subscription calls the
// same one.
//
// Upstream: third_party/blink/renderer/core/dom/observable.cc

#include <cstdint>
#include <optional>
#include <variant>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/observable.h"
#include "mitto/dom/observable_callback.h"
#include "mitto/dom/observable_internal_observer.h"
#include "mitto/dom/subscriber.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// What Blink's InvokeAndCatch() gives: what the callback returned, or what it
// threw.
struct CallbackResult {
  bool threw;
  v8::Local<v8::Value> value;
};

// Blink's InvokeAndCatch(): calls `callback` with `arguments`. Gives nothing
// when a worker's forced termination stopped it, which then unwinds.
std::optional<CallbackResult> InvokeAndCatch(
    v8::Isolate* isolate,
    ObservableCallback* callback,
    base::span<v8::Local<v8::Value>> arguments = {}) {
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Value> result;
  if (callback->Invoke(isolate, arguments).ToLocal(&result)) {
    return CallbackResult{.threw = false, .value = result};
  }
  if (!try_catch.HasCaught() || !try_catch.CanContinue()) {
    return std::nullopt;
  }
  const v8::Local<v8::Value> exception = try_catch.Exception();
  try_catch.Reset();
  return CallbackResult{.threw = true, .value = exception};
}

// The index that map() and filter() give their callbacks: an unsigned long
// long, as a JavaScript number.
v8::Local<v8::Value> IndexValue(v8::Isolate* isolate, uint64_t index) {
  return v8::Number::New(isolate, static_cast<double>(index));
}

bool IsContextValid(ExecutionContext* script_state) {
  return !ValidContextOf(v8::Isolate::GetCurrent(), script_state).IsEmpty();
}

ObservableCallback* CallbackOrNull(
    v8::Isolate* isolate,
    const std::optional<v8::Local<v8::Function>>& function) {
  return function ? bindings::MakeGarbageCollected<ObservableCallback>(
                        isolate, *function)
                  : nullptr;
}

ObservableCallback* MakeCallback(v8::Local<v8::Function> function) {
  return bindings::MakeGarbageCollected<ObservableCallback>(
      v8::Isolate::GetCurrent(), function);
}

class OperatorDropSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorDropSubscribeDelegate(Observable* source_observable,
                                uint64_t number_to_drop)
      : source_observable_(source_observable),
        number_to_drop_(number_to_drop) {}
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    source_observable_->SubscribeWithNativeObserver(
        script_state,
        bindings::MakeGarbageCollected<SourceInternalObserver>(
            subscriber, script_state, number_to_drop_),
        subscriber->Signal());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(source_observable_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  class SourceInternalObserver final : public ObservableInternalObserver {
   public:
    SourceInternalObserver(Subscriber* subscriber,
                           ExecutionContext* script_state,
                           uint64_t number_to_drop)
        : subscriber_(subscriber),
          script_state_(script_state),
          number_to_drop_(number_to_drop) {
      CHECK(subscriber_);
    }

    void Next(v8::Local<v8::Value> value) override {
      if (number_to_drop_ > 0) {
        --number_to_drop_;
        return;
      }

      CHECK_EQ(number_to_drop_, 0ull);
      subscriber_->Next(value);
    }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      subscriber_->Error(script_state_.Get(), error);
    }
    void Complete() override { subscriber_->Complete(script_state_.Get()); }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(subscriber_);
      visitor->Trace(script_state_);
      ObservableInternalObserver::Trace(visitor);
    }

   private:
    const cppgc::Member<Subscriber> subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
    uint64_t number_to_drop_;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  const uint64_t number_to_drop_;
};

class OperatorTakeSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorTakeSubscribeDelegate(Observable* source_observable,
                                uint64_t number_to_take)
      : source_observable_(source_observable),
        number_to_take_(number_to_take) {}
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    if (number_to_take_ == 0) {
      subscriber->Complete(script_state);
      return;
    }

    source_observable_->SubscribeWithNativeObserver(
        script_state,
        bindings::MakeGarbageCollected<SourceInternalObserver>(
            subscriber, script_state, number_to_take_),
        subscriber->Signal());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(source_observable_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  class SourceInternalObserver final : public ObservableInternalObserver {
   public:
    SourceInternalObserver(Subscriber* subscriber,
                           ExecutionContext* script_state,
                           uint64_t number_to_take)
        : subscriber_(subscriber),
          script_state_(script_state),
          number_to_take_(number_to_take) {
      CHECK(subscriber_);
      CHECK_GT(number_to_take_, 0ull);
    }

    void Next(v8::Local<v8::Value> value) override {
      CHECK_GT(number_to_take_, 0ull);
      // This can run script, which may detach the context, but nothing below
      // relies on a valid context.
      subscriber_->Next(value);
      --number_to_take_;

      if (!number_to_take_) {
        subscriber_->Complete(script_state_.Get());
      }
    }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      subscriber_->Error(script_state_.Get(), error);
    }
    void Complete() override { subscriber_->Complete(script_state_.Get()); }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(subscriber_);
      visitor->Trace(script_state_);
      ObservableInternalObserver::Trace(visitor);
    }

   private:
    const cppgc::Member<Subscriber> subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
    uint64_t number_to_take_;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  const uint64_t number_to_take_;
};

class OperatorFilterSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorFilterSubscribeDelegate(Observable* source_observable,
                                  ObservableCallback* predicate)
      : source_observable_(source_observable), predicate_(predicate) {}
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    source_observable_->SubscribeWithNativeObserver(
        script_state,
        bindings::MakeGarbageCollected<SourceInternalObserver>(
            subscriber, script_state, predicate_.Get()),
        subscriber->Signal());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(source_observable_);
    visitor->Trace(predicate_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  class SourceInternalObserver final : public ObservableInternalObserver {
   public:
    SourceInternalObserver(Subscriber* subscriber,
                           ExecutionContext* script_state,
                           ObservableCallback* predicate)
        : subscriber_(subscriber),
          script_state_(script_state),
          predicate_(predicate) {
      CHECK(subscriber_);
      CHECK(predicate_);
    }

    void Next(v8::Local<v8::Value> value) override {
      // Nothing runs in a realm whose context has gone.
      if (!IsContextValid(script_state_.Get())) {
        return;
      }

      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      v8::Local<v8::Value> arguments[] = {value, IndexValue(isolate, idx_++)};
      const std::optional<CallbackResult> matches =
          InvokeAndCatch(isolate, predicate_.Get(), arguments);
      if (!matches) {
        return;
      }
      if (matches->threw) {
        subscriber_->Error(script_state_.Get(), matches->value);
        return;
      }

      // The predicate's value, as a boolean, which converting cannot throw.
      if (matches->value->BooleanValue(isolate)) {
        subscriber_->Next(value);
      }
    }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      subscriber_->Error(script_state_.Get(), error);
    }
    void Complete() override { subscriber_->Complete(script_state_.Get()); }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(subscriber_);
      visitor->Trace(script_state_);
      visitor->Trace(predicate_);
      ObservableInternalObserver::Trace(visitor);
    }

   private:
    uint64_t idx_ = 0;
    const cppgc::Member<Subscriber> subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
    const cppgc::Member<ObservableCallback> predicate_;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  const cppgc::Member<ObservableCallback> predicate_;
};

class OperatorMapSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorMapSubscribeDelegate(Observable* source_observable,
                               ObservableCallback* mapper)
      : source_observable_(source_observable), mapper_(mapper) {}
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    source_observable_->SubscribeWithNativeObserver(
        script_state,
        bindings::MakeGarbageCollected<SourceInternalObserver>(
            subscriber, script_state, mapper_.Get()),
        subscriber->Signal());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(source_observable_);
    visitor->Trace(mapper_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  class SourceInternalObserver final : public ObservableInternalObserver {
   public:
    SourceInternalObserver(Subscriber* subscriber,
                           ExecutionContext* script_state,
                           ObservableCallback* mapper)
        : subscriber_(subscriber),
          script_state_(script_state),
          mapper_(mapper) {
      CHECK(subscriber_);
      CHECK(mapper_);
    }

    void Next(v8::Local<v8::Value> value) override {
      // Nothing runs in a realm whose context has gone.
      if (!IsContextValid(script_state_.Get())) {
        return;
      }

      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      v8::Local<v8::Value> arguments[] = {value, IndexValue(isolate, idx_++)};
      const std::optional<CallbackResult> mapped_value =
          InvokeAndCatch(isolate, mapper_.Get(), arguments);
      if (!mapped_value) {
        return;
      }
      if (mapped_value->threw) {
        subscriber_->Error(script_state_.Get(), mapped_value->value);
        return;
      }

      subscriber_->Next(mapped_value->value);
    }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      subscriber_->Error(script_state_.Get(), error);
    }
    void Complete() override { subscriber_->Complete(script_state_.Get()); }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(subscriber_);
      visitor->Trace(script_state_);
      visitor->Trace(mapper_);
      ObservableInternalObserver::Trace(visitor);
    }

   private:
    uint64_t idx_ = 0;
    const cppgc::Member<Subscriber> subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
    const cppgc::Member<ObservableCallback> mapper_;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  const cppgc::Member<ObservableCallback> mapper_;
};

class OperatorTakeUntilSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorTakeUntilSubscribeDelegate(Observable* source_observable,
                                     Observable* notifier)
      : source_observable_(source_observable), notifier_(notifier) {}
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    notifier_->SubscribeWithNativeObserver(
        script_state,
        bindings::MakeGarbageCollected<NotifierInternalObserver>(subscriber,
                                                                 script_state),
        subscriber->Signal());

    // If the notifier emits a value or an error at once, which makes the
    // subscriber inactive, the source is not subscribed to at all.
    if (!subscriber->Active()) {
      return;
    }

    source_observable_->SubscribeWithNativeObserver(
        script_state,
        bindings::MakeGarbageCollected<SourceInternalObserver>(subscriber,
                                                               script_state),
        subscriber->Signal());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(source_observable_);
    visitor->Trace(notifier_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  // The internal observer of the subscription to the source, which gives on
  // all that the source gives. Once the source's subscription ends, it
  // completes the outer subscriber, whose signal aborting unsubscribes from
  // the notifier.
  class SourceInternalObserver final : public ObservableInternalObserver {
   public:
    SourceInternalObserver(Subscriber* outer_subscriber,
                           ExecutionContext* script_state)
        : outer_subscriber_(outer_subscriber), script_state_(script_state) {
      CHECK(outer_subscriber_);
    }

    void Next(v8::Local<v8::Value> value) override {
      outer_subscriber_->Next(value);
    }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      outer_subscriber_->Error(script_state_.Get(), error);
    }
    void Complete() override {
      outer_subscriber_->Complete(script_state_.Get());
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(outer_subscriber_);
      visitor->Trace(script_state_);
      ObservableInternalObserver::Trace(visitor);
    }

   private:
    const cppgc::Member<Subscriber> outer_subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
  };

  // The internal observer of the subscription to the notifier, which
  // completes the outer subscriber once the notifier emits a value or an
  // error: only that it does matters, not what it gives.
  class NotifierInternalObserver final : public ObservableInternalObserver {
   public:
    NotifierInternalObserver(Subscriber* outer_subscriber,
                             ExecutionContext* script_state)
        : outer_subscriber_(outer_subscriber), script_state_(script_state) {
      CHECK(outer_subscriber_);
    }
    void Next(v8::Local<v8::Value>) override {
      outer_subscriber_->Complete(script_state_.Get());
    }
    void Error(ExecutionContext*, v8::Local<v8::Value>) override {
      outer_subscriber_->Complete(script_state_.Get());
    }
    void Complete() override {}

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(outer_subscriber_);
      visitor->Trace(script_state_);
      ObservableInternalObserver::Trace(visitor);
    }

   private:
    const cppgc::Member<Subscriber> outer_subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  // The Observable whose first value or error unsubscribes from the source.
  const cppgc::Member<Observable> notifier_;
};

// The subscribe steps of what finally() gives: the callback is a teardown of
// each subscription, which runs as it closes, for whatever reason.
class OperatorFinallySubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorFinallySubscribeDelegate(Observable* source_observable,
                                   ObservableCallback* callback)
      : source_observable_(source_observable), callback_(callback) {}
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    subscriber->AddTeardown(callback_.Get());
    source_observable_->SubscribeWithNativeObserver(
        script_state,
        bindings::MakeGarbageCollected<SourceInternalObserver>(subscriber,
                                                               script_state),
        subscriber->Signal());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(source_observable_);
    visitor->Trace(callback_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  class SourceInternalObserver final : public ObservableInternalObserver {
   public:
    SourceInternalObserver(Subscriber* subscriber,
                           ExecutionContext* script_state)
        : subscriber_(subscriber), script_state_(script_state) {
      CHECK(subscriber_);
    }

    void Next(v8::Local<v8::Value> value) override { subscriber_->Next(value); }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      subscriber_->Error(script_state_.Get(), error);
    }
    void Complete() override { subscriber_->Complete(script_state_.Get()); }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(subscriber_);
      visitor->Trace(script_state_);
      ObservableInternalObserver::Trace(visitor);
    }

   private:
    const cppgc::Member<Subscriber> subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  const cppgc::Member<ObservableCallback> callback_;
};

// The subscribe steps of what inspect() gives, which taps what the source
// gives with the callbacks of an ObservableInspector, as an observer's, before
// giving it on, and adds two:
//   1. subscribe, which runs as each subscription starts, before the source is
//      subscribed to. What it throws goes to the subscriber's error steps,
//      which close the subscription.
//   2. abort, which runs only when the consumer unsubscribes, not when the
//      source completes or errors (see SourceInternalObserver::Error()).
class OperatorInspectSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorInspectSubscribeDelegate(Observable* source_observable,
                                   ObservableCallback* next_callback,
                                   ObservableCallback* error_callback,
                                   ObservableCallback* complete_callback,
                                   ObservableCallback* subscribe_callback,
                                   ObservableCallback* abort_callback)
      : source_observable_(source_observable),
        next_callback_(next_callback),
        error_callback_(error_callback),
        complete_callback_(complete_callback),
        subscribe_callback_(subscribe_callback),
        abort_callback_(abort_callback) {}
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    if (subscribe_callback_) {
      // Nothing runs in a realm whose context has gone.
      if (!IsContextValid(script_state)) {
        return;
      }

      const std::optional<CallbackResult> result =
          InvokeAndCatch(v8::Isolate::GetCurrent(), subscribe_callback_.Get());
      if (!result) {
        return;
      }
      if (result->threw) {
        subscriber->Error(script_state, result->value);
        return;
      }
    }

    AbortSignal::AlgorithmHandle* abort_algorithm_handle = nullptr;
    if (abort_callback_) {
      abort_algorithm_handle = subscriber->Signal()->AddWeakAlgorithm(
          bindings::MakeGarbageCollected<InspectorAbortHandlerAlgorithm>(
              abort_callback_.Get(), subscriber->Signal()));
    }

    // The subscribe callback ran without throwing: the source is subscribed
    // to now.
    source_observable_->SubscribeWithNativeObserver(
        script_state,
        bindings::MakeGarbageCollected<SourceInternalObserver>(
            subscriber, script_state, abort_algorithm_handle,
            next_callback_.Get(), error_callback_.Get(),
            complete_callback_.Get()),
        subscriber->Signal());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(source_observable_);
    visitor->Trace(next_callback_);
    visitor->Trace(error_callback_);
    visitor->Trace(complete_callback_);
    visitor->Trace(subscribe_callback_);
    visitor->Trace(abort_callback_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  class InspectorAbortHandlerAlgorithm final : public AbortSignal::Algorithm {
   public:
    InspectorAbortHandlerAlgorithm(ObservableCallback* abort_handler,
                                   AbortSignal* signal)
        : abort_handler_(abort_handler), signal_(signal) {
      CHECK(abort_handler_);
      CHECK(signal_);
    }

    void Run() override {
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      const v8::HandleScope handle_scope(isolate);
      v8::Local<v8::Value> arguments[] = {signal_->Reason()};
      abort_handler_->InvokeAndReportException(isolate, arguments);
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(abort_handler_);
      visitor->Trace(signal_);
      Algorithm::Trace(visitor);
    }

   private:
    // The callback that runs when the signal aborts.
    const cppgc::Member<ObservableCallback> abort_handler_;
    // The signal whose reason the callback gets.
    const cppgc::Member<AbortSignal> signal_;
  };

  class SourceInternalObserver final : public ObservableInternalObserver {
   public:
    SourceInternalObserver(Subscriber* subscriber,
                           ExecutionContext* script_state,
                           AbortSignal::AlgorithmHandle* abort_algorithm_handle,
                           ObservableCallback* next_callback,
                           ObservableCallback* error_callback,
                           ObservableCallback* complete_callback)
        : subscriber_(subscriber),
          script_state_(script_state),
          abort_algorithm_handle_(abort_algorithm_handle),
          next_callback_(next_callback),
          error_callback_(error_callback),
          complete_callback_(complete_callback) {
      CHECK(subscriber_);
      // Any of the callbacks may be null, as the page may give none of them.
    }

    void ResetAbortAlgorithm() {
      if (!abort_algorithm_handle_) {
        return;
      }

      subscriber_->Signal()->RemoveWeakAlgorithm(abort_algorithm_handle_);
      abort_algorithm_handle_ = nullptr;
    }

    void Next(v8::Local<v8::Value> value) override {
      if (!next_callback_) {
        subscriber_->Next(value);
        return;
      }

      // Nothing runs in a realm whose context has gone.
      if (!IsContextValid(script_state_.Get())) {
        return;
      }

      // The callback may detach the context, but nothing below relies on a
      // valid context.
      v8::Local<v8::Value> arguments[] = {value};
      const std::optional<CallbackResult> result = InvokeAndCatch(
          v8::Isolate::GetCurrent(), next_callback_.Get(), arguments);
      if (!result) {
        return;
      }
      if (result->threw) {
        // See Error() for why.
        ResetAbortAlgorithm();
        subscriber_->Error(script_state_.Get(), result->value);
      }

      subscriber_->Next(value);
    }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      // The abort callback is for the consumer's unsubscribing only, not the
      // source's: once the source errors or completes, the subscriber's
      // signal is about to abort for the source's reasons, so the algorithm
      // comes off it first.
      ResetAbortAlgorithm();

      if (!error_callback_) {
        subscriber_->Error(script_state_.Get(), error);
        return;
      }

      if (!IsContextValid(script_state_.Get())) {
        return;
      }

      v8::Local<v8::Value> arguments[] = {error};
      const std::optional<CallbackResult> result = InvokeAndCatch(
          v8::Isolate::GetCurrent(), error_callback_.Get(), arguments);
      if (!result) {
        return;
      }
      if (result->threw) {
        subscriber_->Error(script_state_.Get(), result->value);
      }

      subscriber_->Error(script_state_.Get(), error);
    }
    void Complete() override {
      // See Error() for why.
      ResetAbortAlgorithm();

      if (!complete_callback_) {
        subscriber_->Complete(script_state_.Get());
        return;
      }

      if (!IsContextValid(script_state_.Get())) {
        return;
      }

      const std::optional<CallbackResult> result =
          InvokeAndCatch(v8::Isolate::GetCurrent(), complete_callback_.Get());
      if (!result) {
        return;
      }
      if (result->threw) {
        subscriber_->Error(script_state_.Get(), result->value);
      }

      subscriber_->Complete(script_state_.Get());
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(subscriber_);
      visitor->Trace(script_state_);
      visitor->Trace(abort_algorithm_handle_);
      visitor->Trace(next_callback_);
      visitor->Trace(error_callback_);
      visitor->Trace(complete_callback_);
      ObservableInternalObserver::Trace(visitor);
    }

   private:
    const cppgc::Member<Subscriber> subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
    // What keeps the abort callback's algorithm, which the signal holds only
    // weakly.
    cppgc::Member<AbortSignal::AlgorithmHandle> abort_algorithm_handle_;
    const cppgc::Member<ObservableCallback> next_callback_;
    const cppgc::Member<ObservableCallback> error_callback_;
    const cppgc::Member<ObservableCallback> complete_callback_;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  const cppgc::Member<ObservableCallback> next_callback_;
  const cppgc::Member<ObservableCallback> error_callback_;
  const cppgc::Member<ObservableCallback> complete_callback_;
  const cppgc::Member<ObservableCallback> subscribe_callback_;
  const cppgc::Member<ObservableCallback> abort_callback_;
};

}  // namespace

Observable* Observable::TakeUntil(Observable* notifier) {
  // Mirrors this one until `notifier` emits a value or an error.
  return bindings::MakeGarbageCollected<Observable>(
      nullptr,
      bindings::MakeGarbageCollected<OperatorTakeUntilSubscribeDelegate>(
          this, notifier));
}

Observable* Observable::Map(v8::Local<v8::Function> mapper) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorMapSubscribeDelegate>(
                   this, MakeCallback(mapper)));
}

Observable* Observable::Filter(v8::Local<v8::Function> predicate) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorFilterSubscribeDelegate>(
                   this, MakeCallback(predicate)));
}

Observable* Observable::Take(uint64_t number_to_take) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorTakeSubscribeDelegate>(
                   this, number_to_take));
}

Observable* Observable::Drop(uint64_t number_to_drop) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorDropSubscribeDelegate>(
                   this, number_to_drop));
}

Observable* Observable::Inspect(
    const bindings::ObserverCallbackOrObservableInspector& inspect_observer) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  ObservableCallback* subscribe_callback = nullptr;
  ObservableCallback* next_callback = nullptr;
  ObservableCallback* error_callback = nullptr;
  ObservableCallback* complete_callback = nullptr;
  ObservableCallback* abort_callback = nullptr;
  std::visit(
      absl::Overload{
          [&](v8::Local<v8::Function> next) {
            next_callback = MakeCallback(next);
          },
          [&](const bindings::ObservableInspector& inspector) {
            subscribe_callback = CallbackOrNull(isolate, inspector.subscribe);
            next_callback = CallbackOrNull(isolate, inspector.next);
            error_callback = CallbackOrNull(isolate, inspector.error);
            complete_callback = CallbackOrNull(isolate, inspector.complete);
            abort_callback = CallbackOrNull(isolate, inspector.abort);
          },
      },
      inspect_observer);

  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorInspectSubscribeDelegate>(
                   this, next_callback, error_callback, complete_callback,
                   subscribe_callback, abort_callback));
}

Observable* Observable::Finally(v8::Local<v8::Function> callback) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorFinallySubscribeDelegate>(
                   this, MakeCallback(callback)));
}

}  // namespace mitto
