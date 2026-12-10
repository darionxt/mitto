// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/session_storage_buckets.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/page_messages.h"

namespace mitto {

SessionStorageBuckets::SessionStorageBuckets() = default;

SessionStorageBuckets::~SessionStorageBuckets() {
  if (host_ != 0) {
    sender_->RemoveStorageBucketHost(host_);
  }
}

void SessionStorageBuckets::SetSender(
    scoped_refptr<SessionSender> sender,
    scoped_refptr<base::SingleThreadTaskRunner> runner,
    base::RepeatingCallback<void(std::string why)> refuse) {
  sender_ = std::move(sender);
  runner_ = std::move(runner);
  refuse_ = std::move(refuse);
}

void SessionStorageBuckets::Ask(PageStorageBucketCall call, Answer answer) {
  if (host_ == 0) {
    return;
  }
  // What a kept document asks from a task that ran after it froze, as
  // StorageBucketManager's open(), keys() and delete() post, waits until it
  // comes back, as that task waits in Chrome's frozen queue, since the library
  // leaves a kept document's questions unheard.
  if (frozen_) {
    frozen_->HoldTaskOf(
        runner_,
        base::BindOnce(&SessionStorageBuckets::Ask, weak_factory_.GetWeakPtr(),
                       std::move(call), std::move(answer)),
        /*delayed=*/false);
    return;
  }
  // A StorageBucket is what a document holds of it.
  used_ |= call.op == StorageBucketCallOp::kOpen;
  const uint64_t question =
      sender_->SendStorageBucketQuestion(host_, [this, &call](uint64_t number) {
        call.question = number;
        return EncodeStorageBuckets(document_, call);
      });
  questions_.emplace(question, std::move(answer));
}

void SessionStorageBuckets::Release(uint64_t bucket) {
  // A bucket of a document before has gone with it.
  if (buckets_.erase(bucket) == 0) {
    return;
  }
  PageStorageBucketCall call;
  call.op = StorageBucketCallOp::kRelease;
  call.bucket = bucket;
  sender_->SendOfStorage(document_, EncodeStorageBuckets(document_, call));
}

void SessionStorageBuckets::Freeze(ExecutionContext& window) {
  frozen_ = &window;
}

void SessionStorageBuckets::Resume() {
  frozen_.Clear();
}

void SessionStorageBuckets::DocumentGone() {
  frozen_.Clear();
  held_ = 0;
  if (host_ != 0) {
    sender_->RemoveStorageBucketHost(host_);
    host_ = 0;
  }
  questions_.clear();
  buckets_.clear();
}

bool SessionStorageBuckets::Used() const {
  return used_;
}

bool SessionStorageBuckets::HasBucket(uint64_t bucket) const {
  return buckets_.contains(bucket);
}

void SessionStorageBuckets::DocumentCommitted(uint64_t document) {
  // What the document before asked goes unheard.
  DocumentGone();
  host_ = sender_->AddStorageBucketHost(
      document, base::BindRepeating(
                    [](scoped_refptr<base::SingleThreadTaskRunner> runner,
                       base::WeakPtr<SessionStorageBuckets> self, uint64_t host,
                       PageStorageBucketAnswer answer) {
                      runner->PostTask(
                          FROM_HERE,
                          base::BindOnce(&SessionStorageBuckets::OnAnswer, self,
                                         host, std::move(answer)));
                    },
                    runner_, weak_factory_.GetWeakPtr()));
  document_ = document;
}

void SessionStorageBuckets::OnAnswer(uint64_t host,
                                     PageStorageBucketAnswer answer) {
  if (host != host_) {
    // An answer to a document before, which has gone.
    return;
  }
  if ((frozen_ || held_ > 0)) {
    ++held_;
    base::OnceClosure held =
        base::BindOnce(&SessionStorageBuckets::OnHeldAnswer,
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

void SessionStorageBuckets::OnHeldAnswer(uint64_t host,
                                         PageStorageBucketAnswer answer) {
  if (host != host_) {
    return;
  }
  if (frozen_) {
    frozen_->HoldTaskOf(
        runner_,
        base::BindOnce(&SessionStorageBuckets::OnHeldAnswer,
                       weak_factory_.GetWeakPtr(), host, std::move(answer)),
        /*delayed=*/false);
    return;
  }
  --held_;
  HandleAnswer(std::move(answer));
}

void SessionStorageBuckets::HandleAnswer(PageStorageBucketAnswer answer) {
  const auto found = questions_.find(answer.question);
  if (found == questions_.end()) {
    refuse_.Run(base::StrCat({"an answer to Storage Buckets question ",
                              base::NumberToString(answer.question),
                              ", which no script waits for"}));
    return;
  }
  if (answer.op == StorageBucketAnswerOp::kOpened &&
      answer.error == StorageBucketError::kNone) {
    buckets_.insert(answer.bucket);
  }
  Answer callback = std::move(found->second);
  questions_.erase(found);
  std::move(callback).Run(std::move(answer));
}

}  // namespace mitto
