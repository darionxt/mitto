// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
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
//
// The DOM's Text node.
//
// Upstream: third_party/blink/renderer/core/dom/text.h
// Upstream: third_party/blink/renderer/core/dom/text.cc

#ifndef MITTO_DOM_TEXT_H_
#define MITTO_DOM_TEXT_H_

#include <stdint.h>

#include <string>

#include "mitto/dom/character_data.h"

namespace mitto {

// Not final: CDATASection is a Text, as in Blink.
class Text : public CharacterData {
 public:
  // new Text(data), in the current Window's document.
  static Text* Create(const std::u16string& data);
  static Text* Create(Document& document, const std::u16string& data);
  // One that an editing command makes to put characters into, which has a
  // layout object whatever its data is.
  static Text* CreateEditingText(Document& document,
                                 const std::u16string& data);

  Text(Document& document, const std::u16string& data);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  bool IsEditingText() const { return is_editing_text_; }

  // The members of the interface.
  Text* SplitText(uint32_t offset, bindings::ExceptionState& exception_state);
  std::u16string WholeText() const;

  // Node's.
  uint16_t GetNodeType() const override;
  std::u16string NodeName() const override;
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;

  // PaintTiming::DidInsertContent(), as it came into its document with some
  // data or got some there, or 0.
  uint32_t FrameOfFirstPaint() const { return frame_of_first_paint_; }
  // It had none.
  void DidGetData();

 protected:
  Node* CloneWithoutChildren(Document& document) const override;
  // Blink's CloneWithData(): a node of this one's kind with `data`, which
  // splitText() and cloning make, so that a CDATA section's are CDATA
  // sections.
  virtual Text* CloneWithData(Document& document,
                              const std::u16string& data) const;

 private:
  bool is_editing_text_ = false;
  uint32_t frame_of_first_paint_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_H_
