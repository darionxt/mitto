// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/workers/worklet_module_responses_map.cc

#include "mitto/dom/worklet_module_responses_map.h"

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

// What has come of one module's fetch, and who waits for it.
class WorkletModuleResponsesMap::Entry final
    : public cppgc::GarbageCollected<Entry> {
 public:
  enum class State { kFetching, kFetched, kFailed };

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(clients_); }

  State GetState() const { return state_; }
  const WorkletModuleError& GetError() const { return error_; }

  // Answers `client` from a task, once the fetch has ended.
  void AddClient(Client& client) {
    if (state_ == State::kFetching) {
      clients_.push_back(&client);
    } else {
      Answer(client);
    }
  }

  void SetParams(const ModuleScriptCreationParams& params) {
    CHECK(state_ == State::kFetching);
    state_ = State::kFetched;
    params_ = params;
    AnswerAll();
  }

  void SetError(const WorkletModuleError& error) {
    CHECK(state_ == State::kFetching);
    state_ = State::kFailed;
    error_ = error;
    AnswerAll();
  }

 private:
  void Answer(Client& client) const {
    if (state_ == State::kFailed) {
      client.PostTask(base::BindOnce(
          [](const cppgc::Persistent<Client>& client) { client->OnFailed(); },
          cppgc::Persistent<Client>(&client)));
      return;
    }
    client.PostTask(base::BindOnce(
        [](const cppgc::Persistent<Client>& client,
           const ModuleScriptCreationParams& params) {
          client->OnFetched(params);
        },
        cppgc::Persistent<Client>(&client), params_));
  }

  void AnswerAll() {
    for (size_t i = 0; i < clients_.size(); ++i) {
      Answer(*clients_[i]);
    }
    clients_.clear();
  }

  State state_ = State::kFetching;
  HeapVector<Client> clients_;
  ModuleScriptCreationParams params_;
  WorkletModuleError error_;
};

// Upstream: third_party/blink/renderer/core/workers/worklet_module_tree_client.cc
std::string WorkletModuleErrorSuffix(const WorkletModuleError& error) {
  switch (error.type) {
    case WorkletModuleError::Type::kHttp:
      return base::StrCat({" (HTTP status: ",
                           base::NumberToString(error.http_status_code), ")"});
    case WorkletModuleError::Type::kCors:
      return " (CORS or access check error)";
    case WorkletModuleError::Type::kNetwork:
      return " (Network error)";
    case WorkletModuleError::Type::kMime:
      return " (MIME type mismatch)";
    case WorkletModuleError::Type::kIntegrity:
      return " (SRI integrity check failed)";
    case WorkletModuleError::Type::kUnknown:
    case WorkletModuleError::Type::kDisposed:
      return std::string();
  }
}

WorkletModuleResponsesMap::WorkletModuleResponsesMap() = default;
WorkletModuleResponsesMap::~WorkletModuleResponsesMap() = default;

void WorkletModuleResponsesMap::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(entries_);
}

WorkletModuleResponsesMap::Entry* WorkletModuleResponsesMap::Find(
    const GURL& url,
    ModuleType module_type) const {
  const auto found = index_.find(Key(url.spec(), module_type));
  return found == index_.end() ? nullptr : entries_[found->second];
}

bool WorkletModuleResponsesMap::GetEntry(const GURL& url,
                                         ModuleType module_type,
                                         Client& client) {
  DCHECK(module_type != ModuleType::kInvalid);
  if (!is_available_ || !url.is_valid()) {
    client.PostTask(base::BindOnce(
        [](const cppgc::Persistent<Client>& client) { client->OnFailed(); },
        cppgc::Persistent<Client>(&client)));
    return true;
  }
  // Steps 3 and 4: wait for the entry, or take its value.
  if (Entry* const entry = Find(url, module_type)) {
    entry->AddClient(client);
    return true;
  }
  // Step 5: "Create an entry in cache with key url and value "fetching"."
  Entry* const entry = bindings::MakeGarbageCollected<Entry>();
  entry->AddClient(client);
  index_.emplace(Key(url.spec(), module_type), entries_.size());
  entries_.push_back(entry);
  return false;
}

std::optional<WorkletModuleError> WorkletModuleResponsesMap::GetEntryError(
    const GURL& url,
    ModuleType module_type) const {
  if (!url.is_valid()) {
    return std::nullopt;
  }
  const Entry* const entry = Find(url, module_type);
  if (!entry || entry->GetState() != Entry::State::kFailed) {
    return std::nullopt;
  }
  return entry->GetError();
}

void WorkletModuleResponsesMap::SetEntryParams(
    const GURL& url,
    ModuleType module_type,
    const ModuleScriptCreationParams& params) {
  if (!is_available_) {
    return;
  }
  Entry* const entry = Find(url, module_type);
  CHECK(entry);
  entry->SetParams(params);
}

void WorkletModuleResponsesMap::SetEntryError(const GURL& url,
                                              ModuleType module_type,
                                              const WorkletModuleError& error) {
  if (!is_available_) {
    return;
  }
  Entry* const entry = Find(url, module_type);
  CHECK(entry);
  entry->SetError(error);
}

void WorkletModuleResponsesMap::Dispose() {
  is_available_ = false;
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i]->GetState() == Entry::State::kFetching) {
      entries_[i]->SetError({.type = WorkletModuleError::Type::kDisposed});
    }
  }
  index_.clear();
  entries_.clear();
}

}  // namespace mitto
