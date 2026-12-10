// What a frame's documents reach the Session's storage through, one after
// another: their Cache API, IndexedDB and Storage Buckets, as each of Blink's
// frames has remotes of its own. A document that the back/forward cache keeps
// takes them with it, and the frame's next document gets others.

#ifndef MITTO_PAGE_PAGE_STORAGE_HOSTS_H_
#define MITTO_PAGE_PAGE_STORAGE_HOSTS_H_

#include <stdint.h>

#include <string>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/page/session_cache_storage.h"
#include "mitto/page/session_indexed_db.h"
#include "mitto/page/session_sender.h"
#include "mitto/page/session_storage_buckets.h"

namespace mitto {

class Document;
class ExecutionContext;

class PageStorageHosts {
 public:
  // On the main thread, once it has its event loop.
  PageStorageHosts(scoped_refptr<SessionSender> sender,
                   base::RepeatingCallback<void(std::string why)> refuse);
  PageStorageHosts(const PageStorageHosts&) = delete;
  PageStorageHosts& operator=(const PageStorageHosts&) = delete;
  ~PageStorageHosts();

  // They ask as document `document` from now on: what the one before it asked
  // goes unheard.
  void DocumentCommitted(uint64_t document);
  // Gives them to `document`, of an HTTP or HTTPS origin.
  void GiveTo(Document& document);
  // Takes them back from `document`, if it has them.
  static void TakeFrom(Document& document);

  // Whether the document has asked IndexedDB anything, which the back/forward
  // cache cannot keep yet: its document unloads (a Known Gap).
  bool UsedIndexedDb() const;

  // The back/forward cache keeps the document, whose window is `window`,
  // frozen until Resume().
  void Freeze(ExecutionContext& window);
  void Resume();
  // The document has gone, and no other comes.
  void DocumentGone();
  // Whether a document, this one or one before it, has asked anything here, so
  // that objects of it may still call these.
  bool Used() const;

 private:
  SessionCacheStorage cache_storage_;
  SessionIndexedDb indexed_db_;
  SessionStorageBuckets storage_buckets_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_PAGE_STORAGE_HOSTS_H_
