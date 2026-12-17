// The rules that the style sheets of one tree, a document's or a shadow
// root's, have for the elements of the tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/scoped_style_resolver.h

#ifndef MITTO_DOM_SCOPED_STYLE_RESOLVER_H_
#define MITTO_DOM_SCOPED_STYLE_RESOLVER_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/element_rule_collector.h"
#include "mitto/style/cascade_layer.h"
#include "mitto/style/rule_set.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class MediaQueryEvaluator;
class Node;
class StyleSheetList;

class ScopedStyleResolver final
    : public cppgc::GarbageCollected<ScopedStyleResolver> {
 public:
  // Of the tree of `tree_root`, whose sheets are `sheets`.
  ScopedStyleResolver(Node& tree_root, StyleSheetList& sheets);
  ScopedStyleResolver(const ScopedStyleResolver&) = delete;
  ScopedStyleResolver& operator=(const ScopedStyleResolver&) = delete;
  ~ScopedStyleResolver();

  void Trace(cppgc::Visitor* visitor) const;

  // The sheets are others, or one of them changed.
  void DidChangeStyleSheets() { is_current_ = false; }

  // What to look for rules in, where the media are those of `evaluator`, which
  // have changed if `media_version` is another than in the last call. It holds
  // until the next call.
  MatchRequest Request(const MediaQueryEvaluator& evaluator,
                       uint64_t media_version);

 private:
  const cppgc::Member<Node> tree_root_;
  const cppgc::Member<StyleSheetList> sheets_;
  std::vector<scoped_refptr<const RuleSet>> rule_sets_;
  // None until the first request.
  std::optional<CascadeLayerMap> layers_;
  bool is_current_ = false;
  uint64_t media_version_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_SCOPED_STYLE_RESOLVER_H_
