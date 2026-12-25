// Box trees made by hand, for the tests of the classes of boxes. A tree of its
// own document holds a view, and the boxes that a test adds have an element or
// a text of that document for a node, as what layout makes itself is anonymous.

#ifndef MITTO_TEST_LAYOUT_BOX_TREE_FOR_TEST_H_
#define MITTO_TEST_LAYOUT_BOX_TREE_FOR_TEST_H_

#include <string>
#include <string_view>

#include "base/functional/function_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/style/computed_style.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

using StyleFunction = base::FunctionRef<void(ComputedStyleBuilder&)>;

class BoxTreeForTest {
 public:
  // Starts V8 with the first tree of the program, as boxes are on its heap.
  BoxTreeForTest();
  BoxTreeForTest(const BoxTreeForTest&) = delete;
  BoxTreeForTest& operator=(const BoxTreeForTest&) = delete;
  ~BoxTreeForTest();

  Document& GetDocument() { return *document_; }
  LayoutView& View() { return *view_; }

  // A style without a value of its own but for its font, which is one of the
  // Machine's, as text has a size in it.
  static scoped_refptr<const ComputedStyle> Style(EDisplay display);
  static scoped_refptr<const ComputedStyle> Style(EDisplay display,
                                                  StyleFunction set);

  // An element of `name`, in HTML's namespace.
  Element& CreateElement(const std::u16string& name);

  // A box of no tree yet, for a new <div> with the style.
  LayoutObject* Box(EDisplay display);
  LayoutObject* Box(EDisplay display, StyleFunction set);
  // The same box, at the end of `parent`.
  LayoutObject* Add(LayoutObject* parent, EDisplay display);
  LayoutObject* Add(LayoutObject* parent, EDisplay display, StyleFunction set);

  // A box at the end of `parent`, for a new <div> whose style has CSS
  // declarations, such as "float: left; width: 20px". These know the properties
  // and values that the tests have a use for. Nothing is inherited.
  LayoutBox* AddBox(LayoutObject* parent, std::string_view declarations);
  // Gives a box a new style for its old one.
  static void SetStyle(LayoutBox* box, std::string_view declarations);
  // Sets what such declarations say.
  static void SetDeclarations(ComputedStyleBuilder& builder,
                              std::string_view declarations);

  // Lays out the view, which is a viewport of 800px by 600px.
  void LayOutView();

  LayoutObject* Text(const std::u16string& data = u"text");
  LayoutObject* Text(const std::u16string& data, StyleFunction set);
  LayoutObject* AddText(LayoutObject* parent,
                        const std::u16string& data = u"text");

 private:
  cppgc::Persistent<Document> document_;
  cppgc::Persistent<LayoutView> view_;
};

// The classes of the boxes in `object`, without "Layout" and with a star for
// an anonymous one, such as "BlockFlow(*BlockFlow(Text) BlockFlow)".
std::string Dump(const LayoutObject& object);

// Gives a box and all in it what a layout leaves: no marks.
void ClearMarks(LayoutObject& object);

// Lays out a box as a block in a container that is `inline_size` wide and has
// no definite height, as Blink's tests do.
void LayOut(LayoutBox* box, int inline_size);
// Lays out a box as the root element, in a viewport of 800px by 600px.
void LayOutRoot(LayoutBox* box);

// The size of a box and its place in its container, such as "30x40@8,0".
std::string Place(const LayoutBox* box);

}  // namespace mitto

#endif  // MITTO_TEST_LAYOUT_BOX_TREE_FOR_TEST_H_
