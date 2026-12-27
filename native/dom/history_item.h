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
//
// What an entry of the session history holds for one frame, as Blink's
// HistoryItem and the PageState that the browser keeps of it: its URL, the
// sequence numbers that tell its document and the entry itself apart, the
// state that history.pushState() and replaceState() give it, the Navigation
// API's key, ID and state, and how its scroll position comes back. A window
// holds the one of its document's current entry, and the Page's session
// history a copy of each.
//
// Upstream: third_party/blink/renderer/core/loader/history_item.h

#ifndef MITTO_DOM_HISTORY_ITEM_H_
#define MITTO_DOM_HISTORY_ITEM_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>

#include "base/memory/ref_counted_memory.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/serialized_script_value.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "url/gurl.h"

namespace mitto {

// Blink's HistoryNavigationType: what kind of commit made an entry.
enum class HistoryNavigationType : uint8_t {
  kDifferentDocument,
  kFragment,
  kHistoryApi,
};

// mojom::ScrollRestorationType.
enum class ScrollRestorationType : uint8_t {
  kAuto,
  kManual,
};

struct HistoryItem {
  // Where the document's viewport is, or was as the document left the entry.
  struct ViewState {
    ViewState();
    explicit ViewState(const gfx::Vector2dF& scroll_offset);
    ViewState(const ViewState&);
    ViewState& operator=(const ViewState&);
    ~ViewState();

    // In layout's pixels.
    gfx::Vector2dF scroll_offset;
    // ScrollAnchorData: a selector of what showed there first as the document
    // went, and how far that was from the start of the viewport. The next
    // document goes there rather than to the offset, if it has such an element.
    // The selector is empty for none, which a scroll leaves.
    std::u16string anchor_selector;
    gfx::Vector2dF anchor_offset;
  };

  HistoryItem();
  HistoryItem(const HistoryItem&);
  HistoryItem& operator=(const HistoryItem&);
  HistoryItem(HistoryItem&&);
  HistoryItem& operator=(HistoryItem&&);
  ~HistoryItem();

  // A new number for an entry or a document, larger than each before it, as
  // Blink's HistoryItem::GenerateSequenceNumber() gives one.
  static int64_t GenerateSequenceNumber();
  // A new random key or ID of the Navigation API, as Blink's
  // CreateCanonicalUuidString() makes one.
  static std::u16string NewNavigationApiKey();
  // A new item at `url`, with new sequence numbers and a new key and ID.
  static HistoryItem Create(const GURL& url);
  // DocumentLoader::SetHistoryItemStateForCommit() for a commit of `type`
  // that is not a traversal: a new item at `url` that takes from `old_item`,
  // if any, what Blink carries over: the key for a replace or a reload within
  // the origin, the ID for a reload, the Navigation API's state for a
  // fragment or a reload, and, within the document or for a replace or a
  // reload of its URL but the fragment, the document's sequence number,
  // scrollRestoration and view state, and for a replace that keeps the URL,
  // or replaceState(), the entry's own sequence number and state too.
  static HistoryItem ForCommit(const HistoryItem* old_item,
                               const GURL& url,
                               FrameLoadType type,
                               HistoryNavigationType navigation_type);

  GURL url;
  int64_t item_sequence_number = 0;
  int64_t document_sequence_number = 0;
  // What pushState() or replaceState() gave, none otherwise. A pointer, so
  // that history.state gives the same object while the entry keeps it, as
  // Blink compares SerializedScriptValue pointers.
  scoped_refptr<const SharedSerializedScriptValue> state;
  std::u16string navigation_api_key;
  std::u16string navigation_api_id;
  scoped_refptr<const SharedSerializedScriptValue> navigation_api_state;
  ScrollRestorationType scroll_restoration = ScrollRestorationType::kAuto;
  // None until something saves it.
  std::optional<ViewState> view_state;
  // Whether another document's Navigation API entries leave out its URL, as
  // Chrome's FrameNavigationEntry::protect_url_in_navigation_api() does for an
  // entry made under a referrer policy of no-referrer or origin.
  bool protect_url_in_navigation_api = false;
  // The form's POST that its document's loader holds as the entry commits,
  // which a reload of the entry sends again: its body and its Content-Type,
  // as Blink's form_data_ and form_content_type_. None for a GET. Entries
  // share the body, as Blink's share their EncodedFormData, so a fragment's
  // entries after a POST keep one copy of it.
  scoped_refptr<const base::RefCountedString> form_data;
  std::string form_content_type;
};

}  // namespace mitto

#endif  // MITTO_DOM_HISTORY_ITEM_H_
