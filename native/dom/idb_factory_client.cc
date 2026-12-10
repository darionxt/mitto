// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
// 1. Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//
// THIS SOFTWARE IS PROVIDED BY GOOGLE INC. AND ITS CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL GOOGLE INC.
// OR ITS CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/idb_factory_client.h"

#include <utility>

#include "mitto/dom/idb_event_dispatcher.h"
#include "mitto/dom/idb_metadata.h"
#include "mitto/dom/idb_open_db_request.h"
#include "mitto/dom/idb_request.h"
#include "mitto/dom/indexed_db_host.h"
#include "mitto/dom/window_task.h"

namespace mitto {

IDBFactoryClient::IDBFactoryClient(IDBOpenDBRequest* request,
                                   IndexedDbHost* host,
                                   uint64_t connection)
    : request_(request), host_(host), connection_(connection) {}

IDBFactoryClient::~IDBFactoryClient() = default;

void IDBFactoryClient::OnAnswer(PageIndexedDbCallback answer) {
  const bool gives_connection =
      connection_ != 0 && !connection_given_ &&
      (answer.op == IndexedDbCallbackOp::kUpgradeNeeded ||
       answer.op == IndexedDbCallbackOp::kOpenSuccess);
  if (gives_connection) {
    connection_given_ = true;
  }
  const bool taken = Deliver(answer);
  if (gives_connection && !taken) {
    // Nothing holds the connection, which closes, as Blink drops the remote
    // of a database that no IDBDatabase took.
    PageIndexedDbCall call;
    call.op = IndexedDbCallOp::kCloseConnection;
    call.connection = connection_;
    host_->Tell(std::move(call));
  }
}

bool IDBFactoryClient::Deliver(const PageIndexedDbCallback& answer) {
  // Held while listeners run, after Detach() too.
  const cppgc::Persistent<IDBOpenDBRequest> request(request_.Get());
  if (!request) {
    return false;
  }
  bool taken = false;
  const bool ran = RunInContext(request->GetExecutionContext(), [&] {
    switch (answer.op) {
      case IndexedDbCallbackOp::kError:
        Detach();
        // When the Session clears a transaction's tasks, the task of this
        // call may go with them, which needs no answer.
        if (answer.error != IndexedDbException::kIgnorableAbortError) {
          request->OnDBFactoryError(
              MakeIDBException(answer.error, answer.message));
        }
        return;
      case IndexedDbCallbackOp::kBlocked:
        // More answers come: upgradeneeded, success or an error.
        request->OnBlocked(answer.old_version);
        return;
      case IndexedDbCallbackOp::kUpgradeNeeded:
        // Success or an error follows.
        taken = request->OnUpgradeNeeded(
            answer.old_version,
            IDBDatabaseMetadata::FromMessage(answer.metadata), answer.data_loss,
            answer.message);
        return;
      case IndexedDbCallbackOp::kOpenSuccess:
        Detach();
        taken = request->OnOpenDBSuccess(
            IDBDatabaseMetadata::FromMessage(answer.metadata));
        return;
      case IndexedDbCallbackOp::kDeleteSuccess:
        Detach();
        request->OnDeleteDBSuccess(answer.old_version);
        return;
      default:
        // The host gives an open or a delete nothing else.
        return;
    }
  });
  if (!ran) {
    // The context went, which detaches Blink's client.
    Detach();
  }
  return taken;
}

}  // namespace mitto
