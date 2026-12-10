// Copyright 2019 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page_indexed_db.h"

#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "mitto/indexed_db/engine.h"
#include "mitto/indexed_db/indexed_db_context.h"
#include "mitto/page_messages.h"

namespace mitto {
namespace {

bool HasCallNumber(IndexedDbCallOp op) {
  switch (op) {
    case IndexedDbCallOp::kGetDatabaseInfo:
    case IndexedDbCallOp::kOpen:
    case IndexedDbCallOp::kDeleteDatabase:
    case IndexedDbCallOp::kGet:
    case IndexedDbCallOp::kGetAll:
    case IndexedDbCallOp::kOpenCursor:
    case IndexedDbCallOp::kCount:
    case IndexedDbCallOp::kDeleteRange:
    case IndexedDbCallOp::kGetKeyGeneratorCurrentNumber:
    case IndexedDbCallOp::kClear:
    case IndexedDbCallOp::kPut:
    case IndexedDbCallOp::kCursorAdvance:
    case IndexedDbCallOp::kCursorContinue:
    case IndexedDbCallOp::kCursorPrefetch:
      return true;
    default:
      return false;
  }
}

}  // namespace

// blink.mojom.IDBFactoryClient of one open or delete.
class PageIndexedDb::FactoryClient final : public IndexedDbFactoryClient {
 public:
  FactoryClient(base::WeakPtr<PageIndexedDb> host,
                uint64_t call,
                uint64_t connection,
                uint64_t transaction,
                uint64_t reservation)
      : host_(std::move(host)),
        call_(call),
        connection_(connection),
        transaction_(transaction),
        reservation_(reservation) {}

  ~FactoryClient() override {
    // An open that never gave its connection frees the numbers, unless they
    // have gone with its context since.
    if (host_ && connection_ != 0 && !gave_connection_) {
      host_->FreeReservation(connection_, transaction_, reservation_);
    }
  }

  bool IsConnected() const override { return !!host_; }

  void Error(IndexedDbException code, std::u16string message) override {
    PageIndexedDbCallback callback;
    callback.op = IndexedDbCallbackOp::kError;
    callback.error = code;
    callback.message = std::move(message);
    Send(std::move(callback));
  }

  void Blocked(int64_t old_version) override {
    PageIndexedDbCallback callback;
    callback.op = IndexedDbCallbackOp::kBlocked;
    callback.old_version = old_version;
    Send(std::move(callback));
  }

  void UpgradeNeeded(std::unique_ptr<IndexedDbConnection> connection,
                     int64_t old_version,
                     const IndexedDbDatabaseMetadata& metadata) override {
    if (!host_) {
      return;
    }
    gave_connection_ = true;
    PageIndexedDbCallback callback;
    callback.op = IndexedDbCallbackOp::kUpgradeNeeded;
    callback.old_version = old_version;
    callback.metadata = metadata;
    if (!Fits(callback)) {
      // Closing the connection aborts the upgrade, whose error the Page has
      // heard already.
      FailForSize();
      DropConnection(std::move(connection));
      return;
    }
    if (!host_->AdoptConnection(connection_, reservation_,
                                std::move(connection))) {
      return;
    }
    Send(std::move(callback));
  }

  void OpenSuccess(std::unique_ptr<IndexedDbConnection> connection,
                   const IndexedDbDatabaseMetadata& metadata) override {
    if (!host_) {
      return;
    }
    PageIndexedDbCallback callback;
    callback.op = IndexedDbCallbackOp::kOpenSuccess;
    callback.metadata = metadata;
    const bool fits = Fits(callback);
    if (connection) {
      // One whose numbers have gone with its context closes.
      if (!host_->Reserved(connection_, reservation_)) {
        gave_connection_ = true;
        base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
            FROM_HERE, std::move(connection));
        return;
      }
      // Opened without an upgrade: its transaction's number was never used.
      gave_connection_ = true;
      host_->transactions_.erase(transaction_);
      if (!fits) {
        FailForSize();
        DropConnection(std::move(connection));
        return;
      }
      if (!host_->AdoptConnection(connection_, reservation_,
                                  std::move(connection))) {
        return;
      }
    } else if (!fits) {
      // After an upgrade, whose database the Page holds: it closes, as one
      // that the browser closes does.
      FailForSize();
      const auto found = host_->connections_.find(connection_);
      if (found != host_->connections_.end() && found->second) {
        base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE,
            base::BindOnce(&IndexedDbConnection::CloseAndReportForceClose,
                           found->second->AsWeakPtr(),
                           "The result is too large."));
      }
      return;
    }
    Send(std::move(callback));
  }

  void DeleteSuccess(int64_t old_version) override {
    PageIndexedDbCallback callback;
    callback.op = IndexedDbCallbackOp::kDeleteSuccess;
    callback.old_version = old_version;
    Send(std::move(callback));
  }

 private:
  void Send(PageIndexedDbCallback callback) {
    if (host_ && !failed_) {
      host_->SendReply(call_, std::move(callback));
    }
  }

  bool Fits(PageIndexedDbCallback& callback) const {
    callback.call = call_;
    return IndexedDbCallbackFits(callback);
  }

  // A database whose metadata is too large for a frame, which Chrome's larger
  // Mojo messages hold: the open fails, and hears nothing more.
  void FailForSize() {
    PageIndexedDbCallback error;
    error.op = IndexedDbCallbackOp::kError;
    error.error = IndexedDbException::kUnknownError;
    error.message = u"The result is too large.";
    Send(std::move(error));
    failed_ = true;
  }

  // Lets go of a connection that the Page never took, and of its numbers. It
  // closes in a task of its own, as a renderer's dropped remote does, rather
  // than inside the open that gave it.
  void DropConnection(std::unique_ptr<IndexedDbConnection> connection) {
    host_->FreeReservation(connection_, transaction_, reservation_);
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE, std::move(connection));
  }

  const base::WeakPtr<PageIndexedDb> host_;
  const uint64_t call_;
  // An open's: the numbers the Page gave its connection and its upgrade's
  // transaction. 0 for a delete.
  const uint64_t connection_;
  const uint64_t transaction_;
  // What the open's numbers were reserved as, 0 for a delete.
  const uint64_t reservation_;
  bool gave_connection_ = false;
  bool failed_ = false;
};

// blink.mojom.IDBDatabaseCallbacks of one connection.
class PageIndexedDb::DatabaseCallbacks final
    : public IndexedDbDatabaseCallbacks {
 public:
  DatabaseCallbacks(base::WeakPtr<PageIndexedDb> host,
                    uint64_t connection,
                    uint64_t reservation)
      : host_(std::move(host)),
        connection_(connection),
        reservation_(reservation) {}

  void ForcedClose() override {
    PageIndexedDbCallback callback;
    callback.op = IndexedDbCallbackOp::kForcedClose;
    Send(std::move(callback));
  }

  void VersionChange(int64_t old_version, int64_t new_version) override {
    PageIndexedDbCallback callback;
    callback.op = IndexedDbCallbackOp::kVersionChange;
    callback.old_version = old_version;
    callback.new_version = new_version;
    Send(std::move(callback));
  }

  void Abort(uint64_t transaction_id,
             IndexedDbException code,
             const std::u16string& message) override {
    if (Owned()) {
      host_->TransactionFinished(transaction_id);
    }
    PageIndexedDbCallback callback;
    callback.op = IndexedDbCallbackOp::kAbort;
    callback.transaction = transaction_id;
    callback.keeps_client_active = KeepsClientActiveWithout(transaction_id);
    callback.error = code;
    callback.message = message;
    Send(std::move(callback));
  }

  void Complete(uint64_t transaction_id) override {
    if (Owned()) {
      host_->TransactionFinished(transaction_id);
    }
    PageIndexedDbCallback callback;
    callback.op = IndexedDbCallbackOp::kComplete;
    callback.transaction = transaction_id;
    callback.keeps_client_active = KeepsClientActiveWithout(transaction_id);
    Send(std::move(callback));
  }

  bool DisallowInactiveClient() override {
    if (!Owned()) {
      return false;
    }
    const auto found = host_->connection_contexts_.find(connection_);
    return found != host_->connection_contexts_.end() &&
           host_->disallow_inactive_.Run(found->second);
  }

  void BadMessage(const std::string& why) override {
    if (host_) {
      host_->RefuseCall(why);
    }
  }

 private:
  // What the engine's RemoveTransaction() leaves of the version change's hold
  // as the transaction goes, just after this: a transaction that started
  // after a wait only starts in a later task, so nothing changes it between.
  bool KeepsClientActiveWithout(uint64_t transaction) const {
    if (!Owned()) {
      return false;
    }
    const auto found = host_->connections_.find(connection_);
    return found != host_->connections_.end() && found->second &&
           found->second->KeepsClientActiveWithout(transaction);
  }

  // Whether the Page still has the connection: its numbers are its open's,
  // which a context that goes frees.
  bool Owned() const {
    return host_ && host_->Reserved(connection_, reservation_);
  }

  void Send(PageIndexedDbCallback callback) {
    if (Owned()) {
      callback.connection = connection_;
      host_->SendCallback(std::move(callback));
    }
  }

  const base::WeakPtr<PageIndexedDb> host_;
  const uint64_t connection_;
  const uint64_t reservation_;
};

PageIndexedDb::PageIndexedDb(IndexedDbContext& context,
                             Send send,
                             Refuse refuse,
                             DisallowInactive disallow_inactive)
    : context_(context),
      send_(std::move(send)),
      refuse_(std::move(refuse)),
      disallow_inactive_(std::move(disallow_inactive)) {}

PageIndexedDb::~PageIndexedDb() {
  // Nothing more reaches the Page, nor this.
  weak_factory_.InvalidateWeakPtrs();
  cursors_.clear();
  std::map<uint64_t, std::unique_ptr<IndexedDbConnection>> connections =
      std::move(connections_);
  connections_.clear();
  connections.clear();
}

void PageIndexedDb::OnCall(PageIndexedDbCall call,
                           uint64_t context,
                           const std::optional<std::string>& bucket_key,
                           bool bucket_live) {
  if (HasCallNumber(call.op)) {
    if (call.call <= last_call_) {
      RefuseCall(
          base::StrCat({"IndexedDB call ", base::NumberToString(call.call),
                        " after call ", base::NumberToString(last_call_)}));
      return;
    }
    last_call_ = call.call;
  }
  switch (call.op) {
    case IndexedDbCallOp::kGetDatabaseInfo:
    case IndexedDbCallOp::kOpen:
    case IndexedDbCallOp::kDeleteDatabase:
      OnFactoryCall(std::move(call), context, bucket_key, bucket_live);
      return;
    case IndexedDbCallOp::kCreateObjectStore:
    case IndexedDbCallOp::kDeleteObjectStore:
    case IndexedDbCallOp::kPutBlob:
    case IndexedDbCallOp::kPut:
    case IndexedDbCallOp::kSetIndexKeys:
    case IndexedDbCallOp::kSetIndexKeysDone:
    case IndexedDbCallOp::kCommit:
      OnTransactionCall(std::move(call), context);
      return;
    case IndexedDbCallOp::kCursorAdvance:
    case IndexedDbCallOp::kCursorContinue:
    case IndexedDbCallOp::kCursorPrefetch:
    case IndexedDbCallOp::kCursorPrefetchReset:
    case IndexedDbCallOp::kCloseCursor:
      OnCursorCall(std::move(call), context);
      return;
    default:
      break;
  }
  const auto found = connections_.find(call.connection);
  if (found == connections_.end() || !found->second ||
      !OpenedBy(call.connection, context)) {
    RefuseCall(base::StrCat({"an IndexedDB call of connection ",
                             base::NumberToString(call.connection),
                             ", which the document or worker does not have"}));
    return;
  }
  OnDatabaseCall(std::move(call), *found->second);
}

void PageIndexedDb::OnFactoryCall(PageIndexedDbCall call,
                                  uint64_t context,
                                  const std::optional<std::string>& bucket_key,
                                  bool bucket_live) {
  if (!bucket_key) {
    RefuseCall("IndexedDB of a document whose origin may not reach it");
    return;
  }
  if (call.op == IndexedDbCallOp::kOpen) {
    if (call.version < 1 &&
        call.version != IndexedDbDatabaseMetadata::kNoVersion) {
      RefuseCall("an IndexedDB open of a version that is not valid");
      return;
    }
    if (ConnectionInUse(call.connection) ||
        transactions_.contains(call.transaction)) {
      RefuseCall(base::StrCat({"an IndexedDB open with connection ",
                               base::NumberToString(call.connection),
                               " or transaction ",
                               base::NumberToString(call.transaction),
                               ", which the Page uses already"}));
      return;
    }
    connections_.emplace(call.connection, nullptr);
    connection_contexts_.emplace(call.connection, context);
    transactions_[call.transaction].connection = call.connection;
  }
  // Numbers that a context that goes frees may come again, as a Page may give
  // them, so what loads its bucket meanwhile holds what it reserved.
  const uint64_t reservation =
      call.op == IndexedDbCallOp::kOpen ? ++last_reservation_ : 0;
  if (reservation != 0) {
    reservations_.emplace(call.connection, reservation);
  }
  if (!bucket_live) {
    FailFactoryCall(std::move(call), reservation);
    return;
  }
  // The databases of a bucket load from the Session's file before its first
  // call, as Chrome's browser opens a bucket's store.
  context_->WithBucket(
      *bucket_key,
      base::BindOnce(&PageIndexedDb::RunFactoryCall, weak_factory_.GetWeakPtr(),
                     std::move(call), reservation));
}

bool PageIndexedDb::Reserved(uint64_t connection, uint64_t reservation) const {
  const auto found = reservations_.find(connection);
  return found != reservations_.end() && found->second == reservation;
}

void PageIndexedDb::FreeReservation(uint64_t connection,
                                    uint64_t transaction,
                                    uint64_t reservation) {
  if (!Reserved(connection, reservation)) {
    return;
  }
  reservations_.erase(connection);
  connections_.erase(connection);
  connection_contexts_.erase(connection);
  transactions_.erase(transaction);
}

void PageIndexedDb::FailFactoryCall(PageIndexedDbCall call,
                                    uint64_t reservation) {
  static constexpr char16_t kMessage[] = u"Internal error.";
  if (call.op == IndexedDbCallOp::kGetDatabaseInfo) {
    PageIndexedDbCallback answer;
    answer.op = IndexedDbCallbackOp::kDatabaseInfo;
    answer.error = IndexedDbException::kUnknownError;
    answer.message = kMessage;
    SendReply(call.call, std::move(answer));
    return;
  }
  // The client frees an open's numbers as it goes.
  FactoryClient client(weak_factory_.GetWeakPtr(), call.call,
                       call.op == IndexedDbCallOp::kOpen ? call.connection : 0,
                       call.op == IndexedDbCallOp::kOpen ? call.transaction : 0,
                       reservation);
  client.Error(IndexedDbException::kUnknownError, kMessage);
}

void PageIndexedDb::RunFactoryCall(PageIndexedDbCall call,
                                   uint64_t reservation,
                                   IndexedDbBucket& bucket) {
  switch (call.op) {
    case IndexedDbCallOp::kGetDatabaseInfo:
      bucket.GetDatabaseInfo(ReplyTo(call.call));
      return;
    case IndexedDbCallOp::kOpen: {
      // The context that asked has gone while the databases loaded, and its
      // connection's numbers with it.
      if (!Reserved(call.connection, reservation)) {
        return;
      }
      const auto context = connection_contexts_.find(call.connection);
      const base::WeakPtr<PageIndexedDb> self = weak_factory_.GetWeakPtr();
      bucket.Open(
          std::move(call.name), call.version, call.transaction,
          IndexedDbClientToken(reinterpret_cast<uintptr_t>(this),
                               context->second),
          std::make_unique<FactoryClient>(self, call.call, call.connection,
                                          call.transaction, reservation),
          std::make_unique<DatabaseCallbacks>(self, call.connection,
                                              reservation));
      return;
    }
    case IndexedDbCallOp::kDeleteDatabase:
      bucket.DeleteDatabase(
          std::move(call.name),
          std::make_unique<FactoryClient>(weak_factory_.GetWeakPtr(), call.call,
                                          /*connection=*/0,
                                          /*transaction=*/0,
                                          /*reservation=*/0));
      return;
    default:
      NOTREACHED();
  }
}

void PageIndexedDb::OnDatabaseCall(PageIndexedDbCall call,
                                   IndexedDbConnection& connection) {
  switch (call.op) {
    case IndexedDbCallOp::kCreateTransaction:
      if (transactions_.contains(call.transaction)) {
        RefuseCall(base::StrCat({"IndexedDB transaction ",
                                 base::NumberToString(call.transaction),
                                 ", which the Page uses already"}));
        return;
      }
      if (connection.IsConnected()) {
        transactions_[call.transaction].connection = call.connection;
      }
      connection.CreateTransaction(call.transaction, call.scope, call.mode,
                                   call.durability);
      return;
    case IndexedDbCallOp::kVersionChangeIgnored:
      connection.VersionChangeIgnored();
      return;
    case IndexedDbCallOp::kGet:
      connection.Get(call.transaction, call.object_store_id, call.index_id,
                     std::move(call.key_range), call.key_only,
                     ReplyTo(call.call));
      return;
    case IndexedDbCallOp::kGetAll:
      connection.GetAll(
          call.transaction, call.object_store_id, call.index_id,
          std::move(call.key_range), call.result_type, call.count,
          call.direction,
          base::BindRepeating(&PageIndexedDb::SendReply,
                              weak_factory_.GetWeakPtr(), call.call));
      return;
    case IndexedDbCallOp::kOpenCursor:
      if (cursors_.contains(call.cursor)) {
        RefuseCall(base::StrCat({"IndexedDB cursor ",
                                 base::NumberToString(call.cursor),
                                 ", which the Page uses already"}));
        return;
      }
      connection.OpenCursor(
          call.transaction, call.object_store_id, call.index_id,
          std::move(call.key_range), call.direction, call.key_only,
          call.task_type,
          base::BindOnce(&PageIndexedDb::AdoptCursor,
                         weak_factory_.GetWeakPtr(), call.cursor,
                         connection_contexts_.at(call.connection)),
          ReplyTo(call.call));
      return;
    case IndexedDbCallOp::kCount:
      connection.Count(call.transaction, call.object_store_id, call.index_id,
                       std::move(call.key_range), ReplyTo(call.call));
      return;
    case IndexedDbCallOp::kDeleteRange:
      connection.DeleteRange(call.transaction, call.object_store_id,
                             std::move(call.key_range), ReplyTo(call.call));
      return;
    case IndexedDbCallOp::kGetKeyGeneratorCurrentNumber:
      connection.GetKeyGeneratorCurrentNumber(
          call.transaction, call.object_store_id, ReplyTo(call.call));
      return;
    case IndexedDbCallOp::kClear:
      connection.Clear(call.transaction, call.object_store_id,
                       ReplyTo(call.call));
      return;
    case IndexedDbCallOp::kCreateIndex:
      connection.CreateIndex(call.transaction, call.object_store_id,
                             std::move(call.index));
      return;
    case IndexedDbCallOp::kDeleteIndex:
      connection.DeleteIndex(call.transaction, call.object_store_id,
                             call.index_id);
      return;
    case IndexedDbCallOp::kRenameIndex:
      connection.RenameIndex(call.transaction, call.object_store_id,
                             call.index_id, std::move(call.name));
      return;
    case IndexedDbCallOp::kRenameObjectStore:
      connection.RenameObjectStore(call.transaction, call.object_store_id,
                                   std::move(call.name));
      return;
    case IndexedDbCallOp::kAbort:
      connection.Abort(call.transaction);
      return;
    case IndexedDbCallOp::kDidBecomeInactive:
      // The library knows what the Page's back/forward cache keeps.
      return;
    case IndexedDbCallOp::kCloseConnection: {
      std::unique_ptr<IndexedDbConnection> closed =
          std::move(connections_.at(call.connection));
      connections_.erase(call.connection);
      connection_contexts_.erase(call.connection);
      reservations_.erase(call.connection);
      std::erase_if(transactions_, [&call](const auto& entry) {
        return entry.second.connection == call.connection;
      });
      // Closing aborts what the connection still runs, as a dropped remote
      // does.
      closed.reset();
      return;
    }
    default:
      NOTREACHED();
  }
}

void PageIndexedDb::OnTransactionCall(PageIndexedDbCall call,
                                      uint64_t context) {
  IndexedDbTransaction* const transaction =
      FindTransaction(call.transaction, context);
  // A transaction that finished has gone with its interface, which drops
  // what comes after.
  if (!transaction) {
    return;
  }
  switch (call.op) {
    case IndexedDbCallOp::kCreateObjectStore:
      transaction->CreateObjectStore(call.object_store_id, std::move(call.name),
                                     std::move(call.key_path),
                                     call.auto_increment);
      return;
    case IndexedDbCallOp::kDeleteObjectStore:
      transaction->DeleteObjectStore(call.object_store_id);
      return;
    case IndexedDbCallOp::kPutBlob:
      if (transaction->mode() == IndexedDbTransactionMode::kReadOnly) {
        transaction->connection().ReportBadMessage(
            "Attempted to Put on readonly txn.");
        return;
      }
      if (!transactions_.at(call.transaction)
               .put_blobs.Add(std::move(call.blob_part))) {
        RefuseCall("a part of an IndexedDB blob that no put holds");
      }
      return;
    case IndexedDbCallOp::kPut:
      if (!transactions_.at(call.transaction)
               .put_blobs.PutInto({&call.value})) {
        RefuseCall("an IndexedDB put whose blobs did not come");
        return;
      }
      transaction->Put(call.object_store_id, std::move(call.value),
                       std::move(call.key), call.put_mode,
                       std::move(call.index_keys), ReplyTo(call.call));
      return;
    case IndexedDbCallOp::kSetIndexKeys:
      transaction->SetIndexKeys(call.object_store_id,
                                std::move(call.primary_key),
                                std::move(call.index_keys));
      return;
    case IndexedDbCallOp::kSetIndexKeysDone:
      transaction->SetIndexKeysDone();
      return;
    case IndexedDbCallOp::kCommit:
      transaction->Commit(call.num_errors_handled);
      return;
    default:
      NOTREACHED();
  }
}

void PageIndexedDb::OnCursorCall(PageIndexedDbCall call, uint64_t context) {
  const auto found = cursors_.find(call.cursor);
  if (found == cursors_.end() || found->second.context != context) {
    if (call.op != IndexedDbCallOp::kCloseCursor) {
      RefuseCall(base::StrCat(
          {"a call of IndexedDB cursor ", base::NumberToString(call.cursor),
           ", which the document or worker does not have"}));
    }
    return;
  }
  IndexedDbCursor& cursor = *found->second.cursor;
  bool valid = true;
  switch (call.op) {
    case IndexedDbCallOp::kCursorAdvance:
      valid = cursor.Advance(call.count, ReplyTo(call.call));
      break;
    case IndexedDbCallOp::kCursorContinue:
      valid = cursor.Continue(std::move(call.key), std::move(call.primary_key),
                              ReplyTo(call.call));
      break;
    case IndexedDbCallOp::kCursorPrefetch:
      cursor.Prefetch(call.count, ReplyTo(call.call));
      break;
    case IndexedDbCallOp::kCursorPrefetchReset:
      valid = cursor.PrefetchReset(call.count);
      break;
    case IndexedDbCallOp::kCloseCursor:
      cursors_.erase(found);
      return;
    default:
      NOTREACHED();
  }
  if (!valid) {
    RefuseCall(base::StrCat({"a call of IndexedDB cursor ",
                             base::NumberToString(call.cursor),
                             " that no renderer makes"}));
  }
}

bool PageIndexedDb::OpenedBy(uint64_t connection, uint64_t context) const {
  const auto found = connection_contexts_.find(connection);
  return found != connection_contexts_.end() && found->second == context;
}

bool PageIndexedDb::ConnectionInUse(uint64_t connection) const {
  return connections_.contains(connection);
}

IndexedDbTransaction* PageIndexedDb::FindTransaction(uint64_t transaction,
                                                     uint64_t context) {
  const auto found = transactions_.find(transaction);
  if (found == transactions_.end() ||
      !OpenedBy(found->second.connection, context)) {
    return nullptr;
  }
  const auto connection = connections_.find(found->second.connection);
  if (connection == connections_.end() || !connection->second) {
    return nullptr;
  }
  return connection->second->GetTransaction(transaction);
}

bool PageIndexedDb::AdoptConnection(
    uint64_t id,
    uint64_t reservation,
    std::unique_ptr<IndexedDbConnection> connection) {
  const auto found = connections_.find(id);
  if (found == connections_.end() || !Reserved(id, reservation)) {
    // The context that opened it has gone, as a frame's does when its element
    // leaves the document: it closes, in a task of its own rather than inside
    // the open that gave it, whose upgrade transaction may be running its
    // tasks.
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE, std::move(connection));
    return false;
  }
  found->second = std::move(connection);
  return true;
}

void PageIndexedDb::ForgetContexts(const std::set<uint64_t>& contexts) {
  std::vector<std::unique_ptr<IndexedDbConnection>> closing;
  for (auto it = connection_contexts_.begin();
       it != connection_contexts_.end();) {
    if (!contexts.contains(it->second)) {
      ++it;
      continue;
    }
    const uint64_t connection = it->first;
    const auto found = connections_.find(connection);
    if (found != connections_.end()) {
      closing.push_back(std::move(found->second));
      connections_.erase(found);
    }
    reservations_.erase(connection);
    std::erase_if(transactions_, [connection](const auto& entry) {
      return entry.second.connection == connection;
    });
    it = connection_contexts_.erase(it);
  }
  std::erase_if(cursors_, [&contexts](const auto& entry) {
    return contexts.contains(entry.second.context);
  });
  // Closing aborts what each connection still runs.
  closing.clear();
}

void PageIndexedDb::DidBecomeInactive(uint64_t context) {
  for (const auto& [id, connection_context] : connection_contexts_) {
    if (connection_context != context) {
      continue;
    }
    const auto found = connections_.find(id);
    if (found == connections_.end() || !found->second) {
      continue;
    }
    if (found->second->KeepsClientActive()) {
      disallow_inactive_.Run(context);
    } else {
      found->second->DidBecomeInactive();
    }
  }
}

void PageIndexedDb::AdoptCursor(uint64_t id,
                                uint64_t context,
                                std::unique_ptr<IndexedDbCursor> cursor) {
  if (cursors_.contains(id)) {
    RefuseCall(base::StrCat({"IndexedDB cursor ", base::NumberToString(id),
                             ", which the Page uses already"}));
    return;
  }
  cursors_.emplace(id, Cursor{context, std::move(cursor)});
}

void PageIndexedDb::TransactionFinished(uint64_t transaction) {
  transactions_.erase(transaction);
}

base::OnceCallback<void(PageIndexedDbCallback)> PageIndexedDb::ReplyTo(
    uint64_t call) {
  return base::BindOnce(&PageIndexedDb::SendReply, weak_factory_.GetWeakPtr(),
                        call);
}

void PageIndexedDb::SendReply(uint64_t call, PageIndexedDbCallback answer) {
  answer.call = call;
  SendCallback(std::move(answer));
}

void PageIndexedDb::SendCallback(PageIndexedDbCallback callback) {
  const bool get_all = callback.op == IndexedDbCallbackOp::kGetAllResult;
  // A getAll() that failed for its size hears nothing more, though its
  // records go on coming until the last.
  if (get_all && failed_get_alls_.contains(callback.call)) {
    if (callback.done) {
      failed_get_alls_.erase(callback.call);
    }
    return;
  }
  if (!IndexedDbCallbackFits(callback)) {
    // Only an entry far past what Chrome sends at once gets here: what the
    // Page hears instead is an error of the call, which ends it.
    if (get_all && !callback.done) {
      failed_get_alls_.insert(callback.call);
    }
    PageIndexedDbCallback error;
    error.op = callback.op;
    if (callback.op == IndexedDbCallbackOp::kUpgradeNeeded ||
        callback.op == IndexedDbCallbackOp::kOpenSuccess) {
      // These carry no error: the factory's own answer does.
      error.op = IndexedDbCallbackOp::kError;
    }
    error.call = callback.call;
    error.connection = callback.connection;
    error.transaction = callback.transaction;
    error.error = IndexedDbException::kUnknownError;
    error.message = u"The result is too large.";
    error.done = true;
    callback = std::move(error);
  }
  for (const IndexedDbValue* const value : callback.Values()) {
    SendIndexedDbBlobs(*value, [this, &callback](IndexedDbBlobPart part) {
      PageIndexedDbCallback blob;
      blob.op = IndexedDbCallbackOp::kBlob;
      blob.call = callback.call;
      blob.blob_part = std::move(part);
      send_.Run(EncodeFrame(PageMessage::kIndexedDbCallback,
                            EncodeIndexedDbCallback(blob)));
    });
  }
  send_.Run(EncodeFrame(PageMessage::kIndexedDbCallback,
                        EncodeIndexedDbCallback(callback)));
}

void PageIndexedDb::RefuseCall(std::string why) {
  refuse_.Run(std::move(why));
}

}  // namespace mitto
