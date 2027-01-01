// Copyright (C) 2008 Apple Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2018 The Chromium Authors
// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's MessagePort, as Blink's runs it over a mojo message pipe,
// and the pipe itself, within the Page's process.
//
// Each port holds one end of a pipe. What a port posts goes to the other end,
// which keeps it until its port reads it. A port reads as mojo::Connector
// does: once it has started, the first message that comes while it waits
// posts a task, which dispatches that message alone, and then one task more
// for each message that waits, at the back of the queue. A port that closes
// drops what it has not read, and its peer closes itself once it has read the
// rest. A transferred port takes its end, and the messages waiting there, to
// the new port. A port whose end travels in a cycle of pipes, as one sent
// through its own pipe to its peer does, can never be read, and its peer never
// hears that it went. A port stays alive while it has
// started and is entangled, and closes when its context goes. A port belongs
// to a window's context or a worker's, and its peer may be on another thread:
// the pipe's state is held under a lock, and a port's trap posts to its own
// thread.
//
// Upstream: third_party/blink/renderer/core/messaging/message_port.h
// Upstream: third_party/blink/renderer/core/messaging/message_port.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/serialization/post_message_helper.cc
// Upstream: mojo/public/cpp/bindings/lib/connector.cc

#ifndef MITTO_DOM_MESSAGE_PORT_H_
#define MITTO_DOM_MESSAGE_PORT_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/single_thread_task_runner.h"
#include "build/build_config.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/agent_cluster_key.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/serialized_script_value.h"
#include "mitto/dom/user_activation_state.h"
#include "url/origin.h"
#include "v8/include/cppgc/cross-thread-persistent.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

#if BUILDFLAG(IS_WIN)
// base/win/windows_types.h defines PostMessage as PostMessageW, as <windows.h>
// does, which would rename the member wherever it came first. Once its guard
// has seen it, the name stays the member's.
#include "base/win/windows_types.h"
#undef PostMessage
#endif  // BUILDFLAG(IS_WIN)

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class ExecutionContext;
class MessageEvent;
class MessagePortChannel;
class SchedulerTaskContext;
struct RendererProcess;

// A message as it goes from port to port: Blink's BlinkTransferableMessage.
struct TransferableMessage {
  explicit TransferableMessage(SerializedScriptValue message);
  TransferableMessage(TransferableMessage&&);
  TransferableMessage& operator=(TransferableMessage&&);
  ~TransferableMessage();

  SerializedScriptValue message;
  std::vector<MessagePortChannel> ports;
  // For a value that some contexts may not read, the origin of the context
  // that sent it, and that context's agent cluster.
  url::Origin sender_origin;
  AgentClusterKey sender_agent_cluster;
  // The sender's user activation, if the message carries it.
  std::optional<UserActivationSnapshot> user_activation;
  // Whether it went to an end in another process than its sender's, or its
  // end, or a message that carries its end, took it to one, as mojo
  // serializes a message that leaves its process, which then keeps no
  // SharedArrayBuffer nor WebAssembly module.
  bool left_its_process = false;
  // The scheduler's state of the task that posted it, which a port that is
  // still entangled with its first peer carries to the task that dispatches
  // it, as Blink's task attribution does for a channel used to schedule. Such
  // a port is on its peer's thread, but the message may go anywhere.
  cppgc::subtle::CrossThreadPersistent<SchedulerTaskContext> task_state;
};

// One end of a pipe between two ports: Blink's MessagePortDescriptor with its
// end of a mojo message pipe. It closes its end when it goes.
class MessagePortChannel {
 public:
  static std::pair<MessagePortChannel, MessagePortChannel> CreatePair();

  MessagePortChannel();
  MessagePortChannel(const MessagePortChannel&) = delete;
  MessagePortChannel& operator=(const MessagePortChannel&) = delete;
  MessagePortChannel(MessagePortChannel&&);
  MessagePortChannel& operator=(MessagePortChannel&&);
  ~MessagePortChannel();

  bool is_valid() const { return !!pipe_; }

  // Sends `message` to the other end, which keeps it until its port reads it,
  // or drops it if that end has closed.
  void Send(TransferableMessage message);
  // Records that this end is in `process` now, that of the context whose port
  // holds it, which takes there the messages that wait at it, and those that
  // wait for the ends that they carry.
  void SetProcess(const RendererProcess& process);
  // The next message that came to this end, if one waits.
  std::optional<TransferableMessage> Take();
  size_t PendingCount() const;
  // Whether the other end has closed.
  bool PeerClosed() const;
  // Posts `notify` to `runner` once, when a message comes or the other end
  // closes, as a mojo trap does, and returns true. Returns false, and keeps
  // nothing, if a message waits or the other end has closed already. Any
  // thread may let go of `notify`.
  bool Arm(scoped_refptr<base::SingleThreadTaskRunner> runner,
           base::OnceClosure notify);
  // Closes this end: what waits here goes, and the other end hears of it.
  void Close();

 private:
  class Pipe;

  MessagePortChannel(scoped_refptr<Pipe> pipe, int side);

  scoped_refptr<Pipe> pipe_;
  int side_ = 0;
};

class MessagePort final : public EventTarget {
 public:
  // A port of `context`, a window's or a worker's, entangled with nothing
  // yet. One made where the context has gone starts out closed.
  explicit MessagePort(ExecutionContext* context);
  ~MessagePort() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  // The context that EntanglePorts() gave it, whatever realm wraps it.
  std::optional<ExecutionContext*> OwnerContext() override;

  // The members of the interface.
  void PostMessage(v8::Local<v8::Value> message,
                   const std::vector<v8::Local<v8::Object>>& transfer,
                   bindings::ExceptionState& exception_state);
  void PostMessage(v8::Local<v8::Value> message,
                   const bindings::PostMessageOptions& options,
                   bindings::ExceptionState& exception_state);
  void Start();
  void Close();

  // Holds `channel`. `initially_entangled_port` is the port at its other end
  // when a MessageChannel makes both.
  void Entangle(MessagePortChannel channel,
                MessagePort* initially_entangled_port);
  // Gives up its end, which leaves the port neutered.
  MessagePortChannel Disentangle();
  bool IsNeutered() const { return !channel_.is_valid(); }
  bool IsEntangled() const { return !closed_ && !IsNeutered(); }

  // DisentanglePorts(): the ends of `ports`, which a message transfers, or
  // nullopt after throwing Chrome's DataCloneError for a port that is null,
  // neutered or given twice.
  static std::optional<std::vector<MessagePortChannel>> DisentanglePorts(
      v8::Isolate* isolate,
      const std::vector<cppgc::Persistent<MessagePort>>& ports);
  // EntanglePorts(): a new port of `context` for each end, each held
  // until what receives it, an event or a clone, holds it, since the
  // collector does not look into a std::vector's buffer.
  static std::vector<cppgc::Persistent<MessagePort>> EntanglePorts(
      ExecutionContext* context,
      std::vector<MessagePortChannel> channels);
  // The ports that `ports` hold, which must outlive the list.
  static std::vector<MessagePort*> PortsOf(
      const std::vector<cppgc::Persistent<MessagePort>>& ports);

  // PostMessageHelper::SerializeMessageByMove(): `message` serialized with
  // `transfer`, whose objects go into `transferables`, or nullopt after
  // throwing.
  static std::optional<SerializedScriptValue> SerializeMessageByMove(
      v8::Isolate* isolate,
      v8::Local<v8::Value> message,
      const std::vector<v8::Local<v8::Object>>& transfer,
      Transferables& transferables);

 private:
  // What mojo::Connector does for the port.
  void WaitToReadMore();
  // Where a port of this thread reads, on Blink's posted-message queue.
  static scoped_refptr<base::SingleThreadTaskRunner> ReadTaskRunner();
  static void PostReadTask(
      cppgc::subtle::WeakCrossThreadPersistent<MessagePort> port,
      uint64_t generation,
      bool counted);
  static void RunReadTask(
      cppgc::subtle::WeakCrossThreadPersistent<MessagePort> port,
      uint64_t generation,
      bool counted);
  void ReadAvailableMessage();
  void Accept(TransferableMessage message);
  MessageEvent* CreateMessageEvent(TransferableMessage& message);
  void DispatchMessageEvent(TransferableMessage message);
  // OnConnectionError(): the other end has closed and nothing waits.
  void OnConnectionError();
  void OnEntangledPortDisconnected();
  // Keeps the port alive while it has started and is entangled, as Blink's
  // HasPendingActivity() does.
  void UpdateKeepAlive();

  const cppgc::WeakMember<ExecutionContext> context_;
  MessagePortChannel channel_;
  cppgc::WeakMember<MessagePort> initially_entangled_port_;
  bool started_ = false;
  bool closed_ = false;
  // The tasks that will each read a message, beside the one that a trap
  // posts.
  size_t pending_dispatch_tasks_ = 0;
  // Each time the port gives up its end, the tasks it posted for the old one
  // do nothing.
  uint64_t generation_ = 0;
  // How many messages that came while the back/forward cache kept the window
  // wait for their dispatch, which those that come after them wait behind.
  size_t dispatches_waiting_ = 0;
  CPPGC_PLUGIN_IGNORE("Close() clears it, once the context goes at the latest.")
  cppgc::Persistent<MessagePort> keep_alive_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MESSAGE_PORT_H_
