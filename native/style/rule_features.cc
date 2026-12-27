#include "mitto/style/rule_features.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "base/containers/adapters.h"
#include "base/strings/string_util.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/style_rule.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace mitto {

namespace {

using Match = CssSimpleSelector::Match;
using Pseudo = CssPseudoType;

template <typename Map, typename Key>
void Widen(Map& map, const Key& key, StyleReach reach) {
  StyleReach& known = map[typename Map::key_type(key)];
  known = std::max(known, reach);
}

template <typename Map, typename Key>
StyleReach Find(const Map& map, const Key& key) {
  const auto found = map.find(key);
  return found == map.end() ? StyleReach::kNone : found->second;
}

// Whether what stands before the pseudo-element in a compound is about an
// element around the one that it matches.
bool IsInsideOfWhatIsBefore(const CssSimpleSelector& selector) {
  return selector.match == Match::kPseudoElement &&
         (selector.pseudo_type == Pseudo::kSlotted ||
          selector.pseudo_type == Pseudo::kPart);
}

}  // namespace

RuleFeatures::RuleFeatures() = default;

RuleFeatures& RuleFeatures::operator=(RuleFeatures&&) = default;

RuleFeatures::~RuleFeatures() = default;

void RuleFeatures::AddSelector(const CssComplexSelector& selector) {
  AddComplex(selector, StyleReach::kElement, lists_);
}

void RuleFeatures::AddScope(const StyleRuleScope& scope) {
  if (scope.Start()) {
    AddList(*scope.Start(), StyleReach::kDescendants, lists_);
  }
  if (scope.Limit()) {
    AddList(*scope.Limit(), StyleReach::kDescendants, lists_);
  }
}

void RuleFeatures::DoneAdding() {
  lists_ = {};
}

void RuleFeatures::Add(const RuleFeatures& other) {
  AddWithoutStructure(other);
  asks_for_siblings_before_ |= other.asks_for_siblings_before_;
  asks_for_siblings_after_ |= other.asks_for_siblings_after_;
  asks_for_relatives_ |= other.asks_for_relatives_;
  asks_for_containers_ |= other.asks_for_containers_;
}

void RuleFeatures::AddWithoutStructure(const RuleFeatures& other) {
  for (const auto& [id, reach] : other.ids_) {
    Widen(ids_, id, reach);
  }
  for (const auto& [name, reach] : other.classes_) {
    Widen(classes_, name, reach);
  }
  for (const auto& [name, reach] : other.attributes_) {
    Widen(attributes_, name, reach);
  }
  for (const auto& [type, reach] : other.pseudo_classes_) {
    Widen(pseudo_classes_, type, reach);
  }
}

StyleReach RuleFeatures::OfId(std::u16string_view id) const {
  return Find(ids_, id);
}

StyleReach RuleFeatures::OfClass(std::u16string_view name) const {
  return Find(classes_, name);
}

StyleReach RuleFeatures::OfAttribute(std::u16string_view local_name) const {
  return Find(attributes_, base::ToLowerASCII(local_name));
}

StyleReach RuleFeatures::OfPseudoClass(CssPseudoType type) const {
  return Find(pseudo_classes_, type);
}

void RuleFeatures::AddComplex(const CssComplexSelector& selector,
                              StyleReach reach,
                              ReachByList& lists) {
  for (const CssCompoundSelector& compound :
       base::Reversed(selector.compounds)) {
    for (const CssSimpleSelector& simple : base::Reversed(compound.simples)) {
      AddSimple(simple, reach, lists);
      if (IsInsideOfWhatIsBefore(simple)) {
        reach = std::max(reach, StyleReach::kDescendants);
      }
    }
    switch (compound.relation) {
      case CssRelation::kNone:
        break;
      case CssRelation::kDescendant:
      case CssRelation::kChild:
        reach = std::max(reach, StyleReach::kDescendants);
        break;
      case CssRelation::kDirectAdjacent:
      case CssRelation::kIndirectAdjacent:
        reach = std::max(reach, StyleReach::kSiblings);
        asks_for_siblings_before_ = true;
        break;
      // In :has(), whose own reach is the widest.
      case CssRelation::kRelativeDescendant:
      case CssRelation::kRelativeChild:
      case CssRelation::kRelativeDirectAdjacent:
      case CssRelation::kRelativeIndirectAdjacent:
        break;
    }
  }
}

void RuleFeatures::AddList(const CssSelectorList& list,
                           StyleReach reach,
                           ReachByList& lists) {
  StyleReach& known = lists[&list];
  if (known >= reach) {
    return;
  }
  known = reach;
  for (const CssComplexSelector& selector : list.complexes) {
    AddComplex(selector, reach, lists);
  }
}

void RuleFeatures::AddSimple(const CssSimpleSelector& selector,
                             StyleReach reach,
                             ReachByList& lists) {
  switch (selector.match) {
    case Match::kTag:
      return;
    case Match::kId:
      Widen(ids_, selector.name, reach);
      return;
    case Match::kClass:
      Widen(classes_, selector.name, reach);
      return;
    case Match::kAttributeSet:
    case Match::kAttributeExact:
    case Match::kAttributeList:
    case Match::kAttributeHyphen:
    case Match::kAttributeBegin:
    case Match::kAttributeEnd:
    case Match::kAttributeContain:
      Widen(attributes_, base::ToLowerASCII(selector.name), reach);
      return;
    case Match::kPseudoClass:
    case Match::kPseudoElement:
      break;
  }

  Widen(pseudo_classes_, selector.pseudo_type, reach);
  StyleReach reach_of_list = reach;
  switch (selector.pseudo_type) {
    case Pseudo::kFirstChild:
    case Pseudo::kFirstOfType:
    case Pseudo::kNthOfType:
      asks_for_siblings_before_ = true;
      break;
    case Pseudo::kLastChild:
    case Pseudo::kLastOfType:
    case Pseudo::kNthLastOfType:
      asks_for_siblings_after_ = true;
      break;
    case Pseudo::kOnlyChild:
    case Pseudo::kOnlyOfType:
      asks_for_siblings_before_ = true;
      asks_for_siblings_after_ = true;
      break;
    // These count the siblings that the list matches.
    case Pseudo::kNthChild:
      asks_for_siblings_before_ = true;
      reach_of_list = std::max(reach, StyleReach::kSiblings);
      break;
    case Pseudo::kNthLastChild:
      asks_for_siblings_after_ = true;
      reach_of_list = std::max(reach, StyleReach::kSiblings);
      break;
    case Pseudo::kHas:
      asks_for_relatives_ = true;
      reach_of_list = StyleReach::kDocument;
      break;
    case Pseudo::kHostContext:
      reach_of_list = std::max(reach, StyleReach::kDescendants);
      break;
    default:
      break;
  }
  if (selector.selector_list) {
    AddList(*selector.selector_list, reach_of_list, lists);
  }
}

}  // namespace mitto
