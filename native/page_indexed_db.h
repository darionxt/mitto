// Copyright 2019 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The library's side of a Page's IndexedDB, on the network thread: it serves
// what the Page's IDBFactory, IDBDatabase, IDBTransaction and IDBCursor ask,
// as the browser serves a renderer over blink.mojom's interfaces, from the
// Session's databases of the bucket that the call names, of the storage key of
// the Page's document, which the library works out itself. Where Mojo hands an
// interface over, the Page names it by a number of its own: a connection and
// its upgrade's transaction in its open, a transaction in its creation, a
// cursor in its opening.
//
// Upstream: content/browser/indexed_db/instance/bucket_context.cc
// Upstream: content/browser/indexed_db/instance/connection.cc

#ifndef MITTO_PAGE_INDEXED_DB_H_
#define MITTO_PAGE_INDEXED_DB_H_

#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "mitto/indexed_db_messages.h"

namespace mitto {

class IndexedDbBucket;
class IndexedDbConnection;
class IndexedDbContext;
class IndexedDbCursor;
class IndexedDbTransaction;

class PageIndexedDb {
 public:
  using Send = base::RepeatingCallback<void(std::string frame)>;
  using Refuse = base::RepeatingCallback<void(std::string why)>;
  // Whether the Page's context `context` is active: one that the Page's
  // back/forward cache keeps is not, and goes from the cache, from a later
  // task.
  using DisallowInactive = base::RepeatingCallback<bool(uint64_t context)>;

  PageIndexedDb(IndexedDbContext& context,
                Send send,
                Refuse refuse,
                DisallowInactive disallow_inactive);
  PageIndexedDb(const PageIndexedDb&) = delete;
  PageIndexedDb& operator=(const PageIndexedDb&) = delete;
  // Closes the Page's connections, as a renderer that goes drops them.
  ~PageIndexedDb();

  // A call of the Page's context `context`. A factory's call goes to the
  // bucket that `bucket_key` names, as BucketKey() gives it, or nullopt if
  // the context's origin may not reach IndexedDB; `bucket_live` says whether
  // that bucket is still there.
  void OnCall(PageIndexedDbCall call,
              uint64_t context,
              const std::optional<std::string>& bucket_key,
              bool bucket_live = true);

  // The Page's contexts `contexts` have gone: their connections close, as a
  // renderer closes a context's when it goes.
  void ForgetContexts(const std::set<uint64_t>& contexts);

  // The Page's back/forward cache took the context `context`, as each
  // IDBDatabase of it tells Chrome's browser: one whose transactions another
  // client waits for, or that has heard of a version change, goes from the
  // cache again.
  void DidBecomeInactive(uint64_t context);

 private:
  class FactoryClient;
  class DatabaseCallbacks;

  void OnFactoryCall(PageIndexedDbCall call,
                     uint64_t context,
                     const std::optional<std::string>& bucket_key,
                     bool bucket_live);
  // A factory's call of a bucket that has been deleted, which Chrome's
  // MissingBucketErrorEndpoint answers.
  void FailFactoryCall(PageIndexedDbCall call, uint64_t reservation);
  void RunFactoryCall(PageIndexedDbCall call,
                      uint64_t reservation,
                      IndexedDbBucket& bucket);
  // Whether the numbers of an open's connection are still `reservation`'s,
  // until the connection goes.
  bool Reserved(uint64_t connection, uint64_t reservation) const;
  // Frees an open's numbers, if they are still `reservation`'s.
  void FreeReservation(uint64_t connection,
                       uint64_t transaction,
                       uint64_t reservation);
  void OnDatabaseCall(PageIndexedDbCall call, IndexedDbConnection& connection);
  void OnTransactionCall(PageIndexedDbCall call, uint64_t context);
  void OnCursorCall(PageIndexedDbCall call, uint64_t context);

  // A connection's or an upgrade's transaction's number that the Page may
  // not use, because it does already.
  bool ConnectionInUse(uint64_t connection) const;
  // Whether `context` opened connection `connection`.
  bool OpenedBy(uint64_t connection, uint64_t context) const;
  // The transaction of a connection that `context` opened, or null.
  IndexedDbTransaction* FindTransaction(uint64_t transaction, uint64_t context);
  // Takes the connection that an open gives, unless the context that asked
  // has gone, and returns whether it took it. One that it does not take
  // closes from a later task.
  bool AdoptConnection(uint64_t id,
                       uint64_t reservation,
                       std::unique_ptr<IndexedDbConnection> connection);
  void AdoptCursor(uint64_t id,
                   uint64_t context,
                   std::unique_ptr<IndexedDbCursor> cursor);
  void TransactionFinished(uint64_t transaction);

  // The answer to call `call`.
  base::OnceCallback<void(PageIndexedDbCallback)> ReplyTo(uint64_t call);
  void SendReply(uint64_t call, PageIndexedDbCallback answer);
  void SendCallback(PageIndexedDbCallback callback);
  void RefuseCall(std::string why);

  const raw_ref<IndexedDbContext> context_;
  const Send send_;
  const Refuse refuse_;
  const DisallowInactive disallow_inactive_;
  uint64_t last_call_ = 0;
  // The Page's connections, by its numbers, with those that its opens have
  // yet to give, as null.
  std::map<uint64_t, std::unique_ptr<IndexedDbConnection>> connections_;
  // The context that opened each connection.
  std::map<uint64_t, uint64_t> connection_contexts_;
  // What the open of each connection reserved its numbers as, and the last of
  // those.
  std::map<uint64_t, uint64_t> reservations_;
  uint64_t last_reservation_ = 0;
  struct Transaction {
    uint64_t connection = 0;
    // The blobs of its next put.
    IndexedDbBlobs put_blobs;
  };
  // Each transaction that has not finished.
  std::map<uint64_t, Transaction> transactions_;
  // The cursors that the Page has, and the context that opened each.
  struct Cursor {
    uint64_t context = 0;
    std::unique_ptr<IndexedDbCursor> cursor;
  };
  std::map<uint64_t, Cursor> cursors_;
  // The getAll() calls that a chunk too large for a frame ended, whose other
  // chunks go unsent.
  std::set<uint64_t> failed_get_alls_;
  base::WeakPtrFactory<PageIndexedDb> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_PAGE_INDEXED_DB_H_
