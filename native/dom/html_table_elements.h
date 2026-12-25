// Copyright (C) 1997 Martin Jones (mjones@kde.org)
//           (C) 1997 Torben Weis (weis@kde.org)
//           (C) 1998 Waldo Bastian (bastian@kde.org)
//           (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2008, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights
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
// Copyright (C) 2008, 2011, 2012, 2014 Apple Inc. All rights reserved.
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
// The elements of a table that have members of their own: the table, its
// sections, rows and cells, and its columns. Each finds its parts among its
// children, as Blink's do, and keeps one live collection of each kind.
//
// Upstream: third_party/blink/renderer/core/html/html_table_element.h
// Upstream: third_party/blink/renderer/core/html/html_table_element.cc
// Upstream: third_party/blink/renderer/core/html/html_table_section_element.cc
// Upstream: third_party/blink/renderer/core/html/html_table_row_element.cc
// Upstream: third_party/blink/renderer/core/html/html_table_cell_element.cc
// Upstream: third_party/blink/renderer/core/html/html_table_col_element.cc
// Upstream: third_party/blink/renderer/core/html/html_table_rows_collection.cc

#ifndef MITTO_DOM_HTML_TABLE_ELEMENTS_H_
#define MITTO_DOM_HTML_TABLE_ELEMENTS_H_

#include <stdint.h>

#include <string>

#include "mitto/dom/html_element.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class HTMLCollection;
class HTMLTableCaptionElement;
class HTMLTableRowElement;
class HTMLTableSectionElement;

class HTMLTableElement final : public HTMLElement {
 public:
  static HTMLTableElement* Create(Document& document);

  explicit HTMLTableElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. The caption is the first caption child,
  // the head and foot the first thead and tfoot children.
  HTMLTableCaptionElement* Caption() const;
  void SetCaption(HTMLTableCaptionElement* caption,
                  bindings::ExceptionState& exception_state);
  HTMLTableCaptionElement* CreateCaption();
  void DeleteCaption();
  HTMLTableSectionElement* THead() const;
  void SetTHead(HTMLTableSectionElement* head,
                bindings::ExceptionState& exception_state);
  HTMLTableSectionElement* CreateTHead();
  void DeleteTHead();
  HTMLTableSectionElement* TFoot() const;
  void SetTFoot(HTMLTableSectionElement* foot,
                bindings::ExceptionState& exception_state);
  HTMLTableSectionElement* CreateTFoot();
  void DeleteTFoot();
  HTMLCollection* TBodies();
  HTMLTableSectionElement* CreateTBody();
  // The rows of the thead children first, then those of the table and of
  // its tbody children, then those of its tfoot children, as Blink's
  // HTMLTableRowsCollection orders them.
  HTMLCollection* Rows();
  HTMLTableRowElement* InsertRow(int32_t index,
                                 bindings::ExceptionState& exception_state);
  void DeleteRow(int32_t index, bindings::ExceptionState& exception_state);

 private:
  HTMLTableSectionElement* FirstSection(std::u16string_view name) const;
  HTMLTableSectionElement* LastBody() const;

  cppgc::Member<HTMLCollection> rows_;
  cppgc::Member<HTMLCollection> t_bodies_;
};

// The element of each of tbody, tfoot, thead.
class HTMLTableSectionElement final : public HTMLElement {
 public:
  static HTMLTableSectionElement* Create(Document& document,
                                         const std::u16string& local_name);

  HTMLTableSectionElement(Document& document, const std::u16string& local_name);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: the rows are its tr children.
  HTMLCollection* Rows();
  HTMLElement* InsertRow(int32_t index,
                         bindings::ExceptionState& exception_state);
  void DeleteRow(int32_t index, bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<HTMLCollection> rows_;
};

class HTMLTableRowElement final : public HTMLElement {
 public:
  static HTMLTableRowElement* Create(Document& document);

  explicit HTMLTableRowElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. The indices are -1 for a row outside a
  // table or section; the cells are its td and th children.
  int32_t RowIndex() const;
  int32_t SectionRowIndex() const;
  HTMLCollection* Cells();
  HTMLElement* InsertCell(int32_t index,
                          bindings::ExceptionState& exception_state);
  void DeleteCell(int32_t index, bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<HTMLCollection> cells_;
};

// The element of each of td, th.
class HTMLTableCellElement final : public HTMLElement {
 public:
  static HTMLTableCellElement* Create(Document& document,
                                      const std::u16string& local_name);

  HTMLTableCellElement(Document& document, const std::u16string& local_name);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface: the spans are their attributes clamped to
  // Blink's limits, 1 to 1000 columns and 0 to 65534 rows, or else 1; the
  // index is among the cells of its row, or -1 outside a row.
  uint32_t ColSpan() const;
  void SetColSpan(uint32_t value);
  uint32_t RowSpan() const;
  void SetRowSpan(uint32_t value);
  int32_t CellIndex() const;

  // Element's: tells the box of the element of other spans.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
};

// The element of each of col, colgroup.
class HTMLTableColElement final : public HTMLElement {
 public:
  static HTMLTableColElement* Create(Document& document,
                                     const std::u16string& local_name);

  HTMLTableColElement(Document& document, const std::u16string& local_name);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface: the span attribute clamped to 1 to 1000, or
  // else 1.
  uint32_t Span() const;
  void SetSpan(uint32_t value);

  // Element's: tells the box of the element of another span.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_TABLE_ELEMENTS_H_
