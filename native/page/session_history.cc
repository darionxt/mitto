// Copyright 2013 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
//     (http://www.torchmobile.com/)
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

#include "mitto/page/session_history.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/strings/utf_string_conversions.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace mitto {
namespace {

// ToNavigationApiHistoryEntry(), for a document of `document_sequence_number`,
// which sees no URL of another document's entry that protects it.
Navigation::ApiEntry ToApiEntry(const HistoryItem& item,
                                int64_t document_sequence_number) {
  Navigation::ApiEntry entry;
  entry.key = item.navigation_api_key;
  entry.id = item.navigation_api_id;
  if (!item.protect_url_in_navigation_api ||
      item.document_sequence_number == document_sequence_number) {
    entry.url = base::UTF8ToUTF16(item.url.spec());
  }
  entry.document_sequence = item.document_sequence_number;
  entry.state = item.navigation_api_state;
  return entry;
}

// Whether `entry` is of the item and document of `item`, as
// UpdateStateForFrame() checks the frame entry that a state update goes to.
bool IsOfItem(const FrameNavigationEntry& entry, const HistoryItem& item) {
  return entry.item().item_sequence_number == item.item_sequence_number &&
         entry.item().document_sequence_number ==
             item.document_sequence_number;
}

}  // namespace

LocalDocumentState::LocalDocumentState(
    GURL about_base_url,
    std::optional<NavigationRequest> request,
    std::optional<network::ContentSecurityPolicy> required_csp,
    bool response_sandboxed)
    : about_base_url_(std::move(about_base_url)),
      request_(std::move(request)),
      required_csp_(std::move(required_csp)),
      response_sandboxed_(response_sandboxed) {}

LocalDocumentState::~LocalDocumentState() = default;

FrameNavigationEntry::FrameNavigationEntry(
    std::string unique_name,
    HistoryItem item,
    url::Origin origin,
    uint64_t record,
    bool same_document_entry,
    PageReferrerPolicy referrer_policy,
    scoped_refptr<const LocalDocumentState> local_state)
    : unique_name_(std::move(unique_name)),
      item_(std::move(item)),
      origin_(std::move(origin)),
      record_(record),
      same_document_entry_(same_document_entry),
      referrer_policy_(referrer_policy),
      local_state_(std::move(local_state)) {}

FrameNavigationEntry::~FrameNavigationEntry() = default;

void FrameNavigationEntry::Update(
    HistoryItem item,
    url::Origin origin,
    uint64_t record,
    bool same_document_entry,
    PageReferrerPolicy referrer_policy,
    scoped_refptr<const LocalDocumentState> local_state) {
  item_ = std::move(item);
  origin_ = std::move(origin);
  record_ = record;
  same_document_entry_ = same_document_entry;
  referrer_policy_ = referrer_policy;
  local_state_ = std::move(local_state);
}

SessionHistory::FramesToNavigate::FramesToNavigate() = default;
SessionHistory::FramesToNavigate::FramesToNavigate(FramesToNavigate&&) =
    default;
SessionHistory::FramesToNavigate& SessionHistory::FramesToNavigate::operator=(
    FramesToNavigate&&) = default;
SessionHistory::FramesToNavigate::~FramesToNavigate() = default;

SessionHistory::Node::Node() = default;
SessionHistory::Node::Node(const Node&) = default;
SessionHistory::Node& SessionHistory::Node::operator=(const Node&) = default;
SessionHistory::Node::~Node() = default;

SessionHistory::Entry::Entry() = default;
SessionHistory::Entry::Entry(const Entry&) = default;
SessionHistory::Entry& SessionHistory::Entry::operator=(const Entry&) = default;
SessionHistory::Entry::~Entry() = default;

SessionHistory::SessionHistory() {
  // CreateInitialEntry(): the tab's about:blank, which counts as one entry.
  Entry initial = MakeEntry(base::MakeRefCounted<FrameNavigationEntry>(
      std::string(), HistoryItem::Create(GURL(url::kAboutBlankURL)),
      url::Origin(), /*record=*/0, /*same_document_entry=*/false));
  initial.initial = true;
  entries_.push_back(std::move(initial));
}

SessionHistory::~SessionHistory() = default;

HistoryCounts SessionHistory::Counts() const {
  HistoryCounts counts;
  counts.index = static_cast<int>(current_);
  counts.length = static_cast<int>(entries_.size());
  return counts;
}

void SessionHistory::SetPendingIndex(std::optional<size_t> index) {
  CHECK(!index || *index < entries_.size());
  pending_index_ = index;
}

const FrameNavigationEntry& SessionHistory::RootAt(size_t index) const {
  CHECK_LT(index, entries_.size());
  return *entries_[index].root.entry;
}

const FrameNavigationEntry& SessionHistory::CurrentRoot() const {
  return RootAt(current_);
}

std::optional<size_t> SessionHistory::IndexOfKey(const std::u16string& key,
                                                 size_t from,
                                                 size_t first,
                                                 size_t end) const {
  // NavigateToNavigationApiKey(): back from `from` first, then forward, as
  // far as the entries of the current entry's origin go, each as
  // ShouldNavigateToEntryForNavigationApiKey() says.
  const url::Origin& origin = entries_[current_].root.entry->origin();
  // Whether the entry at `index` has the key, or nullopt to stop looking.
  const auto matches = [this, &key, &origin](size_t index) {
    const Entry& entry = entries_[index];
    if (entry.initial || !entry.root.entry->origin().IsSameOriginWith(origin)) {
      return std::optional<bool>();
    }
    return std::optional<bool>(entry.root.entry->item().navigation_api_key ==
                               key);
  };
  for (size_t index = std::min(from, end); index-- > first;) {
    const std::optional<bool> found = matches(index);
    if (!found) {
      break;
    }
    if (*found) {
      return index;
    }
  }
  for (size_t index = from + 1; index < end; ++index) {
    const std::optional<bool> found = matches(index);
    if (!found) {
      break;
    }
    if (*found) {
      return index;
    }
  }
  return std::nullopt;
}

std::optional<size_t> SessionHistory::IndexOfItem(
    int64_t item_sequence_number) const {
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i].root.entry->item().item_sequence_number ==
        item_sequence_number) {
      return i;
    }
  }
  return std::nullopt;
}

uint64_t SessionHistory::IdAt(size_t index) const {
  CHECK_LT(index, entries_.size());
  return entries_[index].id;
}

std::optional<size_t> SessionHistory::IndexOfId(uint64_t id) const {
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i].id == id) {
      return i;
    }
  }
  return std::nullopt;
}

const FrameNavigationEntry* SessionHistory::FrameEntryAt(
    size_t index,
    uint64_t frame_id) const {
  CHECK_LT(index, entries_.size());
  return EntryOfFrame(index, frame_id);
}

const FrameNavigationEntry* SessionHistory::CurrentFrameEntry(
    uint64_t frame_id) const {
  return EntryOfFrame(current_, frame_id);
}

std::optional<size_t> SessionHistory::IndexOfFrameKey(uint64_t frame_id,
                                                      const std::u16string& key,
                                                      size_t from,
                                                      size_t first,
                                                      size_t end) const {
  const FrameNavigationEntry* const current = EntryOfFrame(current_, frame_id);
  if (!current) {
    return std::nullopt;
  }
  const url::Origin& origin = current->origin();
  // Whether the frame's entry at `index` has the key, or nullopt to stop.
  const auto matches = [this, frame_id, &key, &origin](size_t index) {
    const FrameNavigationEntry* const entry = EntryOfFrame(index, frame_id);
    if (!entry || !entry->origin().IsSameOriginWith(origin)) {
      return std::optional<bool>();
    }
    return std::optional<bool>(entry->item().navigation_api_key == key);
  };
  for (size_t index = std::min(from, end); index-- > first;) {
    const std::optional<bool> found = matches(index);
    if (!found) {
      break;
    }
    if (*found) {
      return index;
    }
  }
  for (size_t index = from + 1; index < end; ++index) {
    const std::optional<bool> found = matches(index);
    if (!found) {
      break;
    }
    if (*found) {
      return index;
    }
  }
  return std::nullopt;
}

SessionHistory::FramesToNavigate SessionHistory::FramesToNavigateTo(
    size_t index,
    base::FunctionRef<std::optional<ShownEntry>(uint64_t frame_id)> shown,
    base::FunctionRef<bool(uint64_t frame_id,
                           const FrameNavigationEntry& entry)>
        makes_document_again) const {
  CHECK_LT(index, entries_.size());
  FramesToNavigate result;
  const Node& target = entries_[index].root;
  // Each frame's entry is compared with what the frame shows now, which a
  // frame's traversal that commits while the history is elsewhere keeps
  // apart from the current entry, as the controller compares it with the
  // frame's last committed entry (DetermineActionForHistoryNavigation()).
  const std::optional<ShownEntry> top = shown(0);
  CHECK(top);
  if (target.entry->item().item_sequence_number !=
      top->item_sequence_number) {
    result.root = true;
    // Another document's frames go with it.
    if (target.entry->item().document_sequence_number !=
        top->document_sequence_number) {
      return result;
    }
  }
  // Each frame that is there: one whose entry differs navigates, and the
  // frames of one that stays in its document are compared too, as
  // FindFramesToNavigate() goes on below a same-document load, while those of
  // one that loads another document go with it, as do those of one that
  // makes its document again. A frame stays within its document only for an
  // entry of the origin of the document there now too, as the controller
  // compares it with the last committed origin of the frame.
  const auto compare = [&result, shown, makes_document_again](
                           const Node& to, const auto& self) -> void {
    for (const Node& child : to.children) {
      const std::optional<ShownEntry> now = shown(child.frame_id);
      if (!now) {
        continue;
      }
      const HistoryItem& item = child.entry->item();
      if (item.item_sequence_number != now->item_sequence_number) {
        result.frames.emplace_back(child.frame_id, child.entry);
        if (item.document_sequence_number != now->document_sequence_number ||
            !child.entry->origin().IsSameOriginWith(now->origin) ||
            makes_document_again(child.frame_id, *child.entry)) {
          continue;
        }
      }
      self(child, self);
    }
  };
  compare(target, compare);
  return result;
}

Navigation::EntryArrays SessionHistory::DidCommitNavigation(
    const HistoryItem& item,
    FrameLoadType type,
    uint64_t record,
    int64_t traversed_item_sequence_number,
    std::optional<size_t> traversed_index) {
  // RendererDidNavigate() discards the pending entry, as every commit below
  // does.
  pending_index_.reset();
  const url::Origin origin = url::Origin::Create(item.url);
  Navigation::EntryArrays arrays;
  arrays.type = type;
  // The entry that the frame came from, if it is of the new origin.
  const Entry& old = entries_[current_];
  if (!old.initial && old.root.entry->origin().IsSameOriginWith(origin)) {
    arrays.previous =
        ToApiEntry(old.root.entry->item(), item.document_sequence_number);
  }
  // A traversal goes to the entry it went to, whose frame entry the new
  // document's item and navigation take, as Chrome's controller updates the
  // FrameNavigationEntry in place, or, if a new entry pruned it meanwhile,
  // takes the current entry's place, as Chrome 157 ends.
  if (type == FrameLoadType::kBackForward) {
    MoveToTraversedEntry(/*frame_id=*/0, traversed_item_sequence_number,
                         traversed_index);
  }
  // The new document has no frames yet, so the entry has its root alone.
  Entry entry = MakeEntry(base::MakeRefCounted<FrameNavigationEntry>(
      std::string(), item, origin, record, /*same_document_entry=*/false));
  if (type == FrameLoadType::kStandard && !old.initial) {
    PushEntry(std::move(entry));
  } else {
    // A replace, a reload, a traversal, and the first navigation, which
    // replaces the initial entry, keeping its ID.
    entry.id = entries_[current_].id;
    entries_[current_] = std::move(entry);
  }
  FillApiEntries(current_, /*frame_id=*/0, origin, arrays);
  return arrays;
}

Navigation::EntryArrays SessionHistory::DidRestoreDocument(
    scoped_refptr<FrameNavigationEntry> entry,
    std::optional<size_t> traversed_index) {
  pending_index_.reset();
  const HistoryItem item = entry->item();
  const url::Origin origin = entry->origin();
  // What it came from, before the current entry moves.
  const Entry& old = entries_[current_];
  Navigation::EntryArrays arrays;
  arrays.type = FrameLoadType::kBackForward;
  if (!old.initial && old.root.entry->origin().IsSameOriginWith(origin)) {
    arrays.previous =
        ToApiEntry(old.root.entry->item(), item.document_sequence_number);
  }
  if (traversed_index && *traversed_index < entries_.size() &&
      entries_[*traversed_index].root.entry->item().item_sequence_number ==
          item.item_sequence_number) {
    current_ = *traversed_index;
  } else if (const std::optional<size_t> index =
                 IndexOfItem(item.item_sequence_number)) {
    current_ = *index;
  } else {
    // The document comes back after the entry that a listener pushed, whose
    // push took the place of those ahead of it, as Chrome ends.
    PushEntry(MakeEntry(std::move(entry)));
  }
  FillApiEntries(current_, /*frame_id=*/0, origin, arrays);
  return arrays;
}

scoped_refptr<FrameNavigationEntry> SessionHistory::CurrentRootRef() const {
  return entries_[current_].root.entry;
}

void SessionHistory::DidCommitSameDocumentNavigation(
    const HistoryItem& item,
    const url::Origin& origin,
    FrameLoadType type,
    uint64_t record,
    PageReferrerPolicy referrer_policy,
    std::optional<size_t> traversed_index) {
  // An entry within the document repeats the navigation that made the
  // document, with the document's origin as its Initiator. The document
  // keeps its frames, and so does the entry.
  switch (type) {
    case FrameLoadType::kStandard: {
      pending_index_.reset();
      Entry copy = CopyCurrentEntry();
      copy.root.entry = base::MakeRefCounted<FrameNavigationEntry>(
          std::string(), item, origin, record, /*same_document_entry=*/true,
          referrer_policy);
      PushEntry(std::move(copy));
      return;
    }
    case FrameLoadType::kReplaceCurrentItem:
    case FrameLoadType::kReload:
      // Within its document, the entry changes where it is, so that the
      // entries that a frame's navigation made from it show the change too,
      // as Chrome's controller updates the main frame's entry, and keeps its
      // pending entry for another traversal (keep_pending_entry).
      entries_[current_].root.entry->Update(item, origin, record,
                                            /*same_document_entry=*/true,
                                            referrer_policy, nullptr);
      return;
    case FrameLoadType::kBackForward: {
      // A traversal's commit discards the pending entry that it goes to, but
      // keeps a later traversal's, as keep_pending_entry has it for one
      // within the document that is not the pending entry's request.
      const std::optional<size_t> pending =
          std::exchange(pending_index_, std::nullopt);
      MoveToTraversedEntry(/*frame_id=*/0, item.item_sequence_number,
                           traversed_index);
      if (pending != current_) {
        pending_index_ = pending;
      }
      return;
    }
  }
}

void SessionHistory::SetCurrentProtectUrl(uint64_t frame_id, bool protect) {
  Node& root = entries_[current_].root;
  Node* const node = frame_id == 0 ? &root : FindNode(root, frame_id);
  if (!node || !node->entry) {
    return;
  }
  HistoryItem item = node->entry->item();
  item.protect_url_in_navigation_api = protect;
  node->entry->set_item(item);
}

void SessionHistory::SetCurrentScrollOffset(uint64_t frame_id,
                                            const HistoryItem& item) {
  Node& root = entries_[current_].root;
  if (Node* const node = frame_id == 0 ? &root : FindNode(root, frame_id);
      node && node->entry && IsOfItem(*node->entry, item)) {
    node->entry->set_scroll_offset(item.scroll_offset);
  }
}

void SessionHistory::UpdateCurrentItem(const HistoryItem& item) {
  FrameNavigationEntry& entry = *entries_[current_].root.entry;
  if (IsOfItem(entry, item)) {
    entry.set_item(item);
  }
}

void SessionHistory::KeepSameDocumentEntry(uint64_t frame_id,
                                           PageReferrerPolicy referrer_policy) {
  Node* const node = FindNode(entries_[current_].root, frame_id);
  if (!node || !node->entry) {
    return;
  }
  FrameNavigationEntry& entry = *node->entry;
  entry.Update(entry.item(), entry.origin(), entry.record(),
               /*same_document_entry=*/true, referrer_policy,
               entry.local_state());
}

Navigation::EntryArrays SessionHistory::DidCommitFrameNavigation(
    uint64_t frame_id,
    uint64_t parent_id,
    const HistoryItem& item,
    const url::Origin& origin,
    FrameLoadType type,
    uint64_t record,
    int64_t traversed_item_sequence_number,
    std::optional<size_t> traversed_index,
    bool from_initial_empty_document,
    const GURL& url,
    scoped_refptr<const LocalDocumentState> local_state) {
  // RendererDidNavigate() discards the pending entry for a frame's document
  // that adds an entry, and RendererDidNavigateAutoSubframe() keeps it for
  // one that adds none but for a traversal to another entry, which
  // MoveToTraversedEntry() discards it for.
  if (type == FrameLoadType::kStandard) {
    pending_index_.reset();
  }
  // The ID that KeepNewEntryId() kept for the frame's new entry.
  uint64_t kept_id = 0;
  if (kept_entry_frame_id_ == frame_id) {
    kept_id = std::exchange(kept_entry_id_, 0);
    kept_entry_frame_id_ = 0;
  }
  Navigation::EntryArrays arrays;
  arrays.type = type;
  // The frame's entry that it came from, if it is of the new origin.
  if (const Node* const old = FindNode(entries_[current_].root, frame_id);
      old && old->entry->origin().IsSameOriginWith(origin)) {
    arrays.previous =
        ToApiEntry(old->entry->item(), item.document_sequence_number);
  }
  if (type == FrameLoadType::kBackForward) {
    MoveToTraversedEntry(frame_id, traversed_item_sequence_number,
                         traversed_index);
  }
  auto entry = base::MakeRefCounted<FrameNavigationEntry>(
      std::string(), item, origin, record, /*same_document_entry=*/false,
      PageReferrerPolicy::kDocument, local_state);
  // The new document has no frames yet, so the frame's node loses its
  // children, in the current entry only.
  Node* node = nullptr;
  if (type == FrameLoadType::kStandard &&
      FindNode(entries_[current_].root, frame_id)) {
    Entry copy = CopyCurrentEntry();
    if (kept_id) {
      copy.id = kept_id;
    }
    node = FindNode(copy.root, frame_id);
    node->entry = std::move(entry);
    node->children.clear();
    PushEntry(std::move(copy));
  } else if ((node = FindOrAddNode(entries_[current_], frame_id, parent_id))) {
    // RendererDidNavigateAutoSubframe(): a reload, a traversal, the frame's
    // first document after its initial about:blank, and another document at
    // the same URL change the frame's entry where it is, which other entries
    // may share, UpdatePolicy::kUpdate; a document at another URL takes a new
    // entry, which the current entry alone has, kReplace.
    if (node->entry &&
        (type == FrameLoadType::kReload ||
         type == FrameLoadType::kBackForward || from_initial_empty_document ||
         node->entry->item().url == url)) {
      node->entry->Update(item, origin, record, /*same_document_entry=*/false,
                          PageReferrerPolicy::kDocument, local_state);
    } else {
      node->entry = std::move(entry);
    }
    node->children.clear();
  } else {
    // A frame under one that has no entry, such as a frame that its parent's
    // initial about:blank holds, has none either.
    return arrays;
  }
  FillApiEntries(current_, frame_id, origin, arrays);
  return arrays;
}

void SessionHistory::DidCommitFrameSameDocumentNavigation(
    uint64_t frame_id,
    uint64_t parent_id,
    const HistoryItem& item,
    const url::Origin& origin,
    FrameLoadType type,
    uint64_t record,
    PageReferrerPolicy referrer_policy,
    std::optional<size_t> traversed_index,
    scoped_refptr<const LocalDocumentState> local_state) {
  // As for DidCommitFrameNavigation().
  if (type == FrameLoadType::kStandard) {
    pending_index_.reset();
  }
  if (type == FrameLoadType::kBackForward) {
    MoveToTraversedEntry(frame_id, item.item_sequence_number, traversed_index);
    return;
  }
  auto entry = base::MakeRefCounted<FrameNavigationEntry>(
      std::string(), item, origin, record, /*same_document_entry=*/true,
      referrer_policy, local_state);
  if (type == FrameLoadType::kStandard) {
    Entry copy = CopyCurrentEntry();
    if (Node* const node = FindOrAddNode(copy, frame_id, parent_id)) {
      node->entry = std::move(entry);
      PushEntry(std::move(copy));
    }
    return;
  }
  // A replace within the document changes the frame's entry where it is, as
  // for UpdatePolicy::kUpdate.
  if (Node* const node =
          FindOrAddNode(entries_[current_], frame_id, parent_id)) {
    if (node->entry) {
      node->entry->Update(item, origin, record, /*same_document_entry=*/true,
                          referrer_policy, local_state);
    } else {
      node->entry = std::move(entry);
    }
  }
}

Navigation::EntryArrays SessionHistory::DidFailFrameTraversal(
    uint64_t frame_id,
    const scoped_refptr<FrameNavigationEntry>& entry,
    std::optional<size_t> traversed_index) {
  Navigation::EntryArrays arrays;
  arrays.type = FrameLoadType::kBackForward;
  if (!MoveToTraversedEntry(frame_id, entry->item().item_sequence_number,
                            traversed_index)) {
    if (Node* const node = FindNode(entries_[current_].root, frame_id);
        node && node->entry) {
      node->entry->Update(entry->item(), entry->origin(), entry->record(),
                          entry->same_document_entry(),
                          entry->referrer_policy(), entry->local_state());
    }
  }
  return arrays;
}

std::optional<HistoryCounts> SessionHistory::CountsAfterFrameErrorPage(
    uint64_t frame_id,
    FrameLoadType type,
    std::optional<int64_t> traversed_item_sequence_number,
    std::optional<size_t> traversed_index) const {
  HistoryCounts counts = Counts();
  // DidFailFrameTraversal() moves to the traversal's entry, or keeps the
  // current one where the traversal's is gone.
  if (traversed_item_sequence_number) {
    const std::optional<size_t> index = FindTraversedEntry(
        frame_id, *traversed_item_sequence_number, traversed_index);
    if (!index || *index == current_) {
      return std::nullopt;
    }
    counts.index = static_cast<int>(*index);
    return counts;
  }
  // DidCommitFrameNavigation() discards the pending entry for kStandard
  // alone, and adds an entry after the current one, in place of the forward
  // ones, where the frame has an entry.
  if (type != FrameLoadType::kStandard) {
    return std::nullopt;
  }
  if (FindNode(entries_[current_].root, frame_id)) {
    counts.index = static_cast<int>(current_ + 1);
    counts.length = counts.index + 1;
  }
  return counts;
}

size_t SessionHistory::OldestDroppedByNewEntry() const {
  return current_ + 1 >= kMaxEntries ? 1 : 0;
}

uint64_t SessionHistory::KeepNewEntryId(uint64_t frame_id) {
  kept_entry_frame_id_ = frame_id;
  kept_entry_id_ = ++last_entry_id_;
  return kept_entry_id_;
}

void SessionHistory::UpdateCurrentFrameItem(uint64_t frame_id,
                                            const HistoryItem& item) {
  if (Node* const node = FindNode(entries_[current_].root, frame_id);
      node && node->entry && IsOfItem(*node->entry, item)) {
    node->entry->set_item(item);
  }
}

void SessionHistory::SetCurrentIndex(size_t index) {
  CHECK_LT(index, entries_.size());
  pending_index_.reset();
  current_ = index;
}

void SessionHistory::RemoveCurrentFrameNode(uint64_t frame_id) {
  const auto remove = [frame_id](Node& node, const auto& self) -> bool {
    for (auto it = node.children.begin(); it != node.children.end(); ++it) {
      if (it->frame_id == frame_id) {
        node.children.erase(it);
        return true;
      }
      if (self(*it, self)) {
        return true;
      }
    }
    return false;
  };
  remove(entries_[current_].root, remove);
}

std::set<uint64_t> SessionHistory::RecordsHeld() const {
  std::set<uint64_t> records;
  const auto collect = [&records](const Node& node, const auto& self) -> void {
    if (node.entry && node.entry->record() != 0) {
      records.insert(node.entry->record());
    }
    for (const Node& child : node.children) {
      self(child, self);
    }
  };
  for (const Entry& entry : entries_) {
    collect(entry.root, collect);
  }
  return records;
}

std::map<uint64_t, std::vector<std::u16string>>
SessionHistory::TakeRemovedKeys() {
  return std::exchange(removed_keys_, {});
}

void SessionHistory::PushEntry(Entry entry) {
  // RemovedEntriesTracker: the keys of each frame's entries that go, which
  // the documents that show them hear of unless an entry left has them.
  std::map<uint64_t, std::set<std::u16string>> gone;
  const auto collect = [&gone](const Node& node, const auto& self) -> void {
    if (node.entry && !node.entry->item().navigation_api_key.empty()) {
      gone[node.frame_id].insert(node.entry->item().navigation_api_key);
    }
    for (const Node& child : node.children) {
      self(child, self);
    }
  };
  for (size_t index = current_ + 1; index < entries_.size(); ++index) {
    collect(entries_[index].root, collect);
  }
  entries_.resize(current_ + 1);
  // PruneOldestSkippableEntryIfFull(): the oldest goes, as each entry before
  // one that a Page's script added is skippable, the Page having no user
  // activation.
  if (entries_.size() >= kMaxEntries) {
    collect(entries_.front().root, collect);
    entries_.erase(entries_.begin());
  }
  entries_.push_back(std::move(entry));
  current_ = entries_.size() - 1;
  if (gone.empty()) {
    return;
  }
  std::set<std::u16string> kept;
  const auto keep = [&kept](const Node& node, const auto& self) -> void {
    if (node.entry) {
      kept.insert(node.entry->item().navigation_api_key);
    }
    for (const Node& child : node.children) {
      self(child, self);
    }
  };
  for (const Entry& left : entries_) {
    keep(left.root, keep);
  }
  for (const auto& [frame_id, keys] : gone) {
    for (const std::u16string& key : keys) {
      if (!kept.contains(key)) {
        removed_keys_[frame_id].push_back(key);
      }
    }
  }
}

void SessionHistory::FillApiEntries(size_t index,
                                    uint64_t frame_id,
                                    const url::Origin& origin,
                                    Navigation::EntryArrays& arrays) const {
  // PopulateSingleNavigationApiHistoryEntryVector(): outwards while the
  // frame's entries are of the origin, each item once.
  const FrameNavigationEntry* const at = EntryOfFrame(index, frame_id);
  if (!at) {
    return;
  }
  const int64_t document_sequence_number = at->item().document_sequence_number;
  const auto fill = [this, frame_id, &origin, at, document_sequence_number](
                        size_t from, bool back,
                        std::vector<Navigation::ApiEntry>& out) {
    int64_t last = at->item().item_sequence_number;
    size_t i = from;
    while (back ? i > 0 : i + 1 < entries_.size()) {
      i = back ? i - 1 : i + 1;
      const FrameNavigationEntry* const entry = EntryOfFrame(i, frame_id);
      if (entries_[i].initial || !entry ||
          !entry->origin().IsSameOriginWith(origin)) {
        break;
      }
      const HistoryItem& item = entry->item();
      if (item.item_sequence_number == last) {
        continue;
      }
      last = item.item_sequence_number;
      out.push_back(ToApiEntry(item, document_sequence_number));
    }
  };
  fill(index, /*back=*/true, arrays.back);
  std::reverse(arrays.back.begin(), arrays.back.end());
  fill(index, /*back=*/false, arrays.forward);
}

SessionHistory::Entry SessionHistory::MakeEntry(
    scoped_refptr<FrameNavigationEntry> root) {
  Entry entry;
  entry.root.entry = std::move(root);
  entry.id = ++last_entry_id_;
  return entry;
}

SessionHistory::Entry SessionHistory::CopyCurrentEntry() {
  Entry copy = entries_[current_];
  copy.id = ++last_entry_id_;
  copy.initial = false;
  return copy;
}

// static
SessionHistory::Node* SessionHistory::FindNode(Node& node, uint64_t frame_id) {
  return const_cast<Node*>(FindNode(std::as_const(node), frame_id));
}

// static
const SessionHistory::Node* SessionHistory::FindNode(const Node& node,
                                                     uint64_t frame_id) {
  if (node.frame_id == frame_id) {
    return &node;
  }
  for (const Node& child : node.children) {
    if (const Node* const found = FindNode(child, frame_id)) {
      return found;
    }
  }
  return nullptr;
}

// static
SessionHistory::Node* SessionHistory::FindOrAddNode(Entry& entry,
                                                    uint64_t frame_id,
                                                    uint64_t parent_id) {
  if (Node* const node = FindNode(entry.root, frame_id)) {
    return node;
  }
  Node* const parent = FindNode(entry.root, parent_id);
  if (!parent) {
    return nullptr;
  }
  Node& child = parent->children.emplace_back();
  child.frame_id = frame_id;
  return &child;
}

const FrameNavigationEntry* SessionHistory::EntryOfFrame(
    size_t index,
    uint64_t frame_id) const {
  const Node* const node = FindNode(entries_[index].root, frame_id);
  return node ? node->entry.get() : nullptr;
}

std::optional<size_t> SessionHistory::FindTraversedEntry(
    uint64_t frame_id,
    int64_t item_sequence_number,
    std::optional<size_t> traversed_index) const {
  // The entry that the traversal went to, as Chrome's controller commits its
  // pending entry, which other entries may share the frame's entry with.
  const auto has_item = [this, frame_id, item_sequence_number](size_t index) {
    const FrameNavigationEntry* const entry = EntryOfFrame(index, frame_id);
    return entry && entry->item().item_sequence_number == item_sequence_number;
  };
  if (traversed_index && *traversed_index < entries_.size() &&
      has_item(*traversed_index)) {
    return traversed_index;
  }
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (has_item(i)) {
      return i;
    }
  }
  return std::nullopt;
}

bool SessionHistory::MoveToTraversedEntry(
    uint64_t frame_id,
    int64_t item_sequence_number,
    std::optional<size_t> traversed_index) {
  const std::optional<size_t> index =
      FindTraversedEntry(frame_id, item_sequence_number, traversed_index);
  if (!index) {
    return false;
  }
  // A frame's commit of a traversal to another entry discards the pending
  // entry, as RendererDidNavigateAutoSubframe() does, and one to the current
  // entry keeps it.
  if (*index != current_) {
    pending_index_.reset();
    current_ = *index;
  }
  return true;
}

}  // namespace mitto
