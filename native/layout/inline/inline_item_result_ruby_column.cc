// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_item_result_ruby_column.h"

namespace mitto {

InlineItemResultRubyColumn::InlineItemResultRubyColumn() = default;
InlineItemResultRubyColumn::~InlineItemResultRubyColumn() = default;

void InlineItemResultRubyColumn::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(base_line);
  visitor->Trace(annotation_line_list);
  visitor->Trace(start_ruby_break_token);
  visitor->Trace(end_ruby_break_token);
}

}  // namespace mitto
