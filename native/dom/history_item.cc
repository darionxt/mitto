// Copyright (C) 2006, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2012 Research In Motion Limited. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/history_item.h"

#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "url/origin.h"

namespace mitto {

HistoryItem::ViewState::ViewState() = default;
HistoryItem::ViewState::ViewState(const gfx::Vector2dF& scroll_offset)
    : scroll_offset(scroll_offset) {}
HistoryItem::ViewState::ViewState(const ViewState&) = default;
HistoryItem::ViewState& HistoryItem::ViewState::operator=(const ViewState&) =
    default;
HistoryItem::ViewState::~ViewState() = default;

HistoryItem::HistoryItem() = default;
HistoryItem::HistoryItem(const HistoryItem&) = default;
HistoryItem& HistoryItem::operator=(const HistoryItem&) = default;
HistoryItem::HistoryItem(HistoryItem&&) = default;
HistoryItem& HistoryItem::operator=(HistoryItem&&) = default;
HistoryItem::~HistoryItem() = default;

// static
int64_t HistoryItem::GenerateSequenceNumber() {
  // Blink starts from the time, so that numbers of other sessions seldom
  // meet these.
  static int64_t next = base::Time::Now().InMillisecondsSinceUnixEpoch() * 1000;
  return ++next;
}

// static
std::u16string HistoryItem::NewNavigationApiKey() {
  return base::UTF8ToUTF16(base::Uuid::GenerateRandomV4().AsLowercaseString());
}

// static
HistoryItem HistoryItem::Create(const GURL& url) {
  HistoryItem item;
  item.url = url;
  item.item_sequence_number = GenerateSequenceNumber();
  item.document_sequence_number = GenerateSequenceNumber();
  item.navigation_api_key = NewNavigationApiKey();
  item.navigation_api_id = NewNavigationApiKey();
  return item;
}

// static
HistoryItem HistoryItem::ForCommit(const HistoryItem* old_item,
                                   const GURL& url,
                                   FrameLoadType type,
                                   HistoryNavigationType navigation_type) {
  HistoryItem item = Create(url);
  if (!old_item) {
    return item;
  }
  // LoadTypeToCommitType(): a replace and a reload make no new entry.
  const bool inert = type == FrameLoadType::kReplaceCurrentItem ||
                     type == FrameLoadType::kReload;
  const bool reload = type == FrameLoadType::kReload;
  // Nothing of the old entry's goes to another origin, as a reload that a
  // redirect takes there commits in another of Chrome's renderers.
  const bool same_origin = url::Origin::Create(old_item->url)
                               .IsSameOriginWith(url::Origin::Create(url));
  // The key stands for a slot of the list, which a replace within the origin
  // keeps.
  if (inert && same_origin) {
    item.navigation_api_key = old_item->navigation_api_key;
  }
  // The ID stands for the entry, which a reload keeps.
  if (reload && same_origin) {
    item.navigation_api_id = old_item->navigation_api_id;
  }
  // The Navigation API's state goes on to a fragment's entry and a reload.
  if (navigation_type == HistoryNavigationType::kFragment ||
      (reload && same_origin)) {
    item.navigation_api_state = old_item->navigation_api_state;
  }
  // A new document's entry takes nothing more, unless it reloads or replaces
  // the same URL but for the fragment.
  if (navigation_type == HistoryNavigationType::kDifferentDocument &&
      (!inert || old_item->url.GetWithoutRef() != url.GetWithoutRef())) {
    return item;
  }
  item.document_sequence_number = old_item->document_sequence_number;
  // CopyViewStateFrom().
  item.view_state = old_item->view_state;
  item.scroll_restoration = old_item->scroll_restoration;
  // The same entry, for a replace of the same URL or by replaceState().
  if (inert && (navigation_type == HistoryNavigationType::kHistoryApi ||
                old_item->url == url)) {
    item.state = old_item->state;
    item.item_sequence_number = old_item->item_sequence_number;
  }
  return item;
}

}  // namespace mitto
