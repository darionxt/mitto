// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc. All
// Rights Reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// One window of a Page, as Chrome keeps each tab and each window that a tab's
// pages open in a WebContents of its own, whose renderer holds a Page: the
// Page's own window, which the Page opens with, or one that a page of the Page
// opened, a popup. Each has its top-level frame, which loads its documents,
// and its session history, and belongs to a browsing context group, which the
// pages that open each other share, as Blink's Page links its related pages.
//
// Upstream: third_party/blink/renderer/core/page/page.cc

#ifndef MITTO_PAGE_PAGE_WINDOW_H_
#define MITTO_PAGE_PAGE_WINDOW_H_

#include <stdint.h>

#include <memory>

namespace mitto {

class PageFrame;
class ScriptRunner;
class SessionHistory;

class PageWindow final {
 public:
  // A window of `group` whose top-level frame is the Page's frame `frame_id`:
  // the Page's own, or one that a script opened, as Blink's Page says it was
  // OpenedByDOM().
  PageWindow(ScriptRunner& runner,
             uint64_t frame_id,
             uint64_t group,
             bool opened_by_dom);

  PageWindow(const PageWindow&) = delete;
  PageWindow& operator=(const PageWindow&) = delete;

  ~PageWindow();

  // What names the window to the Session: kOwnWindow for the Page's own, and
  // otherwise the ID of its initial about:blank, which message 340 names.
  uint64_t id() const { return id_; }
  void set_id(uint64_t id) { id_ = id; }

  PageFrame& frame() const { return *frame_; }
  SessionHistory& history() const { return *history_; }
  uint64_t group() const { return group_; }
  // A window whose document's Cross-Origin-Opener-Policy took it into a
  // browsing context group of its own, as Chrome's browser gives its page a
  // new BrowsingInstance, and Blink a Page that no other opened.
  void SetGroup(uint64_t group) { group_ = group; }
  bool opened_by_dom() const { return opened_by_dom_; }

  // Page::IsClosing(): whether close() has asked for the window to close,
  // from when it did, which no name finds any more.
  bool closing() const { return closing_; }
  void SetClosing() { closing_ = true; }

 private:
  uint64_t id_ = 0;
  uint64_t group_;
  const bool opened_by_dom_;
  bool closing_ = false;
  // The window's session history, which outlives its documents.
  std::unique_ptr<SessionHistory> history_;
  std::unique_ptr<PageFrame> frame_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_PAGE_WINDOW_H_
