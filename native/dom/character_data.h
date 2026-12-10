// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All
// rights reserved.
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
// The DOM's CharacterData: a node that holds text, the common part of Text,
// Comment and the other nodes whose value is their data.
//
// Upstream: third_party/blink/renderer/core/dom/character_data.h
// Upstream: third_party/blink/renderer/core/dom/character_data.cc

#ifndef MITTO_DOM_CHARACTER_DATA_H_
#define MITTO_DOM_CHARACTER_DATA_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "base/functional/function_ref.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/dom/node.h"

namespace mitto {

class WritableStream;

class CharacterData : public Node {
 public:
  ~CharacterData() override;

  // The members of the interface.
  const std::u16string& Data() const { return data_; }
  void SetData(const std::u16string& data);
  uint32_t Length() const { return static_cast<uint32_t>(data_.size()); }
  std::u16string SubstringData(uint32_t offset,
                               uint32_t count,
                               bindings::ExceptionState& exception_state) const;
  void AppendData(const std::u16string& data);
  // Blink's ParserAppendData(): the parser's append, which the parent hears
  // of as the parser's, so that a script element keeps its [[ScriptText]].
  void ParserAppendData(const std::u16string& data);
  void InsertData(uint32_t offset,
                  const std::u16string& data,
                  bindings::ExceptionState& exception_state);
  void DeleteData(uint32_t offset,
                  uint32_t count,
                  bindings::ExceptionState& exception_state);
  void ReplaceData(uint32_t offset,
                   uint32_t count,
                   const std::u16string& data,
                   bindings::ExceptionState& exception_state);
  // The positional HTML-setting methods, around it (fragment_parser.h).
  void BeforeHTML(const std::u16string& html,
                  const bindings::SetHTMLOptions& options,
                  bindings::ExceptionState& exception_state);
  void BeforeHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  void AfterHTML(const std::u16string& html,
                 const bindings::SetHTMLOptions& options,
                 bindings::ExceptionState& exception_state);
  void AfterHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  void ReplaceWithHTML(const std::u16string& html,
                       const bindings::SetHTMLOptions& options,
                       bindings::ExceptionState& exception_state);
  void ReplaceWithHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  // The stream methods, around it (html_stream.h).
  WritableStream* StreamBeforeHTML(const bindings::SetHTMLOptions& options,
                                   bindings::ExceptionState& exception_state);
  WritableStream* StreamBeforeHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamAfterHTML(const bindings::SetHTMLOptions& options,
                                  bindings::ExceptionState& exception_state);
  WritableStream* StreamAfterHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamReplaceWithHTML(
      const bindings::SetHTMLOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamReplaceWithHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);

  // Node's.
  std::optional<std::u16string> NodeValue() const override;
  void SetNodeValue(const std::optional<std::u16string>& value,
                    bindings::ExceptionState& exception_state) override;

  // Sets the data, which the observers hear of, without moving the live ranges
  // in it, for splitText() and normalize(), which move them themselves, as
  // Blink's SetDataWithoutUpdate() and DidModifyData() do.
  void SetDataWithoutUpdate(const std::u16string& data);

 protected:
  CharacterData(Document& document, const std::u16string& data);
  // Cuts the data of a node with no parent to its first `length` code units,
  // in place, without moving the live ranges in it, as splitText() does: the
  // observers hear of it, but the document's tree version does not count it,
  // since Blink's DidModifyData() counts a change only through the parent's
  // ChildrenChanged(), so an XPath result's iterator stays valid.
  void TruncateParentlessDataWithoutUpdate(uint32_t length);
  // Called once a change through the DOM has replaced data, also with the same
  // data, as Blink's SetDataAndUpdate() tells a processing instruction, but
  // not for SetDataWithoutUpdate().
  virtual void DidChangeData() {}

 private:
  // The DOM standard's "replace data", with `count` already cut to what the
  // data holds after `offset`: the observers hear of it and the live ranges in
  // the node move. `by_parser` says whether the parent hears of it as the
  // parser's, as Blink's kUpdateFromParser does.
  void ReplaceDataInternal(uint32_t offset,
                           uint32_t count,
                           const std::u16string& data,
                           bool by_parser = false);
  // Makes `change` to the data, and queues a record of it for the observers
  // that it concerns.
  void ModifyData(base::FunctionRef<void(std::u16string& data)> change);

  std::u16string data_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CHARACTER_DATA_H_
