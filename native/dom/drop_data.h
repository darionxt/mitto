// Copyright 2013 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a drag takes along on its way from the page that it began in to the one
// under the mouse, as Chrome's browser process keeps it and Windows hands it
// back: no more than the kinds of data that both know. A file that a script
// adds is not among them, nor that of an image.
//
// Upstream: content/public/common/drop_data.h
// Upstream: content/browser/renderer_host/data_transfer_util.cc
// Upstream: content/browser/web_contents/web_contents_view_aura.cc
// Upstream: ui/base/dragdrop/os_exchange_data_provider_win.cc

#ifndef MITTO_DOM_DROP_DATA_H_
#define MITTO_DOM_DROP_DATA_H_

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "url/gurl.h"

namespace mitto {

class DataObject;

struct DropData {
  DropData();
  // DragDataToDropData() of what a page has put into `data`, and
  // PrepareDragData() with PrepareDropData() then.
  explicit DropData(DataObject& data);
  DropData(const DropData&);
  DropData(DropData&&);
  DropData& operator=(const DropData&);
  DropData& operator=(DropData&&);
  ~DropData();

  // DropDataToDragData(): the store that the page under the mouse sees, in its
  // order.
  DataObject* ToDataObject() const;

  std::optional<std::u16string> text;
  std::vector<GURL> urls;
  std::optional<std::u16string> html;
  // The other types, which Chrome keeps in no order.
  std::vector<std::pair<std::u16string, std::u16string>> custom_data;
};

}  // namespace mitto

#endif  // MITTO_DOM_DROP_DATA_H_
