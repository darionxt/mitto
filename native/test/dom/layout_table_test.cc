// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Tables of HTML: the order of their sections, their collapsed borders, the
// spans of their cells, and that a change of any part takes the borders and
// the columns that the table's box keeps with it. Blink's cases of the first
// two, and ours.
//
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_test.cc

#include "mitto/layout/table/layout_table.h"

#include <stddef.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/table/layout_table_cell.h"
#include "mitto/layout/table/table_borders.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"
#include "mitto/layout/table/table_layout_utils.h"
#include "mitto/layout/table/table_node.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

std::string IdOf(const LayoutInputNode& node) {
  const Element* const element = node.GetLayoutBox()->GetElement();
  const std::u16string* const id =
      element ? element->FindAttribute(u"id") : nullptr;
  return id ? base::UTF16ToUTF8(*id) : "*";
}

std::string ToText(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

// Block start, inline end, block end and inline start.
std::string ToText(const BoxStrut& strut) {
  return base::StrCat({ToText(strut.block_start), " ", ToText(strut.inline_end),
                       " ", ToText(strut.block_end), " ",
                       ToText(strut.inline_start)});
}

// A document whose elements have boxes.
class TableDocument {
 public:
  explicit TableDocument(std::u16string_view markup)
      : document_(markup),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {
    tree_->Update();
  }

  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  LayoutTable& Table(std::u16string_view id) const {
    return *To<LayoutTable>(ById(id).GetLayoutObject());
  }
  const LayoutTableCell& Cell(std::u16string_view id) const {
    return *To<LayoutTableCell>(ById(id).GetLayoutObject());
  }

  void Update() const { tree_->Update(); }
  // Gives each element a new box, which keeps nothing from the old one.
  void RenewBoxes() const {
    tree_->Update();
    document_->DocumentElement()->SetNeedsNewBoxes();
    tree_->Update();
  }
  void LayOut() const {
    tree_->Update();
    tree_->Layout(document_.Engine().InitialContainingBlockSize());
  }

  void SetAttribute(std::u16string_view id,
                    std::u16string_view name,
                    std::u16string_view value) const {
    ById(id).SetAttributeWithoutValidation(name, std::u16string(value));
  }
  void Remove(std::u16string_view id) const {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    ById(id).Remove(exception_state);
  }
  // Puts `id` at the end of `parent`.
  void Move(std::u16string_view id, std::u16string_view parent) const {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    ById(parent).AppendChild(&ById(id), exception_state);
  }

  // The borders that the table has around it where they collapse.
  BoxStrut Borders(std::u16string_view id) const {
    return TableNode(&Table(id)).GetTableBordersStrut();
  }

  // The ids of the sections that have rows, in the order of layout.
  std::string Sections(std::u16string_view id) const {
    const BlockNode table(&Table(id));
    const TableGroupedChildren grouped_children(table);
    std::vector<std::string> sections;
    for (const BlockNode section : grouped_children) {
      if (!section.IsEmptyTableSection()) {
        sections.push_back(IdOf(section));
      }
    }
    std::vector<std::string> backwards;
    const auto begin = grouped_children.begin();
    for (auto section = grouped_children.end(); section != begin;) {
      --section;
      if (!(*section).IsEmptyTableSection()) {
        backwards.push_back(IdOf(*section));
      }
    }
    std::reverse(backwards.begin(), backwards.end());
    EXPECT_EQ(sections, backwards);
    return base::JoinString(sections, " ");
  }

  // The table's borders, those of each cell with the row and the column that
  // the cell starts in, and what each column asks for.
  std::string Grid(std::u16string_view id) const {
    const TableNode table(&Table(id));
    const TableGroupedChildren grouped_children(table);
    const WritingDirectionMode writing_direction =
        table.Style().GetWritingDirection();
    const TableBorders& borders = *table.GetTableBorders();
    std::string grid = base::StrCat({"table ", ToText(borders.TableBorder())});

    size_t section_index = 0;
    size_t row_index = 0;
    for (const BlockNode section : grouped_children) {
      ColspanCellTabulator tabulator;
      for (BlockNode row = To<BlockNode>(section.FirstChild()); row;
           row = To<BlockNode>(row.NextSibling())) {
        tabulator.StartRow();
        for (BlockNode cell = To<BlockNode>(row.FirstChild()); cell;
             cell = To<BlockNode>(cell.NextSibling())) {
          tabulator.FindNextFreeColumn();
          grid += base::StrCat(
              {"; ", IdOf(cell), "@", base::NumberToString(row_index), ",",
               base::NumberToString(tabulator.CurrentColumn()), " ",
               ToText(borders.CellBorder(cell, row_index,
                                         tabulator.CurrentColumn(),
                                         section_index, writing_direction))});
          tabulator.ProcessCell(cell);
        }
        tabulator.EndRow();
        ++row_index;
      }
      ++section_index;
    }

    const scoped_refptr<const TableTypes::Columns> columns =
        table.GetColumnConstraints(grouped_children);
    for (const TableTypes::Column& column : columns->data) {
      grid += base::StrCat({"; ", ToText(*column.min_inline_size), "-",
                            ToText(*column.max_inline_size),
                            column.is_constrained ? "!" : "",
                            column.is_mergeable ? "~" : ""});
      if (column.percent) {
        grid += base::StrCat({" ", base::NumberToString(*column.percent), "%"});
      }
    }
    return grid;
  }

 private:
  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

TEST(LayoutTableTest, CollapsedBorders) {
  const TableDocument document(
      u"<style>table { border-collapse: collapse }</style>"
      u"<table id='table1'"
      u"    style='border-top: hidden; border-bottom: 8px solid;"
      u"           border-left: hidden; border-right: 10px solid'>"
      u"  <tr><td>A</td><td>B</td></tr>"
      u"</table>"
      u"<table id='table2' style='border: 10px solid'>"
      u"  <tr>"
      u"    <td style='border: hidden'>C</td>"
      u"    <td style='border: hidden'>D</td>"
      u"  </tr>"
      u"</table>"
      u"<table id='table3' style='border: 10px solid'>"
      u"  <tr>"
      u"    <td style='border-top: 15px solid;"
      u"               border-left: 21px solid'>E</td>"
      u"    <td style='border-right: 25px solid'>F</td>"
      u"  </tr>"
      // The second row won't affect start and end borders of the table.
      u"  <tr>"
      u"    <td style='border: 30px solid'>G</td>"
      u"    <td style='border: 40px solid'>H</td>"
      u"  </tr>"
      u"</table>");

  const BoxStrut table1_borders = document.Borders(u"table1");
  EXPECT_EQ(table1_borders.block_start, LayoutUnit(0));
  EXPECT_EQ(table1_borders.block_end, LayoutUnit(4));
  EXPECT_EQ(table1_borders.inline_start, LayoutUnit(0));
  EXPECT_EQ(table1_borders.inline_end, LayoutUnit(5));

  // All cells have hidden border.
  const BoxStrut table2_borders = document.Borders(u"table2");
  EXPECT_EQ(table2_borders.block_start, LayoutUnit(0));
  EXPECT_EQ(table2_borders.block_end, LayoutUnit(0));
  EXPECT_EQ(table2_borders.inline_start, LayoutUnit(0));
  EXPECT_EQ(table2_borders.inline_end, LayoutUnit(0));

  // Cells have wider borders.
  const BoxStrut table3_borders = document.Borders(u"table3");
  // Cell E's border-top won.
  EXPECT_EQ(table3_borders.block_start, LayoutUnit(7.5));
  // Cell H's border-bottom won.
  EXPECT_EQ(table3_borders.block_end, LayoutUnit(20));
  // Cell G's border-left won.
  EXPECT_EQ(table3_borders.inline_start, LayoutUnit(15));
  // Cell H's border-right won.
  EXPECT_EQ(table3_borders.inline_end, LayoutUnit(20));
}

TEST(LayoutTableTest, CollapsedBordersWithCol) {
  const TableDocument document(
      uR"HTML(
    <style>table { border-collapse: collapse }</style>
    <table id='table1' style='border: hidden'>
      <colgroup>
        <col span='2000' style='border: 10px solid'>
        <col span='2000' style='border: 20px solid'>
      </colgroup>
      <tr>
        <td colspan='2000'>A</td>
        <td colspan='2000'>B</td>
      </tr>
    </table>
    <table id='table2' style='border: 10px solid'>
      <colgroup>
        <col span='2000' style='border: 10px solid'>
        <col span='2000' style='border: 20px solid'>
      </colgroup>
      <tr>
        <td colspan='2000' style='border: hidden'>C</td>
        <td colspan='2000' style='border: hidden'>D</td>
      </tr>
    </table>
    <table id='table3'>
      <colgroup>
        <col span='2000' style='border: 10px solid'>
        <col span='2000' style='border: 20px solid'>
      </colgroup>
      <tr>
        <td colspan='2000' style='border: 12px solid'>E</td>
        <td colspan='2000' style='border: 16px solid'>F</td>
      </tr>
    </table>
  )HTML");

  // Table has hidden border.
  const BoxStrut table1_borders = document.Borders(u"table1");
  EXPECT_EQ(table1_borders.block_start, LayoutUnit(0));
  EXPECT_EQ(table1_borders.block_end, LayoutUnit(0));
  EXPECT_EQ(table1_borders.inline_start, LayoutUnit(0));
  EXPECT_EQ(table1_borders.inline_end, LayoutUnit(0));

  // All cells have hidden border.
  const BoxStrut table2_borders = document.Borders(u"table2");
  EXPECT_EQ(table2_borders.block_start, LayoutUnit(0));
  EXPECT_EQ(table2_borders.block_end, LayoutUnit(0));
  EXPECT_EQ(table2_borders.inline_start, LayoutUnit(0));
  EXPECT_EQ(table2_borders.inline_end, LayoutUnit(0));

  // Combined cell and col borders.
  const BoxStrut table3_borders = document.Borders(u"table3");
  // The second col's border-top won.
  EXPECT_EQ(table3_borders.block_start, LayoutUnit(10));
  // The second col's border-bottom won.
  EXPECT_EQ(table3_borders.block_end, LayoutUnit(10));
  // Cell E's border-left won.
  EXPECT_EQ(table3_borders.inline_start, LayoutUnit(6));
  // The second col's border-right won.
  EXPECT_EQ(table3_borders.inline_end, LayoutUnit(10));
}

TEST(LayoutTableTest, OutOfOrderHeadAndBody) {
  const TableDocument document(
      uR"HTML(
    <table id='table' style='border-collapse: collapse'>
      <tbody id='body'><tr><td>Body</td></tr></tbody>
      <thead id='head'></thead>
    <table>
  )HTML");
  EXPECT_EQ(document.Sections(u"table"), "body");
}

TEST(LayoutTableTest, OutOfOrderFootAndBody) {
  const TableDocument document(
      uR"HTML(
    <table id='table'>
      <tfoot id='foot'></tfoot>
      <tbody id='body'><tr><td>Body</td></tr></tbody>
    <table>
  )HTML");
  EXPECT_EQ(document.Sections(u"table"), "body");
}

TEST(LayoutTableTest, OutOfOrderHeadFootAndBody) {
  const TableDocument document(
      uR"HTML(
    <table id='table' style='border-collapse: collapse'>
      <tfoot id='foot'><tr><td>foot</td></tr></tfoot>
      <thead id='head'><tr><td>head</td></tr></thead>
      <tbody id='body'><tr><td>Body</td></tr></tbody>
    <table>
  )HTML");
  EXPECT_EQ(document.Sections(u"table"), "head body foot");
}

// Only the first of each goes to the table's start or end.
TEST(LayoutTableTest, SectionsAfterTheFirstOfAKind) {
  const TableDocument document(
      uR"HTML(
    <table id='table'>
      <tfoot id='foot1'><tr><td></td></tr></tfoot>
      <tfoot id='foot2'><tr><td></td></tr></tfoot>
      <tbody id='body'><tr><td></td></tr></tbody>
      <thead id='head1'><tr><td></td></tr></thead>
      <thead id='head2'><tr><td></td></tr></thead>
    </table>
  )HTML");
  EXPECT_EQ(document.Sections(u"table"), "head1 foot2 body head2 foot1");
}

TEST(LayoutTableTest, SpansOfCells) {
  const TableDocument document(
      uR"HTML(
    <table>
      <tr>
        <td id='none'></td>
        <th id='both' colspan='3' rowspan='2'></th>
        <td id='rest' rowspan='0'></td>
        <td id='most' colspan='2000' rowspan='70000'></td>
      </tr>
    </table>
    <div id='div' style='display: table-cell' colspan='3' rowspan='2'></div>
  )HTML");
  EXPECT_EQ(document.Cell(u"none").ColSpan(), 1u);
  EXPECT_EQ(document.Cell(u"none").ComputedRowSpan(), 1u);
  EXPECT_EQ(document.Cell(u"both").ColSpan(), 3u);
  EXPECT_EQ(document.Cell(u"both").ComputedRowSpan(), 2u);
  // To the end of the section, which the cell does not know.
  EXPECT_EQ(document.Cell(u"rest").ComputedRowSpan(), 65534u);
  EXPECT_EQ(document.Cell(u"most").ColSpan(), 1000u);
  EXPECT_EQ(document.Cell(u"most").ComputedRowSpan(), 65534u);
  // The attributes are those of HTML's cells alone.
  EXPECT_EQ(document.Cell(u"div").ColSpan(), 1u);
  EXPECT_EQ(document.Cell(u"div").ComputedRowSpan(), 1u);

  document.SetAttribute(u"none", u"colspan", u"4");
  document.SetAttribute(u"both", u"rowspan", u"1");
  EXPECT_EQ(document.Cell(u"none").ColSpan(), 4u);
  EXPECT_EQ(document.Cell(u"both").ComputedRowSpan(), 1u);
}

// A table whose parts each have a say in its borders or its columns.
constexpr std::u16string_view kGrid =
    uR"HTML(
    <style>
      td { padding: 1px }
      div { width: 10px; height: 5px }
    </style>
    <table id='table' style='border-collapse: collapse; border: 2px solid;
                             border-left-width: 12px'>
      <colgroup id='group' style='border: 10px solid'>
        <col id='col1' style='width: 30px'><col id='col2'>
      </colgroup>
      <col id='col3' style='width: 50px; border: 6px solid'>
      <thead id='head' style='border: 3px solid'>
        <tr id='row1'>
          <td id='a' style='border: 4px solid'><div id='content'></div></td>
          <td id='b' style='width: 40px'></td>
          <td id='c'></td>
        </tr>
      </thead>
      <tbody id='body'>
        <tr id='row2'><td id='d'></td><td id='e'></td><td id='f'></td></tr>
        <tr id='row3' style='border: 5px solid'>
          <td id='g'></td><td id='h'></td>
          <td id='i' style='width: 90px; border: 8px solid'></td>
        </tr>
      </tbody>
    </table>
    <table>
      <tr id='row4'>
        <td id='j' style='width: 120px; border: 9px solid'></td>
      </tr>
    </table>
  )HTML";

// Expects the same after `change` as from boxes that are all new. It must make
// a difference.
template <typename Change>
void ExpectNewGrid(const Change& change) {
  const TableDocument document(kGrid);
  document.LayOut();
  const std::string before = document.Grid(u"table");
  document.LayOut();
  EXPECT_EQ(document.Grid(u"table"), before);

  change(document);
  document.Update();
  const std::string after = document.Grid(u"table");
  EXPECT_NE(after, before);

  document.RenewBoxes();
  EXPECT_EQ(document.Grid(u"table"), after);
}

TEST(LayoutTableTest, ChangedAttributes) {
  struct Case {
    std::u16string_view id;
    std::u16string_view name;
    std::u16string_view value;
  };
  constexpr Case kCases[] = {
      {u"a", u"colspan", u"2"},
      {u"d", u"rowspan", u"2"},
      {u"d", u"rowspan", u"0"},
      {u"col1", u"span", u"2"},
      {u"a", u"style", u"border: 14px solid"},
      {u"a", u"style", u"border: 4px hidden"},
      {u"a", u"style", u"border: 4px solid; padding: 7px"},
      {u"b", u"style", u"width: 41px"},
      {u"b", u"style", u"width: 25%"},
      {u"content", u"style", u"width: 70px"},
      {u"row2", u"style", u"border: 14px solid"},
      {u"row3", u"style", u""},
      {u"row2", u"style", u"display: none"},
      {u"head", u"style", u"border: 24px solid"},
      {u"body", u"style", u"border: 14px solid"},
      {u"body", u"style", u"display: table-header-group; border: 7px solid"},
      {u"col1", u"style", u"width: 31px"},
      {u"col2", u"style", u"border: 14px solid"},
      {u"col3", u"style", u"width: 50px"},
      {u"group", u"style", u"border: 14px solid"},
      {u"group", u"style", u"display: none"},
      {u"table", u"style", u"border-collapse: collapse; border: 22px solid"},
      {u"table", u"style", u"border: 2px solid; border-left-width: 12px"},
      {u"table", u"style",
       u"border-collapse: collapse; border: 2px solid;"
       u"border-left-width: 12px; direction: rtl"},
      {u"table", u"style",
       u"border-collapse: collapse; border: 2px solid;"
       u"border-left-width: 12px; table-layout: fixed; width: 300px"},
  };
  for (const Case& test_case : kCases) {
    SCOPED_TRACE(base::StrCat(
        {test_case.id, u" ", test_case.name, u"=", test_case.value}));
    ExpectNewGrid([&](const TableDocument& document) {
      document.SetAttribute(test_case.id, test_case.name, test_case.value);
    });
  }
}

TEST(LayoutTableTest, RemovedParts) {
  constexpr std::u16string_view kCases[] = {
      u"a", u"content", u"row1", u"row3", u"head", u"body", u"col1", u"group",
  };
  for (const std::u16string_view id : kCases) {
    SCOPED_TRACE(id);
    ExpectNewGrid([&](const TableDocument& document) { document.Remove(id); });
  }
}

TEST(LayoutTableTest, AddedParts) {
  struct Case {
    std::u16string_view id;
    std::u16string_view parent;
  };
  constexpr Case kCases[] = {
      {u"j", u"row1"},     {u"row4", u"body"}, {u"row4", u"table"},
      {u"col3", u"group"}, {u"head", u"body"},
  };
  for (const Case& test_case : kCases) {
    SCOPED_TRACE(base::StrCat({test_case.id, u" in ", test_case.parent}));
    ExpectNewGrid([&](const TableDocument& document) {
      document.Move(test_case.id, test_case.parent);
    });
  }
}

// As computing them is expensive.
TEST(LayoutTableTest, KeepsBordersAndColumns) {
  const TableDocument document(kGrid);
  document.LayOut();
  document.Grid(u"table");
  LayoutTable& table = document.Table(u"table");
  const TableBorders* const borders = table.GetCachedTableBorders();
  const scoped_refptr<const TableTypes::Columns> columns =
      table.GetCachedTableColumnConstraints();
  EXPECT_TRUE(borders);
  EXPECT_TRUE(columns);

  document.SetAttribute(u"d", u"style", u"color: red");
  document.Update();
  EXPECT_EQ(table.GetCachedTableBorders(), borders);
  EXPECT_EQ(table.GetCachedTableColumnConstraints(), columns);

  // Its height changes no border and no column, but the table's layout.
  document.SetAttribute(u"content", u"style", u"height: 6px");
  document.Update();
  EXPECT_EQ(table.GetCachedTableBorders(), borders);
  EXPECT_FALSE(table.GetCachedTableColumnConstraints());
}

}  // namespace

}  // namespace mitto
