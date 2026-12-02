// The DOM's NodeList: a node's childNodes, a live view of its children, as
// Blink's ChildNodeList reads them on each access; a list that does not
// change, as Blink's StaticNodeList, which querySelectorAll() and a
// MutationRecord's addedNodes give; and the live list of getElementsByName(),
// as Blink's NameNodeList, which keeps the elements it found until a tree
// changes (dom_tree_version.h). LabelsNodeList and RadioNodeList inherit
// from it, live lists whose subclass finds their nodes, which it keeps the
// same way.
//
// Upstream: third_party/blink/renderer/core/dom/child_node_list.cc
// Upstream: third_party/blink/renderer/core/dom/node_list.h
// Upstream: third_party/blink/renderer/core/dom/static_node_list.h
// Upstream: third_party/blink/renderer/core/dom/name_node_list.cc

#ifndef MITTO_DOM_NODE_LIST_H_
#define MITTO_DOM_NODE_LIST_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/node.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class NodeList : public bindings::ScriptWrappable {
 public:
  enum class Type {
    kChildNodes,
    kStatic,
    kName,
    // The labels of an element (labels_node_list.h).
    kLabels,
    // A form's radio node list of a name, of its controls or of its images
    // (radio_node_list.h).
    kRadio,
    kRadioImg,
  };

  // The children of `root`.
  static NodeList* CreateChildNodes(Node* root);
  // `nodes`, which the list keeps as they are.
  static NodeList* CreateStatic(const std::vector<Node*>& nodes);
  // The HTML elements under `document` whose name attribute is `name`.
  static NodeList* CreateName(Node* document, const std::u16string& name);
  // An empty one, for a Known Gap that gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  NodeList(Type type, Node* root);
  ~NodeList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  uint32_t Length() const;
  Node* Item(uint32_t index) const;

  Type type() const { return type_; }
  const std::u16string& name() const { return name_; }

 protected:
  // A live list's nodes, which a subclass finds, in order.
  virtual void CollectLiveNodes(HeapVector<Node>& nodes) const {}
  Node* root() const { return root_.Get(); }
  void set_name(const std::u16string& name) { name_ = name; }

 private:
  // The elements of a name list, or a subclass's nodes, found again if a tree
  // changed since the last time.
  const HeapVector<Node>& NamedElements() const;
  const HeapVector<Node>& LiveNodes() const;

  const Type type_;
  cppgc::Member<Node> root_;
  std::u16string name_;
  // A static list's nodes, or the elements a name list found.
  mutable HeapVector<Node> nodes_;
  mutable std::optional<uint64_t> nodes_version_;
};

}  // namespace mitto

#endif  // MITTO_DOM_NODE_LIST_H_
