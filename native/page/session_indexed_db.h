// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The IndexedDB of a context through the Page's Session: of the Page's
// documents on the main thread, one after another, or of a dedicated worker on
// its thread. Each call goes over the channel with a number that the
// SessionSender takes for the whole Page, as it does those of connections,
// transactions and cursors, and what answers it, or what the Session tells a
// connection, comes back as a task of its own, on the context's database
// access queue, which Blink binds IndexedDB's interfaces to.
//
// Upstream: third_party/blink/renderer/modules/indexeddb/idb_factory.cc

#ifndef MITTO_PAGE_SESSION_INDEXED_DB_H_
#define MITTO_PAGE_SESSION_INDEXED_DB_H_

#include <stdint.h>

#include <map>
#include <set>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/indexed_db_host.h"
#include "mitto/page/session_sender.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class SessionIndexedDb final : public IndexedDbHost {
 public:
  SessionIndexedDb();
  SessionIndexedDb(const SessionIndexedDb&) = delete;
  SessionIndexedDb& operator=(const SessionIndexedDb&) = delete;
  ~SessionIndexedDb() override;

  // On the context's thread, before the first call: what sends its frames
  // and routes what answers them, the queue that brings it, and how the Page
  // refuses what the Session sent.
  void SetSender(scoped_refptr<SessionSender> sender,
                 scoped_refptr<base::SingleThreadTaskRunner> runner,
                 base::RepeatingCallback<void(std::string why)> refuse);

  // IndexedDbHost, on the context's thread. A worker's commits once, as its
  // ID:
  uint64_t NextNumber() override;
  void Ask(PageIndexedDbCall call, Answer answer) override;
  void Tell(PageIndexedDbCall call) override;
  void ListenToConnection(uint64_t connection, Answer listener) override;
  void StopListening(uint64_t connection) override;
  void DocumentCommitted(uint64_t document) override;

  // The back/forward cache keeps the document, whose window is `window`: what
  // the Session sends it waits among the window's held tasks until Resume().
  void Freeze(ExecutionContext& window);
  void Resume();
  // The document has gone from the cache: what it asked, held or opened goes
  // unheard, and nothing that its objects still ask reaches the Session.
  void DocumentGone();
  // Whether a document, this one or one before it, has asked anything here, so
  // that objects of it may still call this.
  bool Used() const;
  // Whether a connection of the document heard of a version change and is
  // open, which keeps the document out of the back/forward cache.
  bool HeardVersionChange() const { return !version_changes_.empty(); }

  // From a task of its own: what the Session sent the document or worker
  // that `host` stands for, which goes unheard once another has its place.
  void OnCallback(uint64_t host, PageIndexedDbCallback callback);

 private:
  // What waited while the document was kept, or behind what did.
  void OnHeldCallback(uint64_t host, PageIndexedDbCallback callback);
  void HandleCallback(PageIndexedDbCallback callback);

 public:
 private:
  void Send(const PageIndexedDbCall& call);
  // Answers a call that could not be sent.
  void AnswerTooLarge(Answer answer, PageIndexedDbCallback too_large);

  // Whether `call` names a connection, a transaction or a cursor of a
  // document before, which has gone with it.
  bool NamesWhatWent(const PageIndexedDbCall& call) const;

  scoped_refptr<SessionSender> sender_;
  scoped_refptr<base::SingleThreadTaskRunner> runner_;
  base::RepeatingCallback<void(std::string)> refuse_;
  // The document or worker, which every call names, and the sender's number
  // of its host.
  uint64_t document_ = kNoDocument;
  // Whether a document has asked anything here.
  bool used_ = false;
  // The window that the back/forward cache keeps frozen, or null.
  cppgc::WeakPersistent<ExecutionContext> frozen_;
  // How many callbacks wait, while the document is kept or since, which those
  // that come after them wait behind.
  size_t held_ = 0;
  // 0 while no document is there.
  uint64_t host_ = 0;
  // A number the Page took when the document committed: what names the
  // connections, transactions and cursors of the documents before, whose
  // numbers are smaller, goes unsent.
  uint64_t first_number_ = 0;
  struct Call {
    Answer answer;
    // The blobs of the values that answer it next.
    IndexedDbBlobs blobs;
  };
  std::map<uint64_t, Call> calls_;
  std::map<uint64_t, Answer> listeners_;
  // The connections that HeardVersionChange() counts.
  std::set<uint64_t> version_changes_;
  // The connection of each open that waits for its end, whose route the
  // Session's callbacks take from when the open goes.
  std::map<uint64_t, uint64_t> opens_;
  // The connection of each transaction, which an abort names.
  std::map<uint64_t, uint64_t> transaction_connections_;
  base::WeakPtrFactory<SessionIndexedDb> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_PAGE_SESSION_INDEXED_DB_H_
