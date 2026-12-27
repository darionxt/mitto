// What the selectors of style rules ask about, and how far the answer to each
// reaches: which elements may have another style once an element gets or loses
// a class, for example.
//
// Blink keeps sets of the features to look for below and beside the element,
// its invalidation sets, and renews the style of those elements alone. This
// names the part of the tree that can be concerned, and the style of all in it
// is renewed, which gives the same styles for more work.

#ifndef MITTO_STYLE_RULE_FEATURES_H_
#define MITTO_STYLE_RULE_FEATURES_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/css/css_selector.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace mitto {

class StyleRuleScope;

// From the least to the most. Each takes in those before it.
enum class StyleReach : uint8_t {
  kNone,
  // The element.
  kElement,
  // What is in it, in the flat tree.
  kDescendants,
  // All that is in its parent.
  kSiblings,
  // All elements of the document.
  kDocument,
};

class RuleFeatures {
 public:
  RuleFeatures();
  RuleFeatures(const RuleFeatures&) = delete;
  RuleFeatures& operator=(const RuleFeatures&) = delete;
  RuleFeatures& operator=(RuleFeatures&&);
  ~RuleFeatures();

  // The lists in the selectors stay as they are until DoneAdding(), as those
  // of the rules of a rule set do while it reads them.
  void AddSelector(const CssComplexSelector& selector);
  // What says which elements the rules in the scope are for.
  void AddScope(const StyleRuleScope& scope);
  // The sheet has a rule in an @container.
  void AddContainer() { asks_for_containers_ = true; }
  // Forgets the lists that it has read, which only adding needs.
  void DoneAdding();
  void Add(const RuleFeatures& other);
  // The same without what `other` asks of siblings, by :has() and of
  // containers.
  void AddWithoutStructure(const RuleFeatures& other);

  // How far a change reaches of whether the element has the ID or the class, of
  // the attribute, or of whether the pseudo-class matches. IDs and classes are
  // as the selectors have them, in lower case in quirks mode.
  StyleReach OfId(std::u16string_view id) const;
  StyleReach OfClass(std::u16string_view name) const;
  StyleReach OfAttribute(std::u16string_view local_name) const;
  StyleReach OfPseudoClass(CssPseudoType type) const;
  // Whether a style may depend on the siblings before an element, or on those
  // after it.
  bool AskForSiblingsBefore() const { return asks_for_siblings_before_; }
  bool AskForSiblingsAfter() const { return asks_for_siblings_after_; }
  // Whether it may depend on what is in an element or after it, by :has().
  bool AskForRelatives() const { return asks_for_relatives_; }
  // Whether it may depend on a container.
  bool AskForContainers() const { return asks_for_containers_; }

 private:
  using ReachByName = absl::flat_hash_map<std::u16string, StyleReach>;
  // The lists that are done, each with the widest reach that it was read with.
  // Each & in a nested rule stands for the same list of the rule around it.
  using ReachByList = absl::flat_hash_map<const CssSelectorList*, StyleReach>;

  // `reach` is how far the element reaches that the selector ends at.
  void AddComplex(const CssComplexSelector& selector,
                  StyleReach reach,
                  ReachByList& lists);
  void AddList(const CssSelectorList& list,
               StyleReach reach,
               ReachByList& lists);
  void AddSimple(const CssSimpleSelector& selector,
                 StyleReach reach,
                 ReachByList& lists);

  ReachByName ids_;
  ReachByName classes_;
  // By the local name in lower case.
  ReachByName attributes_;
  absl::flat_hash_map<CssPseudoType, StyleReach> pseudo_classes_;
  // Each list is read once for all selectors at each reach, as all those of a
  // rule nested in another may name the list of the other's selectors.
  ReachByList lists_;
  bool asks_for_siblings_before_ = false;
  bool asks_for_siblings_after_ = false;
  bool asks_for_relatives_ = false;
  bool asks_for_containers_ = false;
};

}  // namespace mitto

#endif  // MITTO_STYLE_RULE_FEATURES_H_
