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
//
// The session history of a Page's tab, on the Page program's main thread, as
// Chrome's browser keeps it in its NavigationController: a list of entries,
// at most 50, each a tree of frame entries, one per frame, with the
// top-level frame's at the root, and the entry that the frames show now. The
// Page holds every frame of a tab, so the list is the Page's, beside its
// frames, and history.length is its own count, at once, as the renderer's
// copy of it is in Chrome.
//
// A frame entry holds what its document's HistoryItem holds, and the ID of
// the document whose navigation the Session made, which a traversal to it
// repeats, as the Session never takes the Page's word for an Initiator or a
// Referer. The root matches the top-level frame by its place, and a child
// matches a frame by the frame's ID in the Page, as Chrome's
// TreeNode::MatchesFrame() matches a FrameTreeNode ID first; a frame made
// anew, such as under a parent that reloaded, takes no entry of the frame
// that it replaces, which Chrome finds by the frame's unique name, a Known
// Gap.
//
// Upstream: content/browser/renderer_host/navigation_controller_impl.cc
// Upstream: content/browser/renderer_host/navigation_entry_impl.cc
// Upstream: content/browser/renderer_host/frame_navigation_entry.cc

#ifndef MITTO_PAGE_SESSION_HISTORY_H_
#define MITTO_PAGE_SESSION_HISTORY_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/function_ref.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/history_item.h"
#include "mitto/dom/navigation.h"
#include "mitto/dom/navigation_client.h"
#include "mitto/page_messages.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

// What a frame's document that the Page made without the network took as its
// navigation started, which a traversal to the frame's entry of it gives a
// document again, as Chrome's FrameNavigationEntry keeps the initiator's base
// URL and origin and the policy container that the document took.
class LocalDocumentState final : public base::RefCounted<LocalDocumentState> {
 public:
  LocalDocumentState(GURL about_base_url,
                     std::optional<NavigationRequest> request,
                     std::optional<network::ContentSecurityPolicy> required_csp,
                     bool response_sandboxed);

  LocalDocumentState(const LocalDocumentState&) = delete;
  LocalDocumentState& operator=(const LocalDocumentState&) = delete;

  // The about base URL of an about:blank's or a srcdoc's document, as Chrome's
  // FrameNavigationEntry keeps its initiator_base_url: empty for any other.
  const GURL& about_base_url() const { return about_base_url_; }
  // For an about:blank's, a data: URL's or a blob: URL's, the navigation's
  // request as it started, with what it took of its initiator, holding no
  // Blob and no body: none for a srcdoc's, which takes its parent's now.
  const std::optional<NavigationRequest>& request() const { return request_; }
  // The policy that CSP Embedded Enforcement required of it then.
  const std::optional<network::ContentSecurityPolicy>& required_csp() const {
    return required_csp_;
  }
  // Whether an about:blank's took the sandbox of its initiator's response.
  bool response_sandboxed() const { return response_sandboxed_; }

 private:
  friend class base::RefCounted<LocalDocumentState>;
  ~LocalDocumentState();

  const GURL about_base_url_;
  const std::optional<NavigationRequest> request_;
  const std::optional<network::ContentSecurityPolicy> required_csp_;
  const bool response_sandboxed_;
};

// What one frame shows at one entry, which entries that the frame did not
// change share, as Chrome's FrameNavigationEntry is shared.
class FrameNavigationEntry final
    : public base::RefCounted<FrameNavigationEntry> {
 public:
  FrameNavigationEntry(
      std::string unique_name,
      HistoryItem item,
      url::Origin origin,
      uint64_t record,
      bool same_document_entry,
      PageReferrerPolicy referrer_policy = PageReferrerPolicy::kDocument,
      scoped_refptr<const LocalDocumentState> local_state = nullptr);

  FrameNavigationEntry(const FrameNavigationEntry&) = delete;
  FrameNavigationEntry& operator=(const FrameNavigationEntry&) = delete;

  // Blink's unique name of its frame, empty for the top-level frame.
  const std::string& unique_name() const { return unique_name_; }
  const HistoryItem& item() const { return item_; }
  void set_item(HistoryItem item) { item_ = std::move(item); }
  void set_scroll_offset(const std::optional<gfx::Vector2dF>& offset) {
    item_.scroll_offset = offset;
  }
  // The origin of the document that committed it, which its URL does not say
  // once document.open() gave the document another's.
  const url::Origin& origin() const { return origin_; }
  // The document whose navigation the Session made, which a traversal to the
  // entry repeats: its ID, 0 for none, as for the initial about:blank.
  uint64_t record() const { return record_; }
  // Whether a navigation within that document made the entry, whose URL the
  // Session heard of then.
  bool same_document_entry() const { return same_document_entry_; }
  // The policy that the record's Referer goes with for the entry: for one
  // that a navigation within the document made, the document's policy then.
  PageReferrerPolicy referrer_policy() const { return referrer_policy_; }
  // What a frame's document that the Page made without the network took as
  // its navigation started, which a traversal to the entry gives a document
  // again: none for any other.
  const scoped_refptr<const LocalDocumentState>& local_state() const {
    return local_state_;
  }
  // Its about base URL, empty for none.
  const GURL& about_base_url() const {
    return local_state_ ? local_state_->about_base_url() : GURL::EmptyGURL();
  }

  // UpdateEntry(): a commit that adds no entry changes the entry where it is,
  // so that each entry that shares it shows the change, as Chrome's
  // AddOrUpdateFrameEntry() updates a FrameNavigationEntry in place for
  // UpdatePolicy::kUpdate.
  void Update(HistoryItem item,
              url::Origin origin,
              uint64_t record,
              bool same_document_entry,
              PageReferrerPolicy referrer_policy,
              scoped_refptr<const LocalDocumentState> local_state);

 private:
  friend class base::RefCounted<FrameNavigationEntry>;
  ~FrameNavigationEntry();

  const std::string unique_name_;
  HistoryItem item_;
  url::Origin origin_;
  uint64_t record_;
  bool same_document_entry_;
  PageReferrerPolicy referrer_policy_;
  scoped_refptr<const LocalDocumentState> local_state_;
};

class SessionHistory final {
 public:
  // Chrome's kMaxSessionHistoryEntries.
  static constexpr size_t kMaxEntries = 50;

  // A history with the tab's initial entry alone, at about:blank, which the
  // first navigation replaces.
  SessionHistory();

  SessionHistory(const SessionHistory&) = delete;
  SessionHistory& operator=(const SessionHistory&) = delete;

  ~SessionHistory();

  // What a traversal to an entry navigates, as FindFramesToNavigate() works
  // it out: the top-level frame, whose entry differs, and each frame whose
  // entry differs, topmost first, by the frame's ID, with the entry that it
  // goes to, but none under a frame that loads another document. None for an
  // entry that differs only for frames that are gone.
  struct FramesToNavigate {
    FramesToNavigate();
    FramesToNavigate(FramesToNavigate&&);
    FramesToNavigate& operator=(FramesToNavigate&&);
    ~FramesToNavigate();

    bool root = false;
    std::vector<std::pair<uint64_t, scoped_refptr<FrameNavigationEntry>>>
        frames;
  };

  // Where the history is: the current entry's index and how many there are.
  HistoryCounts Counts() const;
  // The entry that the latest traversal that the page asked for goes to, as
  // Chrome's controller keeps its pending entry from GoToIndex() on, until
  // the traversal goes nowhere or a commit discards it (RendererDidNavigate()):
  // any of the top-level frame but one within its document that adds no entry
  // (keep_pending_entry), and a frame's that adds an entry or goes to another
  // one, but not one that adds none (RendererDidNavigateAutoSubframe()). None
  // once a commit has discarded it.
  std::optional<size_t> pending_index() const { return pending_index_; }
  void SetPendingIndex(std::optional<size_t> index);
  // The top-level frame's entry at `index`, which must be one.
  const FrameNavigationEntry& RootAt(size_t index) const;
  // The current entry's top-level frame entry.
  const FrameNavigationEntry& CurrentRoot() const;
  // The index of the entry whose top-level frame entry has the Navigation
  // API key `key`, as Chrome's controller finds it from the entry at `from`,
  // its pending one or else the current one: the nearest before it, then the
  // nearest after it, of the current entry's origin, and never that entry,
  // among the entries from `first` up to before `end`, those that a frame's
  // error page that commits leaves of them.
  std::optional<size_t> IndexOfKey(const std::u16string& key,
                                   size_t from,
                                   size_t first,
                                   size_t end) const;
  // The index of the entry whose top-level frame entry is the item of
  // sequence number `item_sequence_number`, if one still is.
  std::optional<size_t> IndexOfItem(int64_t item_sequence_number) const;
  // The ID of the entry at `index`, which no other entry ever has, as
  // Chrome's NavigationEntry::GetUniqueID(), and the index of the entry of
  // ID `id`, if it is still one.
  uint64_t IdAt(size_t index) const;
  std::optional<size_t> IndexOfId(uint64_t id) const;

  // The entry of frame `frame_id`, a child frame's ID, at the entry at
  // `index`, or the current one, or null where the frame has none.
  const FrameNavigationEntry* FrameEntryAt(size_t index,
                                           uint64_t frame_id) const;
  const FrameNavigationEntry* CurrentFrameEntry(uint64_t frame_id) const;
  // IndexOfKey() for the entries of frame `frame_id`, from its entry at
  // `from`, as Chrome's controller finds a frame's key among its frame
  // entries.
  std::optional<size_t> IndexOfFrameKey(uint64_t frame_id,
                                        const std::u16string& key,
                                        size_t from,
                                        size_t first,
                                        size_t end) const;
  // What a frame shows now, which FindFramesToNavigate() compares an entry
  // with: the item that its document is at, and the document's origin, as
  // Chrome's controller takes the frame's last committed FrameNavigationEntry
  // and origin.
  struct ShownEntry {
    int64_t item_sequence_number = 0;
    int64_t document_sequence_number = 0;
    url::Origin origin;
  };
  // What a traversal to the entry at `index` navigates, where `shown` gives
  // what the frame of ID `frame_id`, 0 for the top-level one, shows now, or
  // nothing for a frame that is not there, and `makes_document_again` says
  // whether a frame's traversal to an entry of its document makes the
  // document again, as for a frame that has committed no navigation
  // (DetermineActionForHistoryNavigation()), whose frames go with it then.
  FramesToNavigate FramesToNavigateTo(
      size_t index,
      base::FunctionRef<std::optional<ShownEntry>(uint64_t frame_id)> shown,
      base::FunctionRef<bool(uint64_t frame_id,
                             const FrameNavigationEntry& entry)>
          makes_document_again) const;

  // The top-level frame committed a new document of `item`, the response of
  // the navigation that made document `record`: a new entry, in place of
  // forward ones, for kStandard, unless the current one is the initial
  // entry, for kBackForward the entry at `traversed_index` that the traversal
  // went to, if it is still the one of item `traversed_item_sequence_number`,
  // or else the entry of that item, which takes `item` and `record`, and
  // otherwise the current one replaced. Returns the entries that the new
  // document's Navigation API starts with.
  Navigation::EntryArrays DidCommitNavigation(
      const HistoryItem& item,
      FrameLoadType type,
      uint64_t record,
      int64_t traversed_item_sequence_number = 0,
      std::optional<size_t> traversed_index = std::nullopt);
  // The current entry's frame entry of the top-level frame.
  scoped_refptr<FrameNavigationEntry> CurrentRootRef() const;
  // The back/forward cache restored the document that left at entry `entry`,
  // which becomes the current one as it was, or, if a new entry pruned it
  // meanwhile, comes after the current one, as Chrome ends. Returns the
  // entries that the document's Navigation API takes again.
  Navigation::EntryArrays DidRestoreDocument(
      scoped_refptr<FrameNavigationEntry> entry,
      std::optional<size_t> traversed_index = std::nullopt);
  // The top-level frame's document, document `record`, committed a
  // navigation within itself to `item`: a new entry for kStandard, which
  // keeps the entries of its frames, the current one replaced for
  // kReplaceCurrentItem and kReload, and for kBackForward the entry at
  // `traversed_index`, if it has the item, or else the entry of the item,
  // became the current one.
  void DidCommitSameDocumentNavigation(
      const HistoryItem& item,
      const url::Origin& origin,
      FrameLoadType type,
      uint64_t record,
      PageReferrerPolicy referrer_policy,
      std::optional<size_t> traversed_index = std::nullopt);
  // Whether frame `frame_id`'s entry in the current entry, the top-level
  // one's for 0, keeps its URL from other documents' Navigation API entries,
  // as NavigationControllerImpl::DidChangeReferrerPolicy() sets it whatever
  // item the entry is of.
  void SetCurrentProtectUrl(uint64_t frame_id, bool protect);
  // The same frame's entry takes the scroll offset of `item`, if it is of the
  // same item and document.
  void SetCurrentScrollOffset(uint64_t frame_id, const HistoryItem& item);
  // The item that the top-level document is at changed in place: the
  // current entry's takes it, if it is of the same item and document, as
  // UpdateStateForFrame() drops it otherwise.
  void UpdateCurrentItem(const HistoryItem& item);
  // The current entry's frame entry of frame `frame_id`, 0 for the top-level
  // frame, whose document a replacement took the place of, stays one that a
  // navigation within the document of its record made, with that document's
  // `referrer_policy` then, as the replaced document's entry was: Chrome's
  // browser hears of the replacement as a commit at the entry's URL, which a
  // traversal to it loads again.
  void KeepSameDocumentEntry(uint64_t frame_id,
                             PageReferrerPolicy referrer_policy);

  // A child frame, of ID `frame_id`, under the frame of ID `parent_id`, 0 for
  // the top-level frame, committed a new document of `item` and `origin`,
  // that of navigation `record`, 0 for one that the Session did not make:
  // for kStandard a new entry, a copy of the current one with the frame's
  // entry in place of its old one and of its frames', as
  // RendererDidNavigateNewSubframe() clones it, in place of forward ones;
  // for kBackForward the entry at `traversed_index`, if the frame's entry
  // there is still the item of `traversed_item_sequence_number`, which a
  // redirect gives the new document no part of, became the current one, and
  // takes it; and otherwise, and for the frame's first, the current entry
  // takes it, as for an auto subframe navigation, in place of the frame's
  // entry where `url`, the URL that Chrome's commit carries, which for an
  // error page is the one that failed, is another than that entry's, from a
  // document that is not `from_initial_empty_document`, and otherwise as an
  // update of that entry, which the entries that share it show too. Returns
  // the entries that the new document's Navigation API starts with.
  Navigation::EntryArrays DidCommitFrameNavigation(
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
      scoped_refptr<const LocalDocumentState> local_state);
  // DidCommitSameDocumentNavigation() for the document of frame `frame_id`.
  void DidCommitFrameSameDocumentNavigation(
      uint64_t frame_id,
      uint64_t parent_id,
      const HistoryItem& item,
      const url::Origin& origin,
      FrameLoadType type,
      uint64_t record,
      PageReferrerPolicy referrer_policy,
      std::optional<size_t> traversed_index,
      scoped_refptr<const LocalDocumentState> local_state);
  // Frame `frame_id` committed Chrome's error page for its traversal to
  // `entry`, of the entry at `traversed_index`, or else of the entry that
  // holds `entry`'s item, whose request failed: that entry becomes the
  // current one and keeps the frame's entry, whose URL a later traversal asks
  // for again, as Chrome's entry keeps the URL that failed. If a new entry
  // pruned it meanwhile, the current entry's frame entry takes `entry`'s
  // place where it is, as Chrome's controller updates the last committed
  // entry's. Returns the entries of the error page's Navigation API, which
  // has none.
  Navigation::EntryArrays DidFailFrameTraversal(
      uint64_t frame_id,
      const scoped_refptr<FrameNavigationEntry>& entry,
      std::optional<size_t> traversed_index);
  // Where the history is once frame `frame_id`'s error page commits, for what
  // the unload listeners of the document that it takes the place of ask of
  // it, as Chrome's browser has committed the error page by then, in a new
  // RenderFrameHost before the old document unloads: the error page's entry,
  // the one that DidFailFrameTraversal() goes to for a traversal to
  // `traversed` at `traversed_index`, or else the one that a navigation of
  // `type` takes as DidCommitFrameNavigation() adds it, and the number of
  // entries up to the last that the commit leaves, counted among the
  // entries as they are before it. Null where the commit keeps the current
  // entry and the pending one, as a reload, a replacement and a traversal
  // to the current entry, or to an entry that is gone, do. A traversal's is
  // to the item of `traversed_item_sequence_number`.
  std::optional<HistoryCounts> CountsAfterFrameErrorPage(
      uint64_t frame_id,
      FrameLoadType type,
      std::optional<int64_t> traversed_item_sequence_number,
      std::optional<size_t> traversed_index) const;
  // How many of the oldest entries a new entry after the current one drops,
  // as PushEntry() drops the oldest past kMaxEntries.
  size_t OldestDroppedByNewEntry() const;
  // Keeps an ID for the entry that frame `frame_id`'s next commit of
  // DidCommitFrameNavigation() adds, if it adds one, and returns it: an
  // error page's, which what the unload listeners of the document that it
  // takes the place of ask for goes to before it is there.
  uint64_t KeepNewEntryId(uint64_t frame_id);
  // The item of frame `frame_id` that its document is at changed in place:
  // the frame's entry in the current entry takes it, if it is of the same
  // item and document, as Chrome's UpdateStateForFrame() updates the frame
  // entry of the entry that each commit gives every frame (nav_entry_id),
  // and drops it otherwise, as for a frame whose traversal committed while
  // the history was elsewhere.
  void UpdateCurrentFrameItem(uint64_t frame_id, const HistoryItem& item);
  // Makes the entry at `index` the current one, for a traversal that found
  // no frame to navigate.
  void SetCurrentIndex(size_t index);
  // Frame `frame_id` went: its entry, and its frames', leave the current
  // entry, as Chrome's controller removes a removed frame's entry from its
  // last committed one, while other entries keep theirs.
  void RemoveCurrentFrameNode(uint64_t frame_id);
  // The Navigation API keys of the entries that new entries pruned since the
  // last call, those ahead of the current one and the oldest past
  // kMaxEntries, which no entry has any more, by the ID of the frame whose
  // entries they were, 0 for the top-level frame, for the documents that
  // still show them, as RemovedEntriesTracker collects them.
  std::map<uint64_t, std::vector<std::u16string>> TakeRemovedKeys();
  // The records that the entries hold.
  std::set<uint64_t> RecordsHeld() const;

 private:
  // What one frame shows at an entry, and its frames' nodes, as Chrome's
  // NavigationEntryImpl::TreeNode: the root's frame ID is 0, the top-level
  // frame's place.
  struct Node {
    Node();
    Node(const Node&);
    Node& operator=(const Node&);
    ~Node();

    uint64_t frame_id = 0;
    scoped_refptr<FrameNavigationEntry> entry;
    std::vector<Node> children;
  };
  struct Entry {
    Entry();
    Entry(const Entry&);
    Entry& operator=(const Entry&);
    ~Entry();

    Node root;
    uint64_t id = 0;
    // The tab's first entry, which no navigation made.
    bool initial = false;
  };

  // A new entry of `root` alone, with an ID of its own.
  Entry MakeEntry(scoped_refptr<FrameNavigationEntry> root);
  // A copy of the current entry, with an ID of its own.
  Entry CopyCurrentEntry();
  // InsertOrReplaceEntry(): a new entry after the current one, in place of
  // the forward ones, dropping the oldest past kMaxEntries.
  void PushEntry(Entry entry);
  // The node of frame `frame_id` in `node`'s tree, 0 for the root, or null.
  static Node* FindNode(Node& node, uint64_t frame_id);
  static const Node* FindNode(const Node& node, uint64_t frame_id);
  // That node in `entry`, or a new one under the node of `parent_id`, or
  // null where the parent has none.
  static Node* FindOrAddNode(Entry& entry,
                             uint64_t frame_id,
                             uint64_t parent_id);
  // The entry of `frame_id` at `index`, or null.
  const FrameNavigationEntry* EntryOfFrame(size_t index,
                                           uint64_t frame_id) const;
  // The entry at `traversed_index` if frame `frame_id`'s entry there is the
  // item of `item_sequence_number`, or else the nearest entry whose frame
  // entry is that item, or null.
  std::optional<size_t> FindTraversedEntry(
      uint64_t frame_id,
      int64_t item_sequence_number,
      std::optional<size_t> traversed_index) const;
  // Makes the entry that FindTraversedEntry() finds the current one. Returns
  // whether one was.
  bool MoveToTraversedEntry(uint64_t frame_id,
                            int64_t item_sequence_number,
                            std::optional<size_t> traversed_index);
  // The entries of frame `frame_id` of `origin` right before and after
  // `index`, earliest first, skipping those of the same item as the one next
  // to them, as GetNavigationApiHistoryEntryVectors() gives them.
  void FillApiEntries(size_t index,
                      uint64_t frame_id,
                      const url::Origin& origin,
                      Navigation::EntryArrays& arrays) const;

  std::vector<Entry> entries_;
  size_t current_ = 0;
  std::optional<size_t> pending_index_;
  uint64_t last_entry_id_ = 0;
  // The frame that KeepNewEntryId() kept an ID for, and that ID.
  uint64_t kept_entry_frame_id_ = 0;
  uint64_t kept_entry_id_ = 0;
  std::map<uint64_t, std::vector<std::u16string>> removed_keys_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_SESSION_HISTORY_H_
