// Upstream: third_party/blink/renderer/core/css/resolver/scoped_style_resolver.cc
// Upstream: third_party/blink/renderer/core/css/document_style_sheet_collection.cc

#include "mitto/dom/scoped_style_resolver.h"

#include "base/memory/raw_ptr.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/node.h"
#include "mitto/dom/style_sheet_contents.h"
#include "mitto/dom/style_sheet_list.h"

namespace mitto {

ScopedStyleResolver::ScopedStyleResolver(Node& tree_root,
                                         StyleSheetList& sheets)
    : tree_root_(&tree_root), sheets_(&sheets) {}

ScopedStyleResolver::~ScopedStyleResolver() = default;

void ScopedStyleResolver::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(tree_root_);
  visitor->Trace(sheets_);
}

MatchRequest ScopedStyleResolver::Request(const MediaQueryEvaluator& evaluator,
                                          uint64_t media_version) {
  if (!is_current_ || media_version_ != media_version) {
    is_current_ = true;
    media_version_ = media_version;
    rule_sets_.clear();
    std::vector<const RuleSet*> rule_sets;
    for (const CSSStyleSheet* const sheet : sheets_->ActiveStyleSheets()) {
      if (evaluator.Eval(sheet->MediaQueries())) {
        rule_sets_.push_back(sheet->Contents().EnsureRuleSet(evaluator));
        rule_sets.push_back(rule_sets_.back().get());
      }
    }
    layers_.emplace(rule_sets);
  }
  return {.rule_sets = rule_sets_,
          .tree_root = tree_root_.Get(),
          .layers = &*layers_};
}

}  // namespace mitto
