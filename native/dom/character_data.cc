// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All
// rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009 Apple Inc. All rights
// reserved.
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

#include "mitto/dom/character_data.h"

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/function_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/attached_traversals.h"
#include "mitto/dom/document.h"
#include "mitto/dom/fragment_parser.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_stream.h"
#include "mitto/dom/mutation_observer.h"
#include "mitto/dom/mutation_record.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/text.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// Blink's message for an offset past the data, and ValidateOffsetCount(),
// which cuts the count to what the data holds after the offset.
bool ValidateOffsetCount(uint32_t offset,
                         uint32_t count,
                         uint32_t length,
                         uint32_t& real_count,
                         bindings::ExceptionState& exception_state) {
  if (offset > length) {
    exception_state.ThrowDOMException(
        "IndexSizeError",
        base::StrCat({"The offset ", base::NumberToString(offset),
                      " is greater than the node's length (",
                      base::NumberToString(length), ")."}));
    return false;
  }
  real_count = count > length - offset ? length - offset : count;
  return true;
}

}  // namespace

CharacterData::CharacterData(Document& document, const std::u16string& data)
    : Node(&document), data_(data) {}

CharacterData::~CharacterData() = default;

std::u16string CharacterData::SubstringData(
    uint32_t offset,
    uint32_t count,
    bindings::ExceptionState& exception_state) const {
  uint32_t real_count;
  if (!ValidateOffsetCount(offset, count, Length(), real_count,
                           exception_state)) {
    return std::u16string();
  }
  return data_.substr(offset, real_count);
}

void CharacterData::InsertData(uint32_t offset,
                               const std::u16string& data,
                               bindings::ExceptionState& exception_state) {
  uint32_t real_count;
  if (!ValidateOffsetCount(offset, 0, Length(), real_count, exception_state)) {
    return;
  }
  ReplaceDataInternal(offset, 0, data);
}

void CharacterData::DeleteData(uint32_t offset,
                               uint32_t count,
                               bindings::ExceptionState& exception_state) {
  uint32_t real_count;
  if (!ValidateOffsetCount(offset, count, Length(), real_count,
                           exception_state)) {
    return;
  }
  ReplaceDataInternal(offset, real_count, std::u16string());
}

void CharacterData::ReplaceData(uint32_t offset,
                                uint32_t count,
                                const std::u16string& data,
                                bindings::ExceptionState& exception_state) {
  uint32_t real_count;
  if (!ValidateOffsetCount(offset, count, Length(), real_count,
                           exception_state)) {
    return;
  }
  ReplaceDataInternal(offset, real_count, data);
}

void CharacterData::BeforeHTML(const std::u16string& html,
                               const bindings::SetHTMLOptions& options,
                               bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kBefore, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void CharacterData::BeforeHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Node", "beforeHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kBefore, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

void CharacterData::AfterHTML(const std::u16string& html,
                              const bindings::SetHTMLOptions& options,
                              bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kAfter, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void CharacterData::AfterHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Node", "afterHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kAfter, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

void CharacterData::ReplaceWithHTML(const std::u16string& html,
                                    const bindings::SetHTMLOptions& options,
                                    bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kReplaceWith, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void CharacterData::ReplaceWithHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Node", "replaceWithHTMLUnsafe", /*is_xml_document=*/false,
      compliant_html, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kReplaceWith, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

WritableStream* CharacterData::StreamBeforeHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kBefore,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* CharacterData::StreamBeforeHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kBefore,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* CharacterData::StreamAfterHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kAfter,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* CharacterData::StreamAfterHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kAfter,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* CharacterData::StreamReplaceWithHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kReplaceWith,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* CharacterData::StreamReplaceWithHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kReplaceWith,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

void CharacterData::SetNodeValue(const std::optional<std::u16string>& value,
                                 bindings::ExceptionState& exception_state) {
  SetData(value.value_or(std::u16string()));
}

void CharacterData::SetData(const std::u16string& data) {
  ReplaceDataInternal(0, Length(), data);
}

void CharacterData::AppendData(const std::u16string& data) {
  ReplaceDataInternal(Length(), 0, data);
}

void CharacterData::ParserAppendData(const std::u16string& data) {
  ReplaceDataInternal(Length(), 0, data, /*by_parser=*/true);
}

void CharacterData::SetDataWithoutUpdate(const std::u16string& data) {
  // Counted as Blink's DidModifyData() counts it through the parent, and its
  // SetDataFromAttributeChange() counts a processing instruction's.
  GetDocument().IncDOMTreeVersion();
  ModifyData([&data](std::u16string& current) { current = data; });
}

void CharacterData::TruncateParentlessDataWithoutUpdate(uint32_t length) {
  CHECK(!ParentNode());
  CHECK_LE(length, Length());
  ModifyData([length](std::u16string& current) { current.resize(length); });
}

void CharacterData::ReplaceDataInternal(uint32_t offset,
                                        uint32_t count,
                                        const std::u16string& data,
                                        bool by_parser) {
  // Blink's SetDataAndUpdate() counts each change.
  GetDocument().IncDOMTreeVersion();
  const bool had_data = !data_.empty();
  ModifyData([offset, count, &data](std::u16string& current) {
    current.replace(offset, count, data);
  });
  if (!had_data && !data_.empty() && IsTextNode()) {
    static_cast<Text*>(this)->DidGetData();
  }
  DidChangeData();
  if (AttachedTraversals* const traversals =
          GetDocument().ExistingTraversals()) {
    traversals->DidReplaceText(*this, offset, count,
                               static_cast<uint32_t>(data.size()));
  }
  // Document::NotifyUpdateCharacterData(), which the parser's changes skip.
  if (FrameSelection* const selection = GetDocument().ExistingFrameSelection();
      selection && !by_parser) {
    selection->DidUpdateCharacterData(*this, offset, count,
                                      static_cast<uint32_t>(data.size()));
  }
  // CharacterData::DidModifyData(): the parent hears of it, as a style
  // element reads its text again.
  if (Node* const parent = ParentNode()) {
    parent->ChildrenChanged(ChildrenChangeType::kTextChanged, *this, by_parser);
  }
}

void CharacterData::ModifyData(
    base::FunctionRef<void(std::u16string& data)> change) {
  // Its box takes the text again.
  if (IsTextNode()) {
    BoxState().text_changed = true;
  }
  // Blink's CharacterData::DidModifyData(): a record for the observers that
  // the change concerns, which no script can change meanwhile. The old data is
  // kept only for them, since copying it for each append would make the
  // parser's growing text quadratic, where Blink's strings share their
  // characters.
  MutationObserverInterestGroup* const recipients =
      MutationObserverInterestGroup::CreateForCharacterDataMutation(*this);
  if (!recipients) {
    change(data_);
    style_invalidation::DidChangeText(*this);
    return;
  }
  const cppgc::Persistent<MutationObserverInterestGroup> held(recipients);
  const std::u16string old_data = data_;
  change(data_);
  style_invalidation::DidChangeText(*this);
  recipients->EnqueueMutationRecord(
      MutationRecord::CreateCharacterData(this, old_data));
}

std::optional<std::u16string> CharacterData::NodeValue() const {
  return data_;
}

}  // namespace mitto
