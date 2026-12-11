// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page_cache_storage.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "mitto/cache_storage/cache_storage.h"
#include "mitto/cache_storage/cache_storage_context.h"
#include "mitto/cross_origin_resource_policy.h"
#include "mitto/page_messages.h"
#include "mitto/storage_quota.h"
#include "net/base/io_buffer.h"
#include "net/base/net_errors.h"

namespace mitto {
namespace {

// How many bytes of a put's body the library asks the Page for at once.
constexpr uint32_t kPutBodyPartSize = 1024 * 1024;

// How many bytes of a stored body the library sends before the Page gives
// credit for them, as for a response's body.
constexpr uint32_t kStoredBodyWindow = kBodyWindow;

CacheRequest ToCacheRequest(const PageCacheRequest& request) {
  CacheRequest cache_request;
  cache_request.url = GURL(request.url);
  cache_request.method = request.method;
  cache_request.headers = CacheHeaderMap(request.headers);
  return cache_request;
}

PageCacheRequest ToPageRequest(const CacheRequest& request) {
  PageCacheRequest page_request;
  page_request.url = request.url.spec();
  page_request.method = request.method;
  page_request.headers.assign(request.headers.begin(), request.headers.end());
  return page_request;
}

CacheQueryOptions ToCacheOptions(const PageCacheQueryOptions& options) {
  CacheQueryOptions cache_options;
  cache_options.ignore_search = options.ignore_search;
  cache_options.ignore_method = options.ignore_method;
  cache_options.ignore_vary = options.ignore_vary;
  return cache_options;
}

CacheResponse ToCacheResponse(const PageCacheResponse& response) {
  CacheResponse cache_response;
  for (const std::string& url : response.url_list) {
    cache_response.url_list.emplace_back(url);
  }
  cache_response.status_code = response.status;
  cache_response.status_text = response.status_text;
  cache_response.response_type = static_cast<CacheResponseType>(response.type);
  cache_response.headers = CacheHeaderMap(response.headers);
  cache_response.cors_exposed_header_names =
      response.cors_exposed_header_names;
  cache_response.response_time = base::Time::FromDeltaSinceWindowsEpoch(
      base::Microseconds(response.response_time));
  cache_response.body_size = response.body_size;
  if (ShouldPadResponseType(cache_response.response_type)) {
    cache_response.padding = response.padding;
  }
  return cache_response;
}

PageCacheResponse ToPageResponse(const CacheResponse& response) {
  PageCacheResponse page_response;
  for (const GURL& url : response.url_list) {
    page_response.url_list.push_back(url.spec());
  }
  page_response.status = static_cast<uint16_t>(
      std::clamp<int32_t>(response.status_code, 0, 0xffff));
  page_response.status_text = response.status_text;
  page_response.type = static_cast<uint8_t>(response.response_type);
  page_response.headers.assign(response.headers.begin(),
                               response.headers.end());
  page_response.cors_exposed_header_names =
      response.cors_exposed_header_names;
  page_response.response_time =
      response.response_time.ToDeltaSinceWindowsEpoch().InMicroseconds();
  page_response.padding = response.padding;
  return page_response;
}

// What Blink's Cache refuses to put, which a Page checks before it sends: a
// request that is not a GET of an HTTP or HTTPS URL, a response whose Vary
// says *, and a partial one, unless it is opaque.
bool IsPutValid(const PageCacheOperation& operation) {
  const GURL url(operation.request.url);
  if (!url.SchemeIsHTTPOrHTTPS() || operation.request.method != "GET") {
    return false;
  }
  const PageCacheResponse& response = operation.response;
  const bool opaque =
      response.type == static_cast<uint8_t>(CacheResponseType::kOpaque) ||
      response.type ==
          static_cast<uint8_t>(CacheResponseType::kOpaqueRedirect);
  if (!opaque && response.status == 206) {
    return false;
  }
  // Blink checks Vary in the lines that a script sees, which an opaque
  // response has none of, though it sends those that it filters.
  if (opaque) {
    return true;
  }
  for (const auto& [name, value] : response.headers) {
    if (base::EqualsCaseInsensitiveASCII(name, "vary")) {
      for (std::string_view field :
           base::SplitStringPiece(value, ",", base::TRIM_WHITESPACE,
                                  base::SPLIT_WANT_NONEMPTY)) {
        if (field == "*") {
          return false;
        }
      }
    }
  }
  return true;
}

}  // namespace

// The body of a put, which comes from the Page as the cache asks for it. The
// put holds it until it ends, or its batch until it fails before the put runs,
// as Chrome's put holds its blob, though the batch may have answered: then the
// Page hears that it may let the body go.
class PageCacheStorage::PutBody final : public CacheBodySource {
 public:
  PutBody(base::WeakPtr<PageCacheStorage> host,
          uint64_t body,
          uint64_t size,
          uint64_t context)
      : host_(std::move(host)),
        body_(body),
        remaining_(size),
        context_(context) {}

  ~PutBody() override {
    if (host_) {
      host_->ReleasePutBody(body_);
    }
  }

  uint64_t body() const { return body_; }
  // The Page's context that put it.
  uint64_t context() const { return context_; }
  bool waiting() const { return !done_.is_null(); }
  uint32_t wanted() const { return wanted_; }

  // CacheBodySource:
  void ReadNext(
      base::OnceCallback<void(std::optional<std::string>)> done) override {
    if (!host_ || remaining_ == 0) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(std::move(done), std::nullopt));
      return;
    }
    done_ = std::move(done);
    wanted_ = static_cast<uint32_t>(
        std::min<uint64_t>(remaining_, kPutBodyPartSize));
    host_->WantBody(*this, wanted_);
  }

  // The part the Page sent, which is never more than was asked for.
  void Arrived(std::string bytes) {
    remaining_ -= bytes.size();
    wanted_ = 0;
    std::move(done_).Run(std::move(bytes));
  }

  // The Page has gone, or the context that put it, which hears nothing more of
  // it.
  void Failed() {
    host_.reset();
    if (done_) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(std::move(done_), std::nullopt));
    }
  }

 private:
  base::WeakPtr<PageCacheStorage> host_;
  const uint64_t body_;
  uint64_t remaining_;
  const uint64_t context_;
  uint32_t wanted_ = 0;
  base::OnceCallback<void(std::optional<std::string>)> done_;
};

// A stored body that the Page may read, which keeps its entry, and so its
// cache, open until the Page has read it or no longer needs it.
struct PageCacheStorage::StoredBody {
  disk_cache::ScopedEntryPtr entry;
  CacheStorageCacheHandle handle;
  // The context whose match gave it.
  uint64_t context = 0;
  uint64_t size = 0;
  uint64_t offset = 0;
  bool started = false;
  bool reading = false;
  // Bytes sent that the Page has not given credit back for.
  uint32_t unacknowledged = 0;
  scoped_refptr<net::IOBufferWithSize> buffer;
};

PageCacheStorage::PageCacheStorage(CacheStorageContext& context,
                                   StorageQuota& quota,
                                   Send send,
                                   Refuse refuse)
    : context_(context),
      quota_(quota),
      send_(std::move(send)),
      refuse_(std::move(refuse)) {}

void PageCacheStorage::SetContextPolicy(
    uint64_t context,
    url::Origin origin,
    CrossOriginEmbedderPolicy embedder_policy,
    DocumentIsolationPolicy document_isolation_policy) {
  context_policies_[context] = {std::move(origin), std::move(embedder_policy),
                                std::move(document_isolation_policy)};
}

void PageCacheStorage::ForgetContexts(const std::set<uint64_t>& contexts) {
  for (const uint64_t context : contexts) {
    live_contexts_.erase(context);
    context_policies_.erase(context);
  }
  // Each fails from a task of its own, and no longer counts as the Page's.
  for (auto it = put_bodies_.begin(); it != put_bodies_.end();) {
    if (!contexts.contains(it->second->context())) {
      ++it;
      continue;
    }
    it->second->Failed();
    it = put_bodies_.erase(it);
  }
  // A cache that one of them opened, and a stored body that one of them could
  // still read, holds its cache no longer, so that a deleted cache's files
  // and quota go.
  for (auto it = cache_contexts_.begin(); it != cache_contexts_.end();) {
    if (!contexts.contains(it->second)) {
      ++it;
      continue;
    }
    caches_.erase(it->first);
    cache_buckets_.erase(it->first);
    it = cache_contexts_.erase(it);
  }
  std::erase_if(stored_bodies_, [&contexts](const auto& entry) {
    return contexts.contains(entry.second->context);
  });
}

PageCacheStorage::~PageCacheStorage() {
  // Nothing that answers may reach this from here on.
  weak_factory_.InvalidateWeakPtrs();
  // The puts that wait for a body fail, from a task of their own.
  std::map<uint64_t, PutBody*> put_bodies = std::move(put_bodies_);
  for (auto& [body, put_body] : put_bodies) {
    put_body->Failed();
  }
}

bool PageCacheStorage::Admit(uint64_t question,
                             const std::optional<std::string>& storage_key) {
  if (question <= last_question_) {
    refuse_.Run(base::StrCat({"a Cache API question numbered ",
                              base::NumberToString(question),
                              ", not larger than the one before"}));
    return false;
  }
  last_question_ = question;
  if (!storage_key) {
    // Blink throws a SecurityError before it asks, for a document whose
    // origin may not reach the Cache API.
    refuse_.Run(
        "a Cache API call from a document whose origin may not reach caches");
    return false;
  }
  return true;
}

CacheStorageCache* PageCacheStorage::FindCache(uint64_t cache,
                                               uint64_t context) {
  const auto found = caches_.find(cache);
  if (found == caches_.end() || !found->second.value()) {
    refuse_.Run(base::StrCat({"a Cache API call of cache ",
                              base::NumberToString(cache),
                              ", which the Page has not opened"}));
    return nullptr;
  }
  return OpenedBy(cache, context) ? found->second.value() : nullptr;
}

bool PageCacheStorage::OpenedBy(uint64_t cache, uint64_t context) {
  // A cache answers the context that opened it alone, as Chrome's CacheImpl
  // is bound to its opener's pipe, whose origin and embedder policy its
  // matches are held to. One that is not open is FindCache()'s to refuse.
  if (const auto opener = cache_contexts_.find(cache);
      opener != cache_contexts_.end() && opener->second != context) {
    refuse_.Run(
        base::StrCat({"a Cache API call of cache ", base::NumberToString(cache),
                      ", which another context opened"}));
    return false;
  }
  return true;
}

void PageCacheStorage::OnCall(PageCacheStorageCall call,
                              uint64_t context,
                              const std::optional<std::string>& storage_key,
                              bool bucket_live) {
  live_contexts_.insert(context);
  switch (call.op) {
    case CacheStorageCallOp::kBodyPart:
      OnBodyPart(std::move(call), context);
      return;
    case CacheStorageCallOp::kReadBody:
      OnReadBody(call.body, context);
      return;
    case CacheStorageCallOp::kBodyCredit:
      OnBodyCredit(call.body, context, call.credit);
      return;
    case CacheStorageCallOp::kReleaseBody:
      // One may be released as its end is on the way to the Page.
      if (const auto found = stored_bodies_.find(call.body);
          found != stored_bodies_.end() && found->second->context == context) {
        stored_bodies_.erase(found);
      }
      return;
    case CacheStorageCallOp::kReleaseCache:
      if (!OpenedBy(call.cache, context)) {
        return;
      }
      cache_buckets_.erase(call.cache);
      cache_contexts_.erase(call.cache);
      if (caches_.erase(call.cache) == 0) {
        refuse_.Run(base::StrCat({"a release of cache ",
                                  base::NumberToString(call.cache),
                                  ", which the Page has not opened"}));
      }
      return;
    default:
      break;
  }
  if (!Admit(call.question, storage_key)) {
    return;
  }
  switch (call.op) {
    case CacheStorageCallOp::kCacheMatch:
    case CacheStorageCallOp::kCacheMatchAll:
    case CacheStorageCallOp::kCacheKeys:
    case CacheStorageCallOp::kCacheBatch:
      if (!OpenedBy(call.cache, context)) {
        return;
      }
      break;
    default:
      break;
  }
  if (!bucket_live || CacheBucketGone(call)) {
    AnswerGoneBucket(call, context);
    return;
  }
  const uint64_t question = call.question;
  const base::WeakPtr<PageCacheStorage> self = weak_factory_.GetWeakPtr();
  switch (call.op) {
    case CacheStorageCallOp::kOpen:
      OnOpen(std::move(call), context, *storage_key);
      return;
    case CacheStorageCallOp::kHas:
    case CacheStorageCallOp::kDelete: {
      auto answer = base::BindOnce(
          [](base::WeakPtr<PageCacheStorage> self, uint64_t question,
             bool value, CacheStorageError error) {
            if (!self) {
              return;
            }
            PageCacheStorageAnswer answer;
            answer.op = CacheStorageAnswerOp::kBoolean;
            answer.question = question;
            answer.error = static_cast<uint8_t>(error);
            answer.value = value;
            self->SendAnswer(answer);
          },
          self, question);
      CacheStorage& caches = context_->ForKey(*storage_key);
      if (call.op == CacheStorageCallOp::kHas) {
        // CacheStorageDispatcherHost: a cache that is not there answers
        // kErrorNotFound.
        caches.HasCache(
            std::move(call.cache_name),
            base::BindOnce(
                [](base::OnceCallback<void(bool, CacheStorageError)> answer,
                   bool has, CacheStorageError error) {
                  if (!has && error == CacheStorageError::kSuccess) {
                    error = CacheStorageError::kErrorNotFound;
                  }
                  std::move(answer).Run(has, error);
                },
                std::move(answer)));
      } else {
        caches.DoomCache(
            std::move(call.cache_name),
            base::BindOnce(
                [](base::OnceCallback<void(bool, CacheStorageError)> answer,
                   CacheStorageError error) {
                  std::move(answer).Run(error == CacheStorageError::kSuccess,
                                        error);
                },
                std::move(answer)));
      }
      return;
    }
    case CacheStorageCallOp::kKeys:
      context_->ForKey(*storage_key)
          .EnumerateCaches(base::BindOnce(
              [](base::WeakPtr<PageCacheStorage> self, uint64_t question,
                 std::vector<std::u16string> names) {
                if (!self) {
                  return;
                }
                PageCacheStorageAnswer answer;
                answer.op = CacheStorageAnswerOp::kNames;
                answer.question = question;
                answer.names = std::move(names);
                self->SendAnswer(answer);
              },
              self, question));
      return;
    case CacheStorageCallOp::kMatch:
      OnMatch(std::move(call), context, *storage_key);
      return;
    case CacheStorageCallOp::kEstimate:
      quota_->GetUsageAndQuota(
          *storage_key,
          base::BindOnce(
              [](base::WeakPtr<PageCacheStorage> self, uint64_t question,
                 StorageQuota::UsageAndQuota usage) {
                if (!self) {
                  return;
                }
                PageCacheStorageAnswer answer;
                answer.op = CacheStorageAnswerOp::kEstimated;
                answer.question = question;
                answer.usage = usage.usage;
                answer.quota = usage.reported_quota;
                answer.indexed_db = usage.indexed_db;
                answer.caches = usage.caches;
                self->SendAnswer(answer);
              },
              self, question));
      return;
    case CacheStorageCallOp::kCacheMatch:
    case CacheStorageCallOp::kCacheMatchAll: {
      CacheStorageCache* const cache = FindCache(call.cache, context);
      if (!cache) {
        return;
      }
      std::optional<CacheRequest> request;
      if (call.request) {
        request = ToCacheRequest(*call.request);
      }
      if (call.op == CacheStorageCallOp::kCacheMatch) {
        cache->Match(
            std::move(*request), ToCacheOptions(call.options),
            base::BindOnce(
                [](base::WeakPtr<PageCacheStorage> self, uint64_t question,
                   uint64_t context, CacheStorageError error,
                   std::optional<CacheStorageCache::MatchResult> match) {
                  if (!self) {
                    return;
                  }
                  std::vector<CacheStorageCache::MatchResult> matches;
                  if (match) {
                    matches.push_back(std::move(*match));
                  }
                  self->AnswerResponses(question, context, error,
                                        std::move(matches));
                },
                self, question, context));
      } else {
        cache->MatchAll(std::move(request), ToCacheOptions(call.options),
                        base::BindOnce(&PageCacheStorage::AnswerResponses, self,
                                       question, context));
      }
      return;
    }
    case CacheStorageCallOp::kCacheKeys: {
      CacheStorageCache* const cache = FindCache(call.cache, context);
      if (!cache) {
        return;
      }
      std::optional<CacheRequest> request;
      if (call.request) {
        request = ToCacheRequest(*call.request);
      }
      cache->Keys(
          std::move(request), ToCacheOptions(call.options),
          base::BindOnce(
              [](base::WeakPtr<PageCacheStorage> self, uint64_t question,
                 CacheStorageError error, std::vector<CacheRequest> requests) {
                if (!self) {
                  return;
                }
                PageCacheStorageAnswer answer;
                answer.op = CacheStorageAnswerOp::kRequests;
                answer.question = question;
                answer.error = static_cast<uint8_t>(error);
                for (const CacheRequest& request : requests) {
                  answer.requests.push_back(ToPageRequest(request));
                }
                self->SendAnswer(answer);
              },
              self, question));
      return;
    }
    case CacheStorageCallOp::kCacheBatch: {
      CacheStorageCache* const cache = FindCache(call.cache, context);
      if (!cache) {
        return;
      }
      OnCacheBatch(std::move(call), context, *cache);
      return;
    }
    case CacheStorageCallOp::kBodyPart:
    case CacheStorageCallOp::kReadBody:
    case CacheStorageCallOp::kBodyCredit:
    case CacheStorageCallOp::kReleaseBody:
    case CacheStorageCallOp::kReleaseCache:
      NOTREACHED();
  }
}

bool PageCacheStorage::CacheBucketGone(const PageCacheStorageCall& call) const {
  switch (call.op) {
    case CacheStorageCallOp::kCacheMatch:
    case CacheStorageCallOp::kCacheMatchAll:
    case CacheStorageCallOp::kCacheKeys:
    case CacheStorageCallOp::kCacheBatch: {
      const auto bucket = cache_buckets_.find(call.cache);
      return bucket != cache_buckets_.end() &&
             !quota_->IsBucketKeyLive(bucket->second);
    }
    default:
      return false;
  }
}

void PageCacheStorage::AnswerGoneBucket(const PageCacheStorageCall& call,
                                        uint64_t context) {
  // CacheStorageDispatcherHost of a bucket whose data went: CacheStorage's
  // calls find no caches, and a cache's find no cache behind it.
  PageCacheStorageAnswer answer;
  answer.question = call.question;
  switch (call.op) {
    case CacheStorageCallOp::kOpen:
      answer.op = CacheStorageAnswerOp::kOpened;
      answer.error = static_cast<uint8_t>(CacheStorageError::kErrorStorage);
      break;
    case CacheStorageCallOp::kHas:
      answer.op = CacheStorageAnswerOp::kBoolean;
      answer.error = static_cast<uint8_t>(CacheStorageError::kErrorStorage);
      break;
    case CacheStorageCallOp::kDelete:
      answer.op = CacheStorageAnswerOp::kBoolean;
      answer.error = static_cast<uint8_t>(CacheStorageError::kErrorNotFound);
      break;
    case CacheStorageCallOp::kKeys:
      answer.op = CacheStorageAnswerOp::kNames;
      break;
    case CacheStorageCallOp::kMatch:
    case CacheStorageCallOp::kCacheMatch:
      AnswerResponses(call.question, context, CacheStorageError::kErrorNotFound,
                      {});
      return;
    case CacheStorageCallOp::kCacheMatchAll:
      // CacheImpl::MatchAll() answers kErrorNotFound with no responses.
      AnswerResponses(call.question, context, CacheStorageError::kSuccess, {});
      return;
    case CacheStorageCallOp::kCacheKeys:
      answer.op = CacheStorageAnswerOp::kRequests;
      answer.error = static_cast<uint8_t>(CacheStorageError::kErrorNotFound);
      break;
    case CacheStorageCallOp::kCacheBatch:
      answer.op = CacheStorageAnswerOp::kBatchDone;
      answer.error = static_cast<uint8_t>(CacheStorageError::kErrorNotFound);
      break;
    default:
      NOTREACHED();
  }
  SendAnswer(answer);
  if (call.op != CacheStorageCallOp::kCacheBatch) {
    return;
  }
  // No put of the batch runs, so its bodies go, but for one that a put still
  // holds, which lets it go as it ends.
  std::set<uint64_t> released;
  for (const PageCacheOperation& operation : call.operations) {
    const uint64_t body = operation.response.body;
    if (operation.put && body != 0 && !put_bodies_.contains(body) &&
        released.insert(body).second) {
      SendBodyReleased(body);
    }
  }
}

void PageCacheStorage::OnOpen(PageCacheStorageCall call,
                              uint64_t context,
                              const std::string& storage_key) {
  context_->ForKey(storage_key)
      .OpenCache(
          std::move(call.cache_name),
          base::BindOnce(
              [](base::WeakPtr<PageCacheStorage> self, uint64_t question,
                 uint64_t context, std::string bucket_key,
                 CacheStorageCacheHandle handle, CacheStorageError error) {
                // One whose context has gone holds nothing.
                if (!self || !self->live_contexts_.contains(context)) {
                  return;
                }
                PageCacheStorageAnswer answer;
                answer.op = CacheStorageAnswerOp::kOpened;
                answer.question = question;
                answer.error = static_cast<uint8_t>(error);
                if (error == CacheStorageError::kSuccess) {
                  answer.cache = self->next_cache_++;
                  self->caches_.emplace(answer.cache, std::move(handle));
                  self->cache_buckets_.emplace(answer.cache,
                                               std::move(bucket_key));
                  self->cache_contexts_.emplace(answer.cache, context);
                }
                self->SendAnswer(answer);
              },
              weak_factory_.GetWeakPtr(), call.question, context, storage_key));
}

void PageCacheStorage::OnMatch(PageCacheStorageCall call,
                               uint64_t context,
                               const std::string& storage_key) {
  auto answer = base::BindOnce(
      [](base::WeakPtr<PageCacheStorage> self, uint64_t question,
         uint64_t context, CacheStorageError error,
         std::optional<CacheStorageCache::MatchResult> match) {
        if (!self) {
          return;
        }
        std::vector<CacheStorageCache::MatchResult> matches;
        if (match) {
          matches.push_back(std::move(*match));
        }
        self->AnswerResponses(question, context, error, std::move(matches));
      },
      weak_factory_.GetWeakPtr(), call.question, context);
  CacheStorage& caches = context_->ForKey(storage_key);
  CacheRequest request = ToCacheRequest(*call.request);
  if (call.has_cache_name) {
    caches.MatchCache(std::move(call.cache_name), std::move(request),
                      ToCacheOptions(call.options), std::move(answer));
  } else {
    caches.MatchAllCaches(std::move(request), ToCacheOptions(call.options),
                          std::move(answer));
  }
}

void PageCacheStorage::OnCacheBatch(PageCacheStorageCall call,
                                    uint64_t context,
                                    CacheStorageCache& cache) {
  std::vector<CacheStorageCache::BatchOperation> operations;
  for (PageCacheOperation& operation : call.operations) {
    CacheStorageCache::BatchOperation& batch_operation =
        operations.emplace_back();
    batch_operation.request = ToCacheRequest(operation.request);
    if (!operation.put) {
      batch_operation.type = CacheStorageCache::BatchOperation::Type::kDelete;
      batch_operation.match_options = ToCacheOptions(operation.options);
      continue;
    }
    if (!IsPutValid(operation)) {
      refuse_.Run("a Cache put that Blink would not have sent");
      return;
    }
    batch_operation.response = ToCacheResponse(operation.response);
    const uint64_t body = operation.response.body;
    if (body != 0) {
      if (put_bodies_.contains(body)) {
        refuse_.Run(base::StrCat({"a second Cache put of body ",
                                  base::NumberToString(body)}));
        return;
      }
      auto put_body =
          std::make_unique<PutBody>(weak_factory_.GetWeakPtr(), body,
                                    operation.response.body_size, context);
      put_bodies_.emplace(body, put_body.get());
      batch_operation.body = std::move(put_body);
    }
  }
  cache.Batch(
      std::move(operations),
      base::BindOnce(
          [](base::WeakPtr<PageCacheStorage> self, uint64_t question,
             CacheStorageError error, std::optional<std::string> message) {
            if (!self) {
              return;
            }
            PageCacheStorageAnswer answer;
            answer.op = CacheStorageAnswerOp::kBatchDone;
            answer.question = question;
            answer.error = static_cast<uint8_t>(error);
            answer.message = std::move(message);
            self->SendAnswer(answer);
          },
          weak_factory_.GetWeakPtr(), call.question),
      base::BindOnce(refuse_, "a Cache batch that no renderer sends"));
}

void PageCacheStorage::WantBody(PutBody& put_body, uint32_t most) {
  PageCacheStorageAnswer answer;
  answer.op = CacheStorageAnswerOp::kBodyWanted;
  answer.body = put_body.body();
  answer.most = most;
  SendAnswer(answer);
}

void PageCacheStorage::ReleasePutBody(uint64_t body) {
  put_bodies_.erase(body);
  SendBodyReleased(body);
}

void PageCacheStorage::SendBodyReleased(uint64_t body) {
  PageCacheStorageAnswer answer;
  answer.op = CacheStorageAnswerOp::kBodyReleased;
  answer.body = body;
  SendAnswer(answer);
}

void PageCacheStorage::OnBodyPart(PageCacheStorageCall call, uint64_t context) {
  const auto found = put_bodies_.find(call.body);
  if (found == put_bodies_.end() || found->second->context() != context ||
      !found->second->waiting() ||
      call.bytes.size() > found->second->wanted()) {
    refuse_.Run(base::StrCat({"a part of Cache put body ",
                              base::NumberToString(call.body),
                              " that the library did not ask for"}));
    return;
  }
  found->second->Arrived(std::move(call.bytes));
}

void PageCacheStorage::AnswerResponses(
    uint64_t question,
    uint64_t context,
    CacheStorageError error,
    std::vector<CacheStorageCache::MatchResult> matches) {
  // One whose context has gone holds nothing.
  if (!live_contexts_.contains(context)) {
    return;
  }
  PageCacheStorageAnswer answer;
  answer.op = CacheStorageAnswerOp::kResponses;
  answer.question = question;
  answer.error = static_cast<uint8_t>(error);
  // ResponseBlockedByCrossOriginResourcePolicy() of Chrome's
  // CacheStorageDispatcherHost, for Cache.match() and matchAll() and
  // CacheStorage.match(): under an embedder policy of require-corp or
  // credentialless, or a document isolation policy that isolates, an opaque
  // response is held to its Cross-Origin-Resource-Policy against the
  // context's origin, and one that fails fails the whole call. A context whose
  // policy is a report-only one alone holds a response to the policy that its
  // header names, as the check runs for it too. Its request counts as one that
  // sent
  // credentials, as kCacheStorageOpaqueResponseCredentialedForCorp, on in
  // Chrome 157, has CacheStorageCache take any opaque response that it reads.
  // Upstream: content/browser/cache_storage/cache_storage_dispatcher_host.cc
  // Upstream: content/browser/cache_storage/cache_storage_cache.cc
  if (const auto policy = context_policies_.find(context);
      policy != context_policies_.end() &&
      (policy->second.embedder_policy.value !=
           CrossOriginEmbedderPolicyValue::kNone ||
       policy->second.embedder_policy.report_only_value !=
           CrossOriginEmbedderPolicyValue::kNone ||
       policy->second.document_isolation_policy.value !=
           DocumentIsolationPolicyValue::kNone ||
       policy->second.document_isolation_policy.report_only_value !=
           DocumentIsolationPolicyValue::kNone) &&
      std::ranges::any_of(
          matches, [&policy](const CacheStorageCache::MatchResult& match) {
            const CacheResponse& response = match.response;
            if (response.response_type != CacheResponseType::kOpaque) {
              return false;
            }
            // One that an older storage directory holds of before an opaque
            // response kept its URL and header lines has neither, and so no
            // policy that would let a context with an enforced embedder policy
            // or document isolation policy have it.
            if (response.url_list.empty()) {
              return policy->second.embedder_policy.value !=
                         CrossOriginEmbedderPolicyValue::kNone ||
                     policy->second.document_isolation_policy.value !=
                         DocumentIsolationPolicyValue::kNone;
            }
            const auto corp =
                response.headers.find("cross-origin-resource-policy");
            return IsBlockedByResourcePolicy(
                       response.url_list.back(), policy->second.origin,
                       corp == response.headers.end()
                           ? std::nullopt
                           : std::optional<std::string>(corp->second),
                       ResourcePolicyMode::kNoCors,
                       /*request_include_credentials=*/true,
                       policy->second.embedder_policy,
                       policy->second.document_isolation_policy)
                .has_value();
          })) {
    answer.error = static_cast<uint8_t>(
        CacheStorageError::kErrorCrossOriginResourcePolicy);
    SendAnswer(answer);
    return;
  }
  std::vector<uint64_t> bodies;
  for (CacheStorageCache::MatchResult& match : matches) {
    PageCacheResponse response = ToPageResponse(match.response);
    if (match.entry && match.response.body_size != 0) {
      auto stored = std::make_unique<StoredBody>();
      stored->entry = std::move(match.entry);
      stored->handle = std::move(match.handle);
      stored->size = match.response.body_size;
      stored->context = context;
      response.body = next_stored_body_++;
      response.body_size = stored->size;
      bodies.push_back(response.body);
      stored_bodies_.emplace(response.body, std::move(stored));
    }
    answer.responses.push_back(std::move(response));
  }
  if (!CacheStorageAnswerFits(answer)) {
    for (uint64_t body : bodies) {
      stored_bodies_.erase(body);
    }
    answer.responses.clear();
    answer.error = static_cast<uint8_t>(CacheStorageError::kErrorQueryTooLarge);
  }
  SendAnswer(answer);
}

void PageCacheStorage::SendAnswer(const PageCacheStorageAnswer& answer) {
  if (CacheStorageAnswerFits(answer)) {
    send_.Run(EncodeFrame(PageMessage::kCacheStorageAnswer,
                          EncodeCacheStorageAnswer(answer)));
    return;
  }
  // Only a list too long for a frame gets here: what the Page hears instead
  // is the error of a query too large, or no names.
  PageCacheStorageAnswer short_answer;
  short_answer.op = answer.op;
  short_answer.question = answer.question;
  short_answer.error =
      static_cast<uint8_t>(CacheStorageError::kErrorQueryTooLarge);
  send_.Run(EncodeFrame(PageMessage::kCacheStorageAnswer,
                        EncodeCacheStorageAnswer(short_answer)));
}

void PageCacheStorage::OnReadBody(uint64_t body, uint64_t context) {
  const auto found = stored_bodies_.find(body);
  if (found == stored_bodies_.end() || found->second->context != context ||
      found->second->started) {
    refuse_.Run(
        base::StrCat({"a read of stored body ", base::NumberToString(body),
                      ", which the library did not give the document "
                      "or worker"}));
    return;
  }
  found->second->started = true;
  ReadMore(body);
}

void PageCacheStorage::OnBodyCredit(uint64_t body,
                                    uint64_t context,
                                    uint32_t credit) {
  const auto found = stored_bodies_.find(body);
  if (found == stored_bodies_.end()) {
    // Credit may come for a body whose end is on the way to the Page.
    return;
  }
  StoredBody& stored = *found->second;
  if (stored.context != context || !stored.started ||
      credit > stored.unacknowledged) {
    refuse_.Run(base::StrCat({"credit for more of stored body ",
                              base::NumberToString(body),
                              " than the library sent"}));
    return;
  }
  stored.unacknowledged -= credit;
  ReadMore(body);
}

void PageCacheStorage::ReadMore(uint64_t body) {
  const auto found = stored_bodies_.find(body);
  if (found == stored_bodies_.end()) {
    return;
  }
  StoredBody& stored = *found->second;
  if (stored.reading) {
    return;
  }
  if (stored.offset == stored.size) {
    PageCacheStorageAnswer answer;
    answer.op = CacheStorageAnswerOp::kBodyEnd;
    answer.body = body;
    answer.net_error = 0;
    stored_bodies_.erase(found);
    SendAnswer(answer);
    return;
  }
  const uint32_t room = kStoredBodyWindow - stored.unacknowledged;
  if (room == 0) {
    return;
  }
  const size_t size = static_cast<size_t>(
      std::min<uint64_t>(room, stored.size - stored.offset));
  stored.buffer = base::MakeRefCounted<net::IOBufferWithSize>(size);
  stored.reading = true;
  auto [first, second] = base::SplitOnceCallback(base::BindOnce(
      &PageCacheStorage::DidRead, weak_factory_.GetWeakPtr(), body));
  const int rv = stored.entry->ReadData(
      kCacheEntryResponseBody, static_cast<int64_t>(stored.offset),
      stored.buffer.get(), static_cast<int>(size), std::move(first));
  if (rv != net::ERR_IO_PENDING) {
    std::move(second).Run(rv);
  }
}

void PageCacheStorage::DidRead(uint64_t body, int rv) {
  const auto found = stored_bodies_.find(body);
  if (found == stored_bodies_.end()) {
    return;
  }
  StoredBody& stored = *found->second;
  stored.reading = false;
  if (rv <= 0) {
    PageCacheStorageAnswer answer;
    answer.op = CacheStorageAnswerOp::kBodyEnd;
    answer.body = body;
    answer.net_error = rv < 0 ? rv : net::ERR_FAILED;
    stored_bodies_.erase(found);
    SendAnswer(answer);
    return;
  }
  PageCacheStorageAnswer answer;
  answer.op = CacheStorageAnswerOp::kBodyData;
  answer.body = body;
  answer.bytes.assign(base::as_string_view(stored.buffer->first(
      static_cast<size_t>(rv))));
  stored.buffer.reset();
  stored.offset += static_cast<uint64_t>(rv);
  stored.unacknowledged += static_cast<uint32_t>(rv);
  SendAnswer(answer);
  ReadMore(body);
}

}  // namespace mitto
