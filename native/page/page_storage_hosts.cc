#include "mitto/page/page_storage_hosts.h"

#include <utility>

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"

namespace mitto {

PageStorageHosts::PageStorageHosts(
    scoped_refptr<SessionSender> sender,
    base::RepeatingCallback<void(std::string why)> refuse) {
  // The Page program makes the event loop before any frame.
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  // Where Blink binds CacheStorage, IndexedDB and StorageBucketManager.
  cache_storage_.SetSender(
      sender, event_loop->TaskRunner(TaskType::kMiscPlatformAPI), refuse);
  indexed_db_.SetSender(
      sender, event_loop->TaskRunner(TaskType::kDatabaseAccess), refuse);
  storage_buckets_.SetSender(std::move(sender),
                             event_loop->TaskRunner(TaskType::kMiscPlatformAPI),
                             std::move(refuse));
}

PageStorageHosts::~PageStorageHosts() = default;

void PageStorageHosts::DocumentCommitted(uint64_t document) {
  cache_storage_.DocumentCommitted(document);
  indexed_db_.DocumentCommitted(document);
  storage_buckets_.DocumentCommitted(document);
}

void PageStorageHosts::GiveTo(Document& document) {
  document.SetCacheStorageHost(&cache_storage_);
  document.SetIndexedDbHost(&indexed_db_);
  document.SetStorageBucketHost(&storage_buckets_);
}

// static
void PageStorageHosts::TakeFrom(Document& document) {
  document.SetCacheStorageHost(nullptr);
  document.SetIndexedDbHost(nullptr);
  document.SetStorageBucketHost(nullptr);
}

void PageStorageHosts::Freeze(ExecutionContext& window) {
  cache_storage_.Freeze(window);
  indexed_db_.Freeze(window);
  storage_buckets_.Freeze(window);
}

void PageStorageHosts::Resume() {
  cache_storage_.Resume();
  indexed_db_.Resume();
  storage_buckets_.Resume();
}

void PageStorageHosts::DocumentGone() {
  cache_storage_.DocumentGone();
  indexed_db_.DocumentGone();
  storage_buckets_.DocumentGone();
}

bool PageStorageHosts::KeepsDocumentActive() const {
  return indexed_db_.HeardVersionChange();
}

bool PageStorageHosts::Used() const {
  return cache_storage_.Used() || indexed_db_.Used() || storage_buckets_.Used();
}

}  // namespace mitto
