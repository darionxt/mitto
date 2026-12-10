// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/session_cache_storage.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/cache_storage_answers.h"
#include "mitto/page_messages.h"

namespace mitto {
namespace {

// The answer that a question gets when it cannot be asked, as a call that
// the Session refused would: kErrorQueryTooLarge, an empty list or false.
PageCacheStorageAnswer TooLargeAnswer(const PageCacheStorageCall& call) {
  PageCacheStorageAnswer answer;
  answer.error = 6;
  switch (call.op) {
    case CacheStorageCallOp::kOpen:
      answer.op = CacheStorageAnswerOp::kOpened;
      break;
    case CacheStorageCallOp::kHas:
    case CacheStorageCallOp::kDelete:
      answer.op = CacheStorageAnswerOp::kBoolean;
      break;
    case CacheStorageCallOp::kKeys:
      answer.op = CacheStorageAnswerOp::kNames;
      break;
    case CacheStorageCallOp::kCacheKeys:
      answer.op = CacheStorageAnswerOp::kRequests;
      break;
    case CacheStorageCallOp::kCacheBatch:
      answer.op = CacheStorageAnswerOp::kBatchDone;
      break;
    case CacheStorageCallOp::kEstimate:
      answer.op = CacheStorageAnswerOp::kEstimated;
      break;
    default:
      answer.op = CacheStorageAnswerOp::kResponses;
      break;
  }
  return answer;
}

}  // namespace

SessionCacheStorage::StoredBody::StoredBody() = default;
SessionCacheStorage::StoredBody::StoredBody(StoredBody&&) = default;
SessionCacheStorage::StoredBody& SessionCacheStorage::StoredBody::operator=(
    StoredBody&&) = default;
SessionCacheStorage::StoredBody::~StoredBody() = default;

SessionCacheStorage::SessionCacheStorage() = default;

SessionCacheStorage::~SessionCacheStorage() {
  if (host_ != 0) {
    sender_->RemoveCacheStorageHost(host_);
  }
}

void SessionCacheStorage::SetSender(
    scoped_refptr<SessionSender> sender,
    scoped_refptr<base::SingleThreadTaskRunner> runner,
    base::RepeatingCallback<void(std::string why)> refuse) {
  sender_ = std::move(sender);
  runner_ = std::move(runner);
  refuse_ = std::move(refuse);
}

void SessionCacheStorage::Send(const PageCacheStorageCall& call) {
  if (host_ == 0) {
    return;
  }
  used_ = true;
  sender_->SendOfStorage(document_, EncodeCacheStorage(document_, call));
}

void SessionCacheStorage::Ask(PageCacheStorageCall call, Answer answer) {
  if (host_ == 0) {
    return;
  }
  // A Cache or a stored body is what a document holds of it.
  used_ |= call.op == CacheStorageCallOp::kOpen ||
           call.op == CacheStorageCallOp::kMatch;
  if (!CacheStorageCallFits(call)) {
    runner_->PostTask(
        FROM_HERE, base::BindOnce(&SessionCacheStorage::AnswerTooLarge,
                                  weak_factory_.GetWeakPtr(), std::move(answer),
                                  TooLargeAnswer(call)));
    return;
  }
  const uint64_t question =
      sender_->SendCacheStorageQuestion(host_, [this, &call](uint64_t number) {
        call.question = number;
        return EncodeCacheStorage(document_, call);
      });
  questions_.emplace(question, std::move(answer));
  if (call.op == CacheStorageCallOp::kCacheBatch) {
    std::vector<uint64_t> bodies;
    for (const PageCacheOperation& operation : call.operations) {
      if (operation.put && operation.response.body != 0) {
        bodies.push_back(operation.response.body);
      }
    }
    if (!bodies.empty()) {
      batch_bodies_.emplace(question, std::move(bodies));
    }
  }
}

void SessionCacheStorage::AnswerTooLarge(Answer answer,
                                         PageCacheStorageAnswer too_large) {
  if (frozen_) {
    frozen_->HoldTaskOf(runner_,
                        base::BindOnce(&SessionCacheStorage::AnswerTooLarge,
                                       weak_factory_.GetWeakPtr(),
                                       std::move(answer), std::move(too_large)),
                        /*delayed=*/false);
    return;
  }
  std::move(answer).Run(std::move(too_large));
}

uint64_t SessionCacheStorage::AddPutBody(std::string bytes) {
  const uint64_t body = sender_->AddCacheStoragePutBody(host_);
  put_bodies_.emplace(body, std::move(bytes));
  return body;
}

void SessionCacheStorage::DropPutBody(uint64_t body) {
  sender_->DropCacheStoragePutBody(body);
  put_bodies_.erase(body);
}

void SessionCacheStorage::AdoptStoredBody(
    uint64_t body,
    std::unique_ptr<StoredBodyClient> client) {
  sender_->AddCacheStorageBody(host_, body);
  StoredBody& stored = stored_bodies_[body];
  stored.client = std::move(client);
}

void SessionCacheStorage::ReadStoredBody(uint64_t body) {
  const auto found = stored_bodies_.find(body);
  if (found == stored_bodies_.end() || found->second.reading) {
    return;
  }
  found->second.reading = true;
  PageCacheStorageCall call;
  call.op = CacheStorageCallOp::kReadBody;
  call.body = body;
  Send(call);
}

void SessionCacheStorage::CreditStoredBody(uint64_t body, uint32_t bytes) {
  const auto found = stored_bodies_.find(body);
  if (found == stored_bodies_.end() || bytes == 0) {
    return;
  }
  found->second.untaken -= std::min(found->second.untaken, bytes);
  PageCacheStorageCall call;
  call.op = CacheStorageCallOp::kBodyCredit;
  call.body = body;
  call.credit = bytes;
  Send(call);
}

void SessionCacheStorage::ReleaseStoredBody(uint64_t body) {
  if (stored_bodies_.erase(body) == 0) {
    return;
  }
  sender_->DropCacheStorageBody(body);
  PageCacheStorageCall call;
  call.op = CacheStorageCallOp::kReleaseBody;
  call.body = body;
  Send(call);
}

bool SessionCacheStorage::HasCache(uint64_t cache) const {
  return caches_.contains(cache);
}

void SessionCacheStorage::ReleaseCache(uint64_t cache) {
  // A cache of a document before has gone with it.
  if (caches_.erase(cache) == 0) {
    return;
  }
  PageCacheStorageCall call;
  call.op = CacheStorageCallOp::kReleaseCache;
  call.cache = cache;
  Send(call);
}

void SessionCacheStorage::Freeze(ExecutionContext& window) {
  frozen_ = &window;
}

void SessionCacheStorage::Resume() {
  frozen_.Clear();
}

void SessionCacheStorage::DocumentGone() {
  frozen_.Clear();
  held_ = 0;
  if (host_ != 0) {
    sender_->RemoveCacheStorageHost(host_);
    host_ = 0;
  }
  questions_.clear();
  put_bodies_.clear();
  batch_bodies_.clear();
  stored_bodies_.clear();
  caches_.clear();
}

bool SessionCacheStorage::Used() const {
  return used_;
}

void SessionCacheStorage::DocumentCommitted(uint64_t document) {
  // What the document before asked, held or opened goes unheard.
  DocumentGone();
  host_ = sender_->AddCacheStorageHost(
      document, base::BindRepeating(
                    [](scoped_refptr<base::SingleThreadTaskRunner> runner,
                       base::WeakPtr<SessionCacheStorage> self, uint64_t host,
                       PageCacheStorageAnswer answer) {
                      runner->PostTask(
                          FROM_HERE,
                          base::BindOnce(&SessionCacheStorage::OnAnswer, self,
                                         host, std::move(answer)));
                    },
                    runner_, weak_factory_.GetWeakPtr()));
  document_ = document;
}

void SessionCacheStorage::OnAnswer(uint64_t host,
                                   PageCacheStorageAnswer answer) {
  if (host != host_) {
    // An answer to a document before, which has gone.
    return;
  }
  // A batch that its quota refused ran none of its puts, so its bodies go as
  // its answer comes, though its promise, which drops them, may wait for a
  // kept document to come back. After a put's own error, the puts after it
  // still run, each in turn, and read their bodies.
  if (answer.op == CacheStorageAnswerOp::kBatchDone) {
    if (auto batch = batch_bodies_.extract(answer.question);
        batch && answer.error == kCacheStorageErrorQuotaExceeded) {
      for (const uint64_t body : batch.mapped()) {
        DropPutBody(body);
      }
    }
  }
  if (answer.op != CacheStorageAnswerOp::kBodyWanted &&
      (frozen_ || held_ > 0)) {
    ++held_;
    base::OnceClosure held =
        base::BindOnce(&SessionCacheStorage::OnHeldAnswer,
                       weak_factory_.GetWeakPtr(), host, std::move(answer));
    if (frozen_) {
      frozen_->HoldTaskOf(runner_, std::move(held), /*delayed=*/false);
    } else {
      runner_->PostTask(FROM_HERE, std::move(held));
    }
    return;
  }
  HandleAnswer(std::move(answer));
}

void SessionCacheStorage::OnHeldAnswer(uint64_t host,
                                       PageCacheStorageAnswer answer) {
  if (host != host_) {
    return;
  }
  if (frozen_) {
    frozen_->HoldTaskOf(
        runner_,
        base::BindOnce(&SessionCacheStorage::OnHeldAnswer,
                       weak_factory_.GetWeakPtr(), host, std::move(answer)),
        /*delayed=*/false);
    return;
  }
  --held_;
  HandleAnswer(std::move(answer));
}

void SessionCacheStorage::HandleAnswer(PageCacheStorageAnswer answer) {
  switch (answer.op) {
    case CacheStorageAnswerOp::kBodyWanted: {
      const auto found = put_bodies_.find(answer.body);
      if (found == put_bodies_.end()) {
        // A put that was dropped while this was on the way.
        return;
      }
      std::string& bytes = found->second;
      const size_t size = std::min<size_t>(bytes.size(), answer.most);
      if (size == 0) {
        refuse_.Run(base::StrCat({"a request for more of Cache put body ",
                                  base::NumberToString(answer.body),
                                  " than it holds"}));
        return;
      }
      PageCacheStorageCall call;
      call.op = CacheStorageCallOp::kBodyPart;
      call.body = answer.body;
      call.bytes = bytes.substr(0, size);
      bytes.erase(0, size);
      // Once its last part has gone, its bytes go too, though the put's
      // promise, which drops it, may wait for a kept document to come back.
      if (bytes.empty()) {
        std::string().swap(bytes);
      }
      Send(call);
      return;
    }
    case CacheStorageAnswerOp::kBodyData: {
      const auto found = stored_bodies_.find(answer.body);
      if (found == stored_bodies_.end()) {
        // The body was released while this was on the way.
        return;
      }
      StoredBody& stored = found->second;
      if (!stored.reading ||
          stored.untaken + answer.bytes.size() > kBodyWindow) {
        refuse_.Run(base::StrCat({"more of stored body ",
                                  base::NumberToString(answer.body),
                                  " than the Page has given credit for"}));
        return;
      }
      stored.untaken += static_cast<uint32_t>(answer.bytes.size());
      stored.client->OnBodyData(std::move(answer.bytes));
      return;
    }
    case CacheStorageAnswerOp::kBodyEnd: {
      const auto found = stored_bodies_.find(answer.body);
      if (found == stored_bodies_.end()) {
        return;
      }
      std::unique_ptr<StoredBodyClient> client = std::move(found->second.client);
      stored_bodies_.erase(found);
      client->OnBodyEnd(answer.net_error);
      return;
    }
    default:
      break;
  }
  const auto found = questions_.find(answer.question);
  if (found == questions_.end()) {
    refuse_.Run(base::StrCat({"an answer to Cache API question ",
                              base::NumberToString(answer.question),
                              ", which no script waits for"}));
    return;
  }
  if (answer.op == CacheStorageAnswerOp::kOpened && answer.error == 0) {
    caches_.insert(answer.cache);
  }
  Answer callback = std::move(found->second);
  questions_.erase(found);
  std::move(callback).Run(std::move(answer));
}

}  // namespace mitto
