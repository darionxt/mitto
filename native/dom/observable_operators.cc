// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The operators of Observable that give an Observable: takeUntil(), map(),
// filter(), take(), drop(), flatMap(), switchMap(), inspect(), catch() and
// finally(), as Blink's. Each gives an Observable whose subscribe steps are a
// SubscribeDelegate: on each subscription, it subscribes to the source with
// an internal observer of its own, unsubscribed by the new subscriber's
// signal, which gives on to that subscriber what the source gives, as the
// operator changes it. flatMap(), switchMap() and catch() also convert what
// their callback gives into an inner Observable, as from() does, and give on
// what it gives through an inner subscription. The callbacks it takes are
// made when the operator is called, as Blink's bindings make them, so that
// each subscription calls the same one.
//
// Upstream: third_party/blink/renderer/core/dom/observable.cc

#include <stddef.h>

#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/types/expected.h"
#include "mitto/bindings/exception_context.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/abort_controller.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/observable.h"
#include "mitto/dom/observable_callback.h"
#include "mitto/dom/observable_internal_observer.h"
#include "mitto/dom/subscriber.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace {

// The index that map() and filter() give their callbacks: an unsigned long
// long, as a JavaScript number.
v8::Local<v8::Value> IndexValue(v8::Isolate* isolate, uint64_t index) {
  return v8::Number::New(isolate, static_cast<double>(index));
}

bool IsContextValid(ExecutionContext* script_state) {
  return !ValidContextOf(v8::Isolate::GetCurrent(), script_state).IsEmpty();
}

// A value of script on the heap, which a HeapVector can hold.
class ScriptValueHolder final
    : public cppgc::GarbageCollected<ScriptValueHolder> {
 public:
  ScriptValueHolder(v8::Isolate* isolate, v8::Local<v8::Value> value)
      : value_(isolate, value) {}
  v8::Local<v8::Value> Value(v8::Isolate* isolate) const {
    return value_.Get(isolate);
  }
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(value_); }

 private:
  const v8::TracedReference<v8::Value> value_;
};

// Values of script on the heap, first in first out. Taking the first leaves
// its slot empty, where Blink's HeapVector moves the rest, and the empty slots
// go once they are half of the vector, so that each value costs constant time
// on average.
class ScriptValueQueue {
 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(values_); }

  bool empty() const { return head_ == values_.size(); }

  void push_back(v8::Isolate* isolate, v8::Local<v8::Value> value) {
    values_.push_back(
        bindings::MakeGarbageCollected<ScriptValueHolder>(isolate, value));
  }

  v8::Local<v8::Value> TakeFirst(v8::Isolate* isolate) {
    CHECK(!empty());
    const v8::Local<v8::Value> value = values_[head_]->Value(isolate);
    values_.set(head_++, nullptr);
    if (empty()) {
      values_.clear();
      head_ = 0;
    } else if (head_ * 2 >= values_.size()) {
      values_.EraseIf([](ScriptValueHolder* holder) { return !holder; });
      head_ = 0;
    }
    return value;
  }

 private:
  HeapVector<ScriptValueHolder> values_;
  // The slot of the first value, before which every slot is empty.
  size_t head_ = 0;
};

// The subscribe steps of the Observable that drop() gives.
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

// The subscribe steps of the Observable that take() gives.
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

// The subscribe steps of the Observable that filter() gives.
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
      const auto matches = predicate_->InvokeAndCatch(isolate, arguments);
      if (!matches) {
        return;
      }
      if (!matches->has_value()) {
        subscriber_->Error(script_state_.Get(), matches->error());
        return;
      }

      // The predicate's value, as a boolean, which converting cannot throw.
      if (matches->value()->BooleanValue(isolate)) {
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

// The subscribe steps of the Observable that map() gives.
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
      const auto mapped_value = mapper_->InvokeAndCatch(isolate, arguments);
      if (!mapped_value) {
        return;
      }
      if (!mapped_value->has_value()) {
        subscriber_->Error(script_state_.Get(), mapped_value->error());
        return;
      }

      subscriber_->Next(mapped_value->value());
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

// The subscribe steps of the Observable that takeUntil() gives.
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

      const auto result =
          subscribe_callback_->InvokeAndCatch(v8::Isolate::GetCurrent());
      if (!result) {
        return;
      }
      if (!result->has_value()) {
        subscriber->Error(script_state, result->error());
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
      const auto result =
          next_callback_->InvokeAndCatch(v8::Isolate::GetCurrent(), arguments);
      if (!result) {
        return;
      }
      if (!result->has_value()) {
        // See Error() for why.
        ResetAbortAlgorithm();
        subscriber_->Error(script_state_.Get(), result->error());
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
      const auto result =
          error_callback_->InvokeAndCatch(v8::Isolate::GetCurrent(), arguments);
      if (!result) {
        return;
      }
      if (!result->has_value()) {
        subscriber_->Error(script_state_.Get(), result->error());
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

      const auto result =
          complete_callback_->InvokeAndCatch(v8::Isolate::GetCurrent());
      if (!result) {
        return;
      }
      if (!result->has_value()) {
        subscriber_->Error(script_state_.Get(), result->error());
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

// Converts what the callback of flatMap(), switchMap() or catch() gave into
// an Observable, as Observable.from() does, and gives it, or else none. What
// the conversion throws goes to `subscriber` as an error, with the context of
// the operator named `property_name` in front of its message, as Blink's
// ApplyContextToException() puts it.
Observable* InnerObservableFrom(v8::Isolate* isolate,
                                v8::Local<v8::Context> context,
                                v8::Local<v8::Value> value,
                                Subscriber* subscriber,
                                ExecutionContext* script_state,
                                std::string_view property_name) {
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  Observable* const inner_observable = Observable::From(value, exception_state);
  if (!try_catch.HasCaught()) {
    return inner_observable;
  }
  // Nothing more runs once script is terminating.
  if (!try_catch.CanContinue()) {
    return nullptr;
  }

  const v8::Local<v8::Value> exception = try_catch.Exception();
  const v8::Context::Scope scope(context);
  if (exception->IsObject()) {
    bindings::ApplyContextToException(isolate, exception.As<v8::Object>(),
                                      v8::ExceptionContext::kOperation,
                                      "Observable", property_name);
  }
  subscriber->Error(script_state, exception);
  return nullptr;
}

// The subscribe steps of what catch() gives, which mirrors the source until
// it gives an error: then the callback maps the error to an Observable, as
// from() converts what it gives, which the subscription mirrors from then on.
class OperatorCatchSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorCatchSubscribeDelegate(Observable* source_observable,
                                 ObservableCallback* catch_callback)
      : source_observable_(source_observable),
        catch_callback_(catch_callback) {}
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    source_observable_->SubscribeWithNativeObserver(
        script_state,
        bindings::MakeGarbageCollected<SourceInternalObserver>(
            subscriber, script_state, catch_callback_.Get()),
        subscriber->Signal());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(source_observable_);
    visitor->Trace(catch_callback_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  class SourceInternalObserver final : public ObservableInternalObserver {
   public:
    SourceInternalObserver(Subscriber* outer_subscriber,
                           ExecutionContext* script_state,
                           ObservableCallback* catch_callback)
        : outer_subscriber_(outer_subscriber),
          script_state_(script_state),
          catch_callback_(catch_callback) {
      CHECK(outer_subscriber_);
      CHECK(catch_callback_);
    }

    void Next(v8::Local<v8::Value> value) override {
      outer_subscriber_->Next(value);
    }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      // Nothing runs in a realm whose context has gone.
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      v8::Local<v8::Context> context;
      if (!ValidContextOf(isolate, script_state_.Get()).ToLocal(&context)) {
        return;
      }

      // What the callback gives, which must convert to an Observable.
      v8::Local<v8::Value> arguments[] = {error};
      const auto mapped_value =
          catch_callback_->InvokeAndCatch(isolate, arguments);
      if (!mapped_value) {
        return;
      }
      if (!mapped_value->has_value()) {
        outer_subscriber_->Error(script_state_.Get(), mapped_value->error());
        return;
      }

      const v8::Context::Scope scope(context);
      Observable* const inner_observable = InnerObservableFrom(
          isolate, context, mapped_value->value(), outer_subscriber_.Get(),
          script_state_.Get(), "catch");
      if (!inner_observable) {
        return;
      }

      inner_observable->SubscribeWithNativeObserver(
          script_state_.Get(),
          bindings::MakeGarbageCollected<InnerCatchHandlerObserver>(
              outer_subscriber_.Get(), script_state_.Get()),
          outer_subscriber_->Signal());
    }
    void Complete() override {
      outer_subscriber_->Complete(script_state_.Get());
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(outer_subscriber_);
      visitor->Trace(script_state_);
      visitor->Trace(catch_callback_);
      ObservableInternalObserver::Trace(visitor);
    }

   private:
    // The internal observer of the subscription to the Observable that the
    // callback gave, which gives on all that it gives.
    class InnerCatchHandlerObserver final : public ObservableInternalObserver {
     public:
      InnerCatchHandlerObserver(Subscriber* outer_subscriber,
                                ExecutionContext* script_state)
          : outer_subscriber_(outer_subscriber), script_state_(script_state) {}

      void Next(v8::Local<v8::Value> value) override {
        outer_subscriber_->Next(value);
      }
      void Error(ExecutionContext* script_state,
                 v8::Local<v8::Value> value) override {
        outer_subscriber_->Error(script_state, value);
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

    const cppgc::Member<Subscriber> outer_subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
    const cppgc::Member<ObservableCallback> catch_callback_;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  const cppgc::Member<ObservableCallback> catch_callback_;
};

// The subscribe steps of what switchMap() gives: the mapper maps each value
// of the source to an inner Observable, as from() converts what it gives, and
// each value unsubscribes from the inner Observable of the one before.
class OperatorSwitchMapSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorSwitchMapSubscribeDelegate(Observable* source_observable,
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
    SourceInternalObserver(Subscriber* outer_subscriber,
                           ExecutionContext* script_state,
                           ObservableCallback* mapper)
        : outer_subscriber_(outer_subscriber),
          script_state_(script_state),
          mapper_(mapper) {
      CHECK(outer_subscriber_);
      CHECK(mapper_);
    }

    void Next(v8::Local<v8::Value> value) override {
      // The inner subscription of the value before ends.
      if (active_inner_abort_controller_) {
        active_inner_abort_controller_->Abort(std::nullopt);
      }

      active_inner_abort_controller_ = AbortController::Create();

      SwitchMapProcessNextValueSteps(value);
    }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      outer_subscriber_->Error(script_state_.Get(), error);
    }
    void Complete() override {
      outer_subscription_has_completed_ = true;

      // An active inner subscription completes the outer one as it ends.
      if (!active_inner_abort_controller_) {
        outer_subscriber_->Complete(script_state_.Get());
      }
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(outer_subscriber_);
      visitor->Trace(script_state_);
      visitor->Trace(mapper_);
      visitor->Trace(active_inner_abort_controller_);
      ObservableInternalObserver::Trace(visitor);
    }

    // The switchmap process next value steps.
    void SwitchMapProcessNextValueSteps(v8::Local<v8::Value> value) {
      // Nothing runs in a realm whose context has gone.
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      v8::Local<v8::Context> context;
      if (!ValidContextOf(isolate, script_state_.Get()).ToLocal(&context)) {
        return;
      }

      // The first index is 1, as Blink gives it.
      v8::Local<v8::Value> arguments[] = {value, IndexValue(isolate, ++idx_)};
      const auto result = mapper_->InvokeAndCatch(isolate, arguments);
      if (!result) {
        return;
      }
      if (!result->has_value()) {
        outer_subscriber_->Error(script_state_.Get(), result->error());
        return;
      }

      // Blink names map() in the context of what the conversion throws.
      Observable* const inner_observable = InnerObservableFrom(
          isolate, context, result->value(), outer_subscriber_.Get(),
          script_state_.Get(), "map");
      if (!inner_observable) {
        return;
      }

      // A later value that the mapper or the conversion gave the source, whose
      // inner Observable completed at once, has left no controller. Chrome's
      // renderer crashes on that, as Blink reads the controller's signal
      // regardless. Nothing is subscribed to here, as the later value has
      // superseded this one.
      if (!active_inner_abort_controller_) {
        return;
      }

      // The inner subscription ends with the outer one, or once the next value
      // comes. A later value whose inner subscription is still active has
      // replaced the controller, which this one shares, as in Blink.
      AbortSignal* const signal = AbortSignal::CreateComposite(
          {outer_subscriber_->Signal(),
           active_inner_abort_controller_->Signal()});

      inner_observable->SubscribeWithNativeObserver(
          script_state_.Get(),
          bindings::MakeGarbageCollected<InnerSwitchMapObserver>(
              outer_subscriber_.Get(), this),
          signal);
    }

    void InnerObservableCompleted() {
      if (outer_subscription_has_completed_) {
        outer_subscriber_->Complete(script_state_.Get());
        return;
      }

      active_inner_abort_controller_ = nullptr;
    }

   private:
    // The internal observer of the subscription to an inner Observable, which
    // gives on its values and its error, and tells the source's internal
    // observer once it completes.
    class InnerSwitchMapObserver final : public ObservableInternalObserver {
     public:
      InnerSwitchMapObserver(Subscriber* outer_subscriber,
                             SourceInternalObserver* source_observer)
          : outer_subscriber_(outer_subscriber),
            source_observer_(source_observer) {}

      void Next(v8::Local<v8::Value> value) override {
        outer_subscriber_->Next(value);
      }
      void Error(ExecutionContext* script_state,
                 v8::Local<v8::Value> value) override {
        outer_subscriber_->Error(script_state, value);
      }
      void Complete() override { source_observer_->InnerObservableCompleted(); }

      void Trace(cppgc::Visitor* visitor) const override {
        visitor->Trace(outer_subscriber_);
        visitor->Trace(source_observer_);
        ObservableInternalObserver::Trace(visitor);
      }

     private:
      const cppgc::Member<Subscriber> outer_subscriber_;
      const cppgc::Member<SourceInternalObserver> source_observer_;
    };

    uint64_t idx_ = 0;
    const cppgc::Member<Subscriber> outer_subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
    const cppgc::Member<ObservableCallback> mapper_;

    // What ends the active inner subscription, or none while there is none.
    cppgc::Member<AbortController> active_inner_abort_controller_;

    // Whether the source has completed, which leaves the outer subscription
    // to complete once the active inner one does.
    bool outer_subscription_has_completed_ = false;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  const cppgc::Member<ObservableCallback> mapper_;
};

// The subscribe steps of what flatMap() gives: the mapper maps each value of
// the source to an inner Observable, as from() converts what it gives, which
// are subscribed to one at a time, in order, the values that come meanwhile
// waiting in a queue.
class OperatorFlatMapSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorFlatMapSubscribeDelegate(Observable* source_observable,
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
    SourceInternalObserver(Subscriber* outer_subscriber,
                           ExecutionContext* script_state,
                           ObservableCallback* mapper)
        : outer_subscriber_(outer_subscriber),
          script_state_(script_state),
          mapper_(mapper) {
      CHECK(outer_subscriber_);
      CHECK(mapper_);
    }

    void Next(v8::Local<v8::Value> value) override {
      if (active_inner_subscription_) {
        queue_.push_back(v8::Isolate::GetCurrent(), value);
        return;
      }

      active_inner_subscription_ = true;

      FlatMapProcessNextValueSteps(value);
    }
    void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
      outer_subscriber_->Error(script_state_.Get(), error);
    }
    void Complete() override {
      outer_subscription_has_completed_ = true;

      if (!active_inner_subscription_ && queue_.empty()) {
        outer_subscriber_->Complete(script_state_.Get());
      }
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(outer_subscriber_);
      visitor->Trace(script_state_);
      visitor->Trace(mapper_);
      visitor->Trace(queue_);
      ObservableInternalObserver::Trace(visitor);
    }

    // The flatmap process next value steps. They can run again from within:
    // an inner Observable that completes as it is subscribed to processes the
    // next value in the queue before its subscription returns.
    void FlatMapProcessNextValueSteps(v8::Local<v8::Value> value) {
      // Nothing runs in a realm whose context has gone.
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      v8::Local<v8::Context> context;
      if (!ValidContextOf(isolate, script_state_.Get()).ToLocal(&context)) {
        return;
      }

      // The first index is 1, as Blink gives it.
      v8::Local<v8::Value> arguments[] = {value, IndexValue(isolate, ++idx_)};
      const auto mapped_value = mapper_->InvokeAndCatch(isolate, arguments);
      if (!mapped_value) {
        return;
      }
      if (!mapped_value->has_value()) {
        outer_subscriber_->Error(script_state_.Get(), mapped_value->error());
        return;
      }

      Observable* const inner_observable = InnerObservableFrom(
          isolate, context, mapped_value->value(), outer_subscriber_.Get(),
          script_state_.Get(), "flatMap");
      if (!inner_observable) {
        return;
      }

      inner_observable->SubscribeWithNativeObserver(
          script_state_.Get(),
          bindings::MakeGarbageCollected<InnerFlatMapObserver>(
              outer_subscriber_.Get(), this),
          outer_subscriber_->Signal());
    }

    // Can run again from within, as the steps above can.
    void InnerObservableCompleted() {
      if (!queue_.empty()) {
        FlatMapProcessNextValueSteps(
            queue_.TakeFirst(v8::Isolate::GetCurrent()));
        return;
      }

      // Once the queue is empty and the last inner Observable has completed,
      // the outer subscription completes, if the source has.
      active_inner_subscription_ = false;
      if (outer_subscription_has_completed_) {
        outer_subscriber_->Complete(script_state_.Get());
      }
    }

   private:
    // The internal observer of the subscription to each inner Observable,
    // which gives on its values and its error, and tells the source's
    // internal observer once it completes, so that the next value in the
    // queue is processed.
    class InnerFlatMapObserver final : public ObservableInternalObserver {
     public:
      InnerFlatMapObserver(Subscriber* outer_subscriber,
                           SourceInternalObserver* source_observer)
          : outer_subscriber_(outer_subscriber),
            source_observer_(source_observer) {}

      void Next(v8::Local<v8::Value> value) override {
        outer_subscriber_->Next(value);
      }
      void Error(ExecutionContext* script_state,
                 v8::Local<v8::Value> value) override {
        outer_subscriber_->Error(script_state, value);
      }
      void Complete() override { source_observer_->InnerObservableCompleted(); }

      void Trace(cppgc::Visitor* visitor) const override {
        visitor->Trace(outer_subscriber_);
        visitor->Trace(source_observer_);
        ObservableInternalObserver::Trace(visitor);
      }

     private:
      const cppgc::Member<Subscriber> outer_subscriber_;
      const cppgc::Member<SourceInternalObserver> source_observer_;
    };

    uint64_t idx_ = 0;
    const cppgc::Member<Subscriber> outer_subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
    const cppgc::Member<ObservableCallback> mapper_;

    // The values that the source gives while an inner subscription is
    // active, each passed to the mapper in turn. They are on the heap, as the
    // collector traces them while scripts run (heap_vector.h).
    ScriptValueQueue queue_;

    bool active_inner_subscription_ = false;

    // Whether the source has completed, which leaves the outer subscription
    // to complete once the queue is empty and no inner one is active.
    bool outer_subscription_has_completed_ = false;
  };

  // The Observable that this one mirrors, when it is subscribed to.
  const cppgc::Member<Observable> source_observable_;
  const cppgc::Member<ObservableCallback> mapper_;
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
                   this, bindings::MakeGarbageCollected<ObservableCallback>(
                             v8::Isolate::GetCurrent(), mapper)));
}

Observable* Observable::Filter(v8::Local<v8::Function> predicate) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorFilterSubscribeDelegate>(
                   this, bindings::MakeGarbageCollected<ObservableCallback>(
                             v8::Isolate::GetCurrent(), predicate)));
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

Observable* Observable::FlatMap(v8::Local<v8::Function> mapper,
                                bindings::ExceptionState&) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorFlatMapSubscribeDelegate>(
                   this, bindings::MakeGarbageCollected<ObservableCallback>(
                             v8::Isolate::GetCurrent(), mapper)));
}

Observable* Observable::SwitchMap(v8::Local<v8::Function> mapper,
                                  bindings::ExceptionState&) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr,
      bindings::MakeGarbageCollected<OperatorSwitchMapSubscribeDelegate>(
          this, bindings::MakeGarbageCollected<ObservableCallback>(
                    v8::Isolate::GetCurrent(), mapper)));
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
            next_callback = bindings::MakeGarbageCollected<ObservableCallback>(
                isolate, next);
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

Observable* Observable::CatchImpl(v8::Local<v8::Function> callback,
                                  bindings::ExceptionState&) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorCatchSubscribeDelegate>(
                   this, bindings::MakeGarbageCollected<ObservableCallback>(
                             v8::Isolate::GetCurrent(), callback)));
}

Observable* Observable::Finally(v8::Local<v8::Function> callback) {
  return bindings::MakeGarbageCollected<Observable>(
      nullptr, bindings::MakeGarbageCollected<OperatorFinallySubscribeDelegate>(
                   this, bindings::MakeGarbageCollected<ObservableCallback>(
                             v8::Isolate::GetCurrent(), callback)));
}

}  // namespace mitto
