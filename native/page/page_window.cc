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

#include "mitto/page/page_window.h"

#include "mitto/page/page_frame.h"
#include "mitto/page/session_history.h"

namespace mitto {

PageWindow::PageWindow(ScriptRunner& runner,
                       uint64_t frame_id,
                       uint64_t group,
                       bool opened_by_dom)
    : group_(group),
      opened_by_dom_(opened_by_dom),
      history_(std::make_unique<SessionHistory>()),
      frame_(std::make_unique<PageFrame>(runner, frame_id)) {
  frame_->SetPageWindow(this);
}

PageWindow::~PageWindow() = default;

}  // namespace mitto
