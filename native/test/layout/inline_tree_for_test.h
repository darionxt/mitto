// A piece of HTML as a block whose children are in lines, for the tests of
// text, with what layout makes of the text in a form that a test can write
// down.

#ifndef MITTO_TEST_LAYOUT_INLINE_TREE_FOR_TEST_H_
#define MITTO_TEST_LAYOUT_INLINE_TREE_FOR_TEST_H_

#include <stddef.h>

#include <string>
#include <string_view>

#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class InlineTreeForTest {
 public:
  // The first element of `markup` is the block. An element has the style that
  // Chrome gives it as far as the tests need it, with the declarations of its
  // `style`, of which BoxTreeForTest knows some. Every text has a box, even
  // white space that Chrome makes none for.
  explicit InlineTreeForTest(std::u16string_view markup);
  InlineTreeForTest(const InlineTreeForTest&) = delete;
  InlineTreeForTest& operator=(const InlineTreeForTest&) = delete;
  ~InlineTreeForTest();

  LayoutBlockFlow& Block() const { return *block_; }
  // The first element that has the id, in the order of the document.
  Element& GetElement(std::u16string_view id) const;
  // The box of such an element, or of any node.
  LayoutObject& BoxOf(std::u16string_view id) const;
  LayoutObject& BoxOf(const Node& node) const;

  // Adds the box of the one node of `markup` at the end of `parent`, or before
  // `before`. The document does not get the node.
  LayoutObject* Add(LayoutObject& parent,
                    std::u16string_view markup,
                    LayoutObject* before = nullptr);
  // Declares more for a box than its style has so far.
  static void AddStyle(LayoutObject& box, std::string_view declarations);

  // Lays the block out where it has changed.
  void Update() const { LayOut(block_, 800); }
  // The min-content and max-content widths of the block's lines, which leave
  // the marks of layout as they are.
  MinMaxSizes ContentSizes() const;
  // What that makes of the text.
  const InlineNodeData& Data() const;
  const std::u16string& Text() const { return Data().text_content; }
  const OffsetMapping& Mapping() const { return *Data().offset_mapping; }

  // The items with their places in the text, such as "text(0,6) open(6,6)".
  std::string Items() const { return DumpItems(Data().items); }
  // The same with the bidi level of each, such as "text(0,6):0".
  std::string ItemsWithLevels() const;
  static std::string DumpItems(const InlineItems& items);

  // The units of the offset mapping, those of each box in brackets: "0-4=0-4"
  // for characters that stay, "4-5>4" for collapsed ones, and "0-1~0-2" for one
  // that is another number of them.
  std::string Units() const;
  // For each text of the block, which of its characters are collapsed, such as
  // "{10, 16}{}".
  std::string CollapsedOffsets() const;

 private:
  // Adds the box of the node and those of the nodes in it.
  LayoutObject* AddBoxes(LayoutObject& parent,
                         Node& node,
                         LayoutObject* before = nullptr);

  BoxTreeForTest tree_;
  // The block's element, whose descendants are the other nodes.
  cppgc::Persistent<Element> root_;
  cppgc::Persistent<LayoutBlockFlow> block_;
};

}  // namespace mitto

#endif  // MITTO_TEST_LAYOUT_INLINE_TREE_FOR_TEST_H_
