// The collections and lists that a node gives for getElementsByTagName(),
// getElementsByTagNameNS(), getElementsByClassName() and
// getElementsByName(), held weakly, so that the same call gives the same
// object while a page keeps it, as Blink's NodeListsNodeData caches them.
//
// Upstream: third_party/blink/renderer/core/dom/node_lists_node_data.h

#ifndef MITTO_DOM_NODE_LISTS_NODE_DATA_H_
#define MITTO_DOM_NODE_LISTS_NODE_DATA_H_

#include <optional>
#include <string>

#include "mitto/dom/html_collection.h"
#include "mitto/dom/node_list.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLElement;
class HTMLFormElement;
class Node;

class NodeListsNodeData final
    : public cppgc::GarbageCollected<NodeListsNodeData> {
 public:
  NodeListsNodeData();
  ~NodeListsNodeData();

  void Trace(cppgc::Visitor* visitor) const;

  HTMLCollection* TagCollection(Node& root, const std::u16string& name);
  HTMLCollection* TagCollectionNS(
      Node& root,
      const std::optional<std::u16string>& namespace_uri,
      const std::u16string& local_name);
  HTMLCollection* ClassCollection(Node& root,
                                  const std::u16string& class_names);
  // The elements of `name` that a `type` of named items finds:
  // document.all's, the window's or the document's.
  HTMLCollection* NamedItems(Node& root,
                             HTMLCollection::Type type,
                             const std::u16string& name);
  NodeList* NameNodeList(Node& root, const std::u16string& name);
  // The labels of `owner`, and a form's radio node list of `name`, of its
  // controls or of its images, as Blink's EnsureCachedCollection() keeps
  // them.
  NodeList* Labels(HTMLElement& owner);
  NodeList* RadioNodeList(HTMLFormElement& form,
                          const std::u16string& name,
                          bool only_match_images);

 private:
  struct Entry;

  // The collection of `type` made for `name` and `namespace_uri`, if a page
  // still keeps it. Drops the entries of those it no longer keeps.
  HTMLCollection* FindCollection(
      HTMLCollection::Type type,
      const std::u16string& name,
      const std::optional<std::u16string>& namespace_uri);
  // The list of `type` made for `name`, if a page still keeps it. Drops the
  // entries of those it no longer keeps.
  NodeList* FindList(NodeList::Type type, const std::u16string& name);
  void Add(HTMLCollection* collection, NodeList* list);

  cppgc::Member<Entry> first_;
};

}  // namespace mitto

#endif  // MITTO_DOM_NODE_LISTS_NODE_DATA_H_
