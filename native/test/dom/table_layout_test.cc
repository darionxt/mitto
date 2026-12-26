// Copyright 2019 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of HTML's tables: Blink's cases of when the parts of a table keep
// the results of their last layout, and of the sizes of tables. And that a
// table whose parts change has the layout of one that was always so, whatever
// its boxes keep.
//
// Upstream: third_party/blink/renderer/core/layout/layout_result_caching_test.cc
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_section_test.cc
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_test.cc

#include "mitto/layout/table/table_layout_algorithm.h"

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_utils.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/sticky_position.h"
#include "mitto/layout/table/layout_table_column.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

std::string ToText(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

// A document that is laid out.
class LaidOutDocument {
 public:
  explicit LaidOutDocument(std::u16string_view markup)
      : document_(markup),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {
    LayOut();
  }

  void LayOut() const {
    tree_->Update();
    tree_->Layout(document_.Engine().InitialContainingBlockSize());
  }
  // The same with a new box for each element, which keeps nothing from the old
  // one.
  void LayOutAnew() const {
    tree_->Update();
    document_->DocumentElement()->SetNeedsNewBoxes();
    LayOut();
  }

  // Null for an element without a box.
  LayoutBox* FindBox(std::u16string_view id) const {
    return DynamicTo<LayoutBox>(document_.ById(id).GetLayoutObject());
  }
  LayoutBox& Box(std::u16string_view id) const { return *FindBox(id); }

  void SetAttribute(std::u16string_view id,
                    std::u16string_view name,
                    std::u16string_view value) const {
    document_.ById(id).SetAttributeWithoutValidation(name,
                                                     std::u16string(value));
  }
  // Puts `id` at the end of `parent`.
  void Move(std::u16string_view id, std::u16string_view parent) const {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    document_.ById(parent).AppendChild(&document_.ById(id), exception_state);
  }

  // Whether the last layout of the box is the one that measured it.
  bool KeepsMeasuredResult(std::u16string_view id) const {
    return Box(id)
               .GetSingleCachedLayoutResult()
               ->GetConstraintSpaceForCaching()
               .CacheSlot() == LayoutResultCacheSlot::kMeasure;
  }

  // What is left to do on `test` when it is laid out in the space of `source`.
  LayoutCacheStatus Compare(std::u16string_view test,
                            std::u16string_view source) const {
    std::optional<FragmentGeometry> fragment_geometry;
    LayoutCacheStatus status;
    const LayoutResult* const result = Box(test).CachedLayoutResult(
        Box(source)
            .GetSingleCachedLayoutResult()
            ->GetConstraintSpaceForCaching(),
        /*break_token=*/nullptr, /*early_break=*/nullptr,
        /*column_spanner_path=*/nullptr, &fragment_geometry, &status);
    EXPECT_EQ(result != nullptr, status != LayoutCacheStatus::kNeedsLayout);
    return status;
  }

  // The size of each box, its place in its container, and its baseline if it
  // has one.
  std::string Places(base::span<const std::u16string_view> ids) const {
    std::string places;
    for (const std::u16string_view id : ids) {
      const LayoutBox* const box = FindBox(id);
      if (!box) {
        continue;
      }
      const PhysicalSize size = box->StitchedSize();
      const PhysicalOffset offset = box->PhysicalLocation();
      places += base::StrCat({base::UTF16ToUTF8(id), " ", ToText(size.width),
                              "x", ToText(size.height), "@",
                              ToText(offset.left), ",", ToText(offset.top)});
      if (box->PhysicalFragmentCount()) {
        const PhysicalBoxFragment& fragment = *box->GetPhysicalFragment(0);
        if (const std::optional<LayoutUnit> baseline =
                fragment.FirstBaseline()) {
          places += base::StrCat({" ~", ToText(*baseline)});
        }
        const PhysicalRect overflow = box->ScrollableOverflowRect();
        places += base::StrCat(
            {" (", ToText(overflow.X()), ",", ToText(overflow.Y()), " ",
             ToText(overflow.Width()), "x", ToText(overflow.Height()), ")"});
      }
      places += "\n";
    }
    return places;
  }

 private:
  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

TEST(TableLayoutTest, ChangeTableCellBlockSizeConstrainedness) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      .table { display: table; width: 300px; }
      .cell { display: table-cell; }
      .child1 { height: 100px; }
      .child2, .child3 { overflow:auto; height:10%; }
    </style>
    <div class="table">
      <div class="cell">
        <div class="child1" id="test1"></div>
        <div class="child2" id="test2">
          <div style="height:30px;"></div>
        </div>
        <div class="child3" id="test3"></div>
      </div>
    </div>
    <div class="table" style="height:300px;">
      <div class="cell">
        <div class="child1" id="src1"></div>
        <div class="child2" id="src2">
          <div style="height:30px;"></div>
        </div>
        <div class="child3" id="src3"></div>
      </div>
    </div>
  )HTML");

  // The first child has a fixed height, and shouldn't be affected by the cell
  // height.
  EXPECT_EQ(document.Compare(u"test1", u"src1"), LayoutCacheStatus::kHit);
  // The second child has overflow:auto and a percentage height, but its
  // intrinsic height is identical to its extrinsic height (when the cell has a
  // height). So it won't need layout, either.
  EXPECT_EQ(document.Compare(u"test2", u"src2"), LayoutCacheStatus::kHit);
  // The third child has overflow:auto and a percentage height, and its
  // intrinsic height is 0 (no children), so it matters whether the cell has a
  // height or not.
  EXPECT_EQ(document.Compare(u"test3", u"src3"),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(TableLayoutTest, SimpleTable) {
  const LaidOutDocument document(
      uR"HTML(
    <table>
      <td id="target1">abc</td>
      <td id="target2">abc</td>
    </table>
  )HTML");

  // Both should have only had one "measure" pass performed.
  EXPECT_TRUE(document.KeepsMeasuredResult(u"target1"));
  EXPECT_TRUE(document.KeepsMeasuredResult(u"target2"));
}

TEST(TableLayoutTest, MissTableCellMiddleAlignment) {
  const LaidOutDocument document(
      uR"HTML(
    <table>
      <td id="target" style="vertical-align: middle;">abc</td>
      <td>abc<br>abc</td>
    </table>
  )HTML");

  // "target" should be stretched, and miss the measure cache.
  EXPECT_FALSE(document.KeepsMeasuredResult(u"target"));
}

TEST(TableLayoutTest, MissTableCellBottomAlignment) {
  const LaidOutDocument document(
      uR"HTML(
    <table>
      <td id="target" style="vertical-align: bottom;">abc</td>
      <td>abc<br>abc</td>
    </table>
  )HTML");

  // "target" should be stretched, and miss the measure cache.
  EXPECT_FALSE(document.KeepsMeasuredResult(u"target"));
}

TEST(TableLayoutTest, HitTableCellBaselineAlignment) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      td { vertical-align: baseline; }
    </style>
    <table>
      <td id="target">abc</td>
      <td>def</td>
    </table>
  )HTML");

  // "target" should align to the baseline, but hit the cache.
  EXPECT_TRUE(document.KeepsMeasuredResult(u"target"));
}

TEST(TableLayoutTest, MissTableCellBaselineAlignment) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      td { vertical-align: baseline; }
    </style>
    <table>
      <td id="target">abc</td>
      <td><span style="font-size: 32px">def</span></td>
    </table>
  )HTML");

  // "target" should align to the baseline, but miss the cache.
  EXPECT_FALSE(document.KeepsMeasuredResult(u"target"));
}

TEST(TableLayoutTest, MissTablePercent) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      .bfc { display: flow-root; width: 100px; }
      table { height: 100%; }
      caption { height: 50px; }
    </style>
    <div class="bfc" style="height: 50px;">
      <table id="test">
        <caption></caption>
        <td></td>
      </table>
    </div>
    <div class="bfc" style="height: 100px;">
      <table id="src">
        <caption></caption>
        <td></td>
      </table>
    </div>
  )HTML");

  EXPECT_EQ(document.Compare(u"test", u"src"), LayoutCacheStatus::kNeedsLayout);
}

TEST(TableLayoutTest, HitTableRowAdd) {
  const LaidOutDocument document(
      uR"HTML(
    <table>
      <tr><td>a</td><td>b</td></tr>
      <tr id="test"><td>text</td><td>more text</td></tr>
    </table>
    <table>
      <tr id="src"><td>text</td><td>more text</td></tr>
    </table>
  )HTML");

  EXPECT_EQ(document.Compare(u"test", u"src"), LayoutCacheStatus::kHit);
}

TEST(TableLayoutTest, MissTableRowAdd) {
  const LaidOutDocument document(
      uR"HTML(
    <table>
      <tr><td>longwordhere</td><td>b</td></tr>
      <tr id="test"><td>text</td><td>more text</td></tr>
    </table>
    <table>
      <tr id="src"><td>text</td><td>more text</td></tr>
    </table>
  )HTML");

  EXPECT_EQ(document.Compare(u"test", u"src"), LayoutCacheStatus::kNeedsLayout);
}

TEST(TableLayoutTest, HitTableRowRemove) {
  const LaidOutDocument document(
      uR"HTML(
    <table>
      <tr id="test"><td>text</td><td>more text</td></tr>
    </table>
    <table>
      <tr><td>a</td><td>b</td></tr>
      <tr id="src"><td>text</td><td>more text</td></tr>
    </table>
  )HTML");

  EXPECT_EQ(document.Compare(u"test", u"src"), LayoutCacheStatus::kHit);
}

TEST(TableLayoutTest, MissTableRowRemove) {
  const LaidOutDocument document(
      uR"HTML(
    <table>
      <tr id="test"><td>text</td><td>more text</td></tr>
    </table>
    <table>
      <tr><td>longwordhere</td><td>b</td></tr>
      <tr id="src"><td>text</td><td>more text</td></tr>
    </table>
  )HTML");

  EXPECT_EQ(document.Compare(u"test", u"src"), LayoutCacheStatus::kNeedsLayout);
}

TEST(TableLayoutTest, HitTableSectionAdd) {
  const LaidOutDocument document(
      uR"HTML(
    <table>
      <tbody><tr><td>a</td><td>b</td></tr></tbody>
      <tbody id="test"><tr><td>text</td><td>more text</td></tr></tbody>
    </table>
    <table>
      <tbody id="src"><tr><td>text</td><td>more text</td></tr></tbody>
    </table>
  )HTML");

  EXPECT_EQ(document.Compare(u"test", u"src"), LayoutCacheStatus::kHit);
}

TEST(TableLayoutTest, HitTableSectionRemove) {
  const LaidOutDocument document(
      uR"HTML(
    <table>
      <tbody id="test"><tr><td>text</td><td>more text</td></tr></tbody>
    </table>
    <table>
      <tbody><tr><td>a</td><td>b</td></tr></tbody>
      <tbody id="src"><tr><td>text</td><td>more text</td></tr></tbody>
    </table>
  )HTML");

  EXPECT_EQ(document.Compare(u"test", u"src"), LayoutCacheStatus::kHit);
}

TEST(TableLayoutTest, WidthPercentagesExceedHundred) {
  const LaidOutDocument document(
      uR"HTML(
    <style>#outer { width: 2000000px; }
    table { border-collapse: collapse; }</style>
    <div id='outer'>
    <table id='onlyTable'>
      <tr>
        <td width='100%'>
          <div></div>
        </td>
        <td width='60%'>
          <div width='10px;'></div>
        </td>
      </tr>
    </table>
    </div>
  )HTML");

  // Table width should be TableLayoutAlgorithm::kMaxTableWidth
  EXPECT_EQ(document.Box(u"onlyTable").StitchedSize().width,
            LayoutUnit(1000000));
}

TEST(TableLayoutTest, CloseToMaxWidth) {
  const LaidOutDocument document(
      uR"HTML(
    <style>#outer { width: 2000000px; }
    table { border-collapse: collapse; }</style>
    <div id='outer'>
    <table id='onlyTable' width='999999px;'>
      <tr>
        <td>
          <div></div>
        </td>
      </tr>
    </table>
    </div>
  )HTML");

  EXPECT_EQ(document.Box(u"onlyTable").StitchedSize().width,
            LayoutUnit(999999));
}

TEST(TableLayoutTest, PaddingWithCollapsedBorder) {
  const LaidOutDocument document(
      uR"HTML(
    <table id='table' style='padding: 20px; border-collapse: collapse'>
      <tr><td>TD</td</tr>
    </table>
  )HTML");

  EXPECT_EQ(document.Box(u"table").GetPhysicalFragment(0)->Padding(),
            PhysicalBoxStrut());
}

TEST(TableLayoutTest, OverflowWithCollapsedBorders) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      table { border-collapse: collapse }
      td { border: 0px solid blue; padding: 0; width: 100px; height: 100px }
    </style>
    <table id='table'>
      <tr>
        <td style='border-top-width: 2px; border-left-width: 2px;
            outline: 6px solid blue'></td>
        <td style='border-top-width: 4px; border-right-width: 10px'></td>
      </tr>
      <tr style='outline: 8px solid green'>
        <td style='border-left-width: 20px'></td>
        <td style='border-right-width: 20px'></td>
      </tr>
    </table>
  )HTML");

  const LayoutBox& table = document.Box(u"table");
  const PhysicalRect border_box(PhysicalOffset(), table.StitchedSize());
  EXPECT_EQ(table.GetPhysicalFragment(0)->Borders(),
            PhysicalBoxStrut(LayoutUnit(2), LayoutUnit(10), LayoutUnit(),
                             LayoutUnit(10)));
  EXPECT_EQ(table.ScrollableOverflowRect(), border_box);
}

TEST(TableLayoutTest, RowCollapseNegativeHeightCrash) {
  const LaidOutDocument document(
      uR"HTML(
    <table style="height:50%">
      <tr style="visibility:collapse">
        <td>
          <div style="height:50%"></div>
        </td>
      </tr>
    </table>
  )HTML");
}

// The values of this test and the next are what Chrome 157 gives for these
// parts of tests/table_cases.js.
TEST(TableLayoutTest, ColumnsThatCollapse) {
  const LaidOutDocument document(
      uR"HTML(
    <!DOCTYPE html>
    <style>td { padding: 0 } td div { height: 10px }</style>
    <table id=table style='border-spacing: 4px 6px; border: 2px solid;
                           padding: 3px 5px'>
      <colgroup id=group>
        <col id=one><col id=two span=2 style='visibility: collapse'>
      </colgroup>
      <col>
      <tbody>
        <tr>
          <td id=a><div style='width: 10px'></div></td>
          <td id=b><div style='width: 20px'></div></td>
          <td id=c><div style='width: 30px'></div></td>
          <td id=d><div style='width: 40px'></div></td>
        </tr>
      </tbody>
      <tbody>
        <tr><td><div style='width: 10px; height: 20px'></div></td></tr>
      </tbody>
    </table>
  )HTML");

  EXPECT_EQ(document.Box(u"table").StitchedSize(),
            PhysicalSize(LayoutUnit(76), LayoutUnit(58)));
  const auto& group = To<LayoutTableColumn>(document.Box(u"group"));
  EXPECT_EQ(group.PhysicalLocation(),
            PhysicalOffset(LayoutUnit(11), LayoutUnit(11)));
  ASSERT_EQ(group.PartsRelativeToFirst().size(), 1u);
  EXPECT_EQ(group.PartsRelativeToFirst()[0].size,
            PhysicalSize(LayoutUnit(10), LayoutUnit(36)));
  // A column without a width has no height either.
  const auto& two = To<LayoutTableColumn>(document.Box(u"two"));
  EXPECT_EQ(two.PhysicalLocation(),
            PhysicalOffset(LayoutUnit(10), LayoutUnit()));
  ASSERT_EQ(two.PartsRelativeToFirst().size(), 1u);
  EXPECT_EQ(two.PartsRelativeToFirst()[0].size, PhysicalSize());
  // But a cell in it has.
  EXPECT_EQ(document.Box(u"b").StitchedSize(),
            PhysicalSize(LayoutUnit(), LayoutUnit(10)));
  EXPECT_EQ(document.Box(u"d").StitchedSize(),
            PhysicalSize(LayoutUnit(40), LayoutUnit(10)));
}

TEST(TableLayoutTest, PercentageHeightsInCells) {
  const LaidOutDocument document(
      uR"HTML(
    <!DOCTYPE html>
    <style>table { border-spacing: 0 } td { padding: 0 }</style>
    <table style='width: 200px'>
      <tr>
        <td id=a style='height: 50px'>
          <div id=half style='height: 50%'></div>
        </td>
        <td id=b>
          <div id=full style='height: 100%'></div>
        </td>
        <td id=c>
          <div id=scroller style='height: 100%; overflow: hidden'>
            <div style='width: 10px; height: 30px'></div>
          </div>
        </td>
      </tr>
    </table>
  )HTML");

  const auto height = [&document](std::u16string_view id) {
    return document.Box(id).StitchedSize().height;
  };
  EXPECT_EQ(height(u"a"), LayoutUnit(50));
  EXPECT_EQ(height(u"half"), LayoutUnit(25));
  // The cell is as high as its row, but says no height of its own.
  EXPECT_EQ(height(u"b"), LayoutUnit(50));
  EXPECT_EQ(height(u"full"), LayoutUnit());
  EXPECT_EQ(height(u"scroller"), LayoutUnit(30));
}

TEST(TableLayoutTest, StickyPartsStayInTheTable) {
  const LaidOutDocument document(
      uR"HTML(
    <!DOCTYPE html>
    <style>
      table { border-collapse: collapse }
      td { height: 25px; width: 25px; padding: 0 }
      .scroller { height: 100px; width: 100px; overflow-y: auto }
      .before { height: 50px }
      .rows td { height: 225px }
    </style>
    <div class=scroller>
      <div class=before></div>
      <table>
        <tbody class=rows><tr><td></td></tr></tbody>
        <tbody><tr><td id=cell style='position: sticky; bottom: 0'></td></tr>
        </tbody>
      </table>
    </div>
    <div class=scroller>
      <div class=before></div>
      <table>
        <tbody class=rows><tr><td></td></tr></tbody>
        <tbody><tr id=row style='position: sticky; bottom: 60px'><td></td></tr>
        </tbody>
      </table>
    </div>
    <div class=scroller>
      <div class=before></div>
      <table>
        <tbody class=rows><tr><td></td></tr></tbody>
        <tbody id=section style='position: sticky; bottom: 0'>
          <tr><td id=inner style='position: sticky; bottom: 60px'></td></tr>
        </tbody>
      </table>
    </div>
  )HTML");

  const auto offset = [&document](std::u16string_view id) {
    return document.Box(id).GetStickyPosition()->Offset();
  };
  // Each is from 275px to 300px, in a table that starts at 50px.
  EXPECT_EQ(offset(u"cell"), PhysicalOffset(LayoutUnit(), LayoutUnit(-200)));
  EXPECT_EQ(offset(u"row"), PhysicalOffset(LayoutUnit(), LayoutUnit(-225)));
  EXPECT_EQ(offset(u"section"), PhysicalOffset(LayoutUnit(), LayoutUnit(-200)));
  // The section takes its cell to 75px, and not the start of the table, which
  // the cell goes no further than.
  EXPECT_EQ(offset(u"inner"), PhysicalOffset(LayoutUnit(), LayoutUnit(-25)));
  const StickyPosition::Axis& axis =
      document.Box(u"inner").GetStickyPosition()->AxisData(
          PhysicalAxis::kVertical);
  EXPECT_EQ(axis.total_sticky_box_offset, LayoutUnit(-225));
  EXPECT_EQ(axis.total_containing_block_offset, LayoutUnit(-225));
}

TEST(TableLayoutTest, ClipsOfTables) {
  const LaidOutDocument document(
      uR"HTML(
    <!DOCTYPE html>
    <style>table { overflow: hidden; width: 80px; border: 6px solid }</style>
    <table id=separated><tr><td>TD</td></tr></table>
    <table id=captioned><caption>C</caption><tr><td>TD</td></tr></table>
    <table id=collapsed style='border-collapse: collapse'>
      <tr><td>TD</td></tr>
    </table>
  )HTML");

  const auto border_box = [](const LayoutBox& box) {
    return PhysicalRect(PhysicalOffset(), box.StitchedSize());
  };
  const LayoutBox& separated = document.Box(u"separated");
  PhysicalRect padding_box = border_box(separated);
  padding_box.Contract(PhysicalBoxStrut(LayoutUnit(6)));
  EXPECT_EQ(ClippingRect(separated), padding_box);
  // The caption is outside of the grid's borders.
  const LayoutBox& captioned = document.Box(u"captioned");
  EXPECT_EQ(ClippingRect(captioned), border_box(captioned));
  // The cells have half of the borders.
  const LayoutBox& collapsed = document.Box(u"collapsed");
  EXPECT_EQ(ClippingRect(collapsed), border_box(collapsed));
}

// What a script changes in a table. The spans here and in Moves are of
// constants, which never go away.
struct Changes {
  // The parts that a change goes to.
  RAW_PTR_EXCLUSION base::span<const std::u16string_view> ids;
  std::u16string_view name;
  RAW_PTR_EXCLUSION base::span<const std::u16string_view> values;
};

constexpr std::u16string_view kIds[] = {
    u"table", u"caption", u"group", u"col1", u"col2", u"col3", u"head",
    u"body1", u"body2",   u"foot",  u"row1", u"row2", u"row3", u"row4",
    u"row5",  u"a",       u"b",     u"c",    u"d",    u"e",    u"f",
    u"g",     u"h",       u"i",     u"j",    u"k",    u"l",    u"m",
    u"n",     u"o",       u"box1",  u"box2", u"box3", u"box4", u"box5",
    u"box6",  u"after"};
constexpr base::span<const std::u16string_view> kAllIds(kIds);
constexpr base::span<const std::u16string_view> kColumns =
    kAllIds.subspan(3u, 3u);
constexpr base::span<const std::u16string_view> kSections =
    kAllIds.subspan(6u, 4u);
constexpr base::span<const std::u16string_view> kRows =
    kAllIds.subspan(10u, 5u);
constexpr base::span<const std::u16string_view> kCells =
    kAllIds.subspan(15u, 15u);
constexpr base::span<const std::u16string_view> kContents =
    kAllIds.subspan(30u, 6u);

constexpr std::u16string_view kTableStyles[] = {
    u"",
    u"border-collapse: collapse",
    u"border-collapse: collapse; border: 7px solid",
    u"border-spacing: 5px 3px; border: 4px solid; padding: 9px",
    u"width: 300px",
    u"width: 300px; height: 400px",
    u"table-layout: fixed; width: 240px",
    u"height: 300px; direction: rtl",
    u"border-collapse: collapse; direction: rtl",
    u"writing-mode: vertical-rl",
};
constexpr std::u16string_view kCaptionStyles[] = {
    u"", u"caption-side: bottom", u"margin: 5px", u"display: none",
    u"height: 40px"};
constexpr std::u16string_view kColumnStyles[] = {u"",
                                                 u"width: 40px",
                                                 u"width: 20%",
                                                 u"border: 6px solid",
                                                 u"visibility: collapse",
                                                 u"display: none"};
constexpr std::u16string_view kSectionStyles[] = {
    u"",
    u"height: 90px",
    u"border: 4px solid",
    u"visibility: collapse",
    u"display: none",
    u"display: table-header-group",
    u"display: table-footer-group"};
constexpr std::u16string_view kRowStyles[] = {u"",
                                              u"height: 30px",
                                              u"height: 20%",
                                              u"border: 5px solid",
                                              u"visibility: collapse",
                                              u"display: none"};
constexpr std::u16string_view kCellStyles[] = {
    u"",
    u"border: 3px solid",
    u"border: 8px hidden",
    u"width: 60px",
    u"width: 30%",
    u"height: 40px",
    u"height: 50%",
    u"padding: 6px",
    u"vertical-align: top",
    u"vertical-align: bottom",
    u"vertical-align: baseline",
    u"display: none",
    u"position: relative; left: 3px"};
constexpr std::u16string_view kContentStyles[] = {
    u"",
    u"width: 50px; height: 4px",
    u"height: 50%",
    u"height: 30px; overflow: auto",
    u"float: left",
    u"position: absolute",
    u"display: none"};
constexpr std::u16string_view kColumnSpans[] = {u"1", u"2", u"3"};
constexpr std::u16string_view kRowSpans[] = {u"0", u"1", u"2", u"9"};

constexpr Changes kChanges[] = {
    {kAllIds.first(1u), u"style", kTableStyles},
    {kAllIds.subspan(1u, 1u), u"style", kCaptionStyles},
    {kColumns, u"style", kColumnStyles},
    {kColumns, u"span", kColumnSpans},
    {kSections, u"style", kSectionStyles},
    {kRows, u"style", kRowStyles},
    {kCells, u"style", kCellStyles},
    {kCells, u"colspan", kColumnSpans},
    {kCells, u"rowspan", kRowSpans},
    {kContents, u"style", kContentStyles},
};

// Where a script puts parts of it. What goes to `away` is in no table.
struct Moves {
  RAW_PTR_EXCLUSION base::span<const std::u16string_view> ids;
  RAW_PTR_EXCLUSION base::span<const std::u16string_view> parents;
};

constexpr std::u16string_view kTableOrAway[] = {u"table", u"away"};
constexpr std::u16string_view kColumnParents[] = {u"table", u"group", u"away"};
constexpr std::u16string_view kRowParents[] = {u"head", u"body1", u"body2",
                                               u"foot", u"away"};
constexpr std::u16string_view kCellParents[] = {u"row1", u"row2", u"row3",
                                                u"row4", u"row5", u"away"};

constexpr Moves kMoves[] = {
    {kColumns, kColumnParents},
    {kSections, kTableOrAway},
    {kRows, kRowParents},
    {kCells, kCellParents},
};

constexpr std::u16string_view kTable =
    uR"HTML(<!DOCTYPE html>
  <style>
    td { padding: 1px }
    td div { width: 20px; height: 10px }
  </style>
  <table id=table>
    <caption id=caption><div style='height: 10px'></div></caption>
    <colgroup id=group><col id=col1><col id=col2></colgroup>
    <col id=col3>
    <thead id=head>
      <tr id=row1><td id=a><div id=box1></div><td id=b><td id=c></tr>
    </thead>
    <tbody id=body1>
      <tr id=row2><td id=d><div id=box2></div><td id=e><td id=f></tr>
      <tr id=row3>
        <td id=g><td id=h><div id=box3></div><td id=i><div id=box4></div>
      </tr>
    </tbody>
    <tbody id=body2>
      <tr id=row4><td id=j><td id=k><div id=box5></div><td id=l></tr>
    </tbody>
    <tfoot id=foot>
      <tr id=row5><td id=m><td id=n><td id=o><div id=box6></div></tr>
    </tfoot>
  </table>
  <div id=after style='height: 5px'></div>
  <table style='display: none'><tbody><tr id=away></table>
)HTML";

// The same numbers for a seed each time (Marsaglia's xorshift32).
class Numbers {
 public:
  explicit Numbers(uint32_t seed) : state_(seed) {}

  // One below `end`.
  size_t Below(size_t end) {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return state_ % end;
  }
  template <typename T>
  const T& OneOf(base::span<const T> values) {
    return values[Below(values.size())];
  }

 private:
  uint32_t state_;
};

// Changes both documents in the same way, and says how.
std::string ChangeSomething(Numbers& numbers,
                            const LaidOutDocument& document,
                            const LaidOutDocument& other) {
  if (numbers.Below(4) == 0) {
    const Moves& moves = numbers.OneOf(base::span<const Moves>(kMoves));
    const std::u16string_view id = numbers.OneOf(moves.ids);
    const std::u16string_view parent = numbers.OneOf(moves.parents);
    document.Move(id, parent);
    other.Move(id, parent);
    return base::UTF16ToUTF8(base::StrCat({id, u" to ", parent, u"\n"}));
  }
  const Changes& changes = numbers.OneOf(base::span<const Changes>(kChanges));
  const std::u16string_view id = numbers.OneOf(changes.ids);
  const std::u16string_view value = numbers.OneOf(changes.values);
  document.SetAttribute(id, changes.name, value);
  other.SetAttribute(id, changes.name, value);
  return base::UTF16ToUTF8(
      base::StrCat({id, u" ", changes.name, u"=", value, u"\n"}));
}

TEST(TableLayoutTest, ChangedTableIsLaidOutAsNewOne) {
  constexpr uint32_t kSeeds = 60;
  constexpr size_t kSteps = 15;
  for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
    Numbers numbers(seed);
    const LaidOutDocument changed(kTable);
    const LaidOutDocument renewed(kTable);
    std::string log = base::StrCat({"seed ", base::NumberToString(seed), "\n"});
    for (size_t step = 0; step < kSteps; ++step) {
      // One layout can have several changes to find.
      for (size_t i = numbers.Below(3); i < 3; ++i) {
        log += ChangeSomething(numbers, changed, renewed);
      }
      changed.LayOut();
      renewed.LayOutAnew();
      const std::string places = changed.Places(kIds);
      const std::string expected = renewed.Places(kIds);
      if (places != expected) {
        SCOPED_TRACE(log);
        EXPECT_EQ(places, expected);
        break;
      }
    }
  }
}

}  // namespace

}  // namespace mitto
