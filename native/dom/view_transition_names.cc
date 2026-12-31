// Copyright 2021 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/view_transition_names.h"

#include <optional>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/window.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_tree_id.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"

namespace mitto {

namespace {

// Walks the layers of a transition's scope.
class ParticipantFinder {
  CPPGC_STACK_ALLOCATED();

 public:
  ParticipantFinder(Document& document,
                    Element* scope,
                    ViewTransitionParticipants& participants)
      : document_(document),
        tree_root_(scope ? scope->TreeRoot() : static_cast<Node&>(document)),
        scope_(scope),
        participants_(participants) {}

  // AddTransitionElementsFromCSSRecursive().
  void AddFrom(const PaintLayer& root) {
    const LayoutBoxModelObject& object = root.GetLayoutObject();
    if (std::optional<ViewTransitionParticipant> participant =
            ParticipantOf(object)) {
      participants_.push_back(std::move(*participant));
    }
    if (object.ChildPaintBlockedByDisplayLock()) {
      return;
    }
    for (const cppgc::Member<PaintLayer>& child : root.ChildrenInPaintOrder()) {
      if (!HasContainmentBoundary(root, *child)) {
        AddFrom(*child);
      }
    }
  }

 private:
  std::optional<ViewTransitionParticipant> ParticipantOf(
      const LayoutBoxModelObject& object) const {
    const StyleViewTransitionName* const name =
        object.Style().ViewTransitionName();
    Element* const element = object.GetElement();
    if (!name || !element || IsFragmented(object)) {
      return std::nullopt;
    }
    // A name counts in the tree of its style sheet alone, which is not always
    // the element's, as for a ::part() rule. Those of the user agent's sheets
    // are of no tree and count in each.
    const StyleTreeId tree = name->Name().tree;
    if (name->IsMatchElement()
            ? &tree_root_ != &document_
            : !tree.is_null() && FindTreeRoot(tree, *element) != &tree_root_) {
      return std::nullopt;
    }
    ViewTransitionParticipant participant;
    participant.element = element;
    participant.name = name->Name().name;
    // GetDocumentScopedClassList()
    if (const StyleNameList* const classes =
            object.Style().ViewTransitionClass();
        classes && FindTreeRoot(classes->Tree(), *element) == &document_) {
      participant.classes = classes->Names();
    }
    return participant;
  }

  const Node* FindTreeRoot(StyleTreeId tree, const Element& element) const {
    return document_.GetStyleEngine()->FindTreeRoot(tree, element);
  }

  static bool IsFragmented(const LayoutBoxModelObject& object) {
    const auto* const box = DynamicTo<LayoutBox>(&object);
    return box && box->PhysicalFragmentCount() > 1;
  }

  // Whether the names in `child` are for another scope that is on the way from
  // `root` to it.
  bool HasContainmentBoundary(const PaintLayer& root,
                              const PaintLayer& child) const {
    const Node* const root_node = root.GetLayoutObject().GetNode();
    for (const Node* node = child.GetLayoutObject().GetNode();
         node && node != root_node; node = ParentOf(*node)) {
      if (!node->IsElementNode()) {
        continue;
      }
      const auto& element = static_cast<const Element&>(*node);
      const ComputedStyle* const style = element.LastComputedStyle().get();
      if (&element != scope_ && style &&
          style->ViewTransitionScope() == EViewTransitionScope::kAll) {
        return true;
      }
      if (element.GetPseudoId() == kPseudoIdFirstLetter) {
        // Its flat tree does not lead back to `root`.
        return true;
      }
    }
    return false;
  }

  static const Node* ParentOf(const Node& node) {
    if (node.IsElementNode() &&
        static_cast<const Element&>(node).GetPseudoId() != kPseudoIdNone) {
      return layout_tree_builder_traversal::ParentElement(
          static_cast<const Element&>(node));
    }
    return node.FlatTreeParent();
  }

  const Document& document_;
  const Node& tree_root_;
  Element* const scope_;
  ViewTransitionParticipants& participants_;
};

const PaintLayer* FindLayerOf(const PaintLayer& root,
                              const LayoutObject& object) {
  if (&root.GetLayoutObject() == &object) {
    return &root;
  }
  for (const PaintLayer* child = root.FirstChild(); child;
       child = child->NextSibling()) {
    if (const PaintLayer* const found = FindLayerOf(*child, object)) {
      return found;
    }
  }
  return nullptr;
}

void AddConsoleError(Document& document,
                     std::string_view text,
                     std::u16string_view name) {
  if (Window* const window = document.ExecutionContextWindow()) {
    window->AddConsoleMessage(ConsoleLevel::kError,
                              base::StrCat({text, base::UTF16ToUTF8(name)}));
  }
}

}  // namespace

ViewTransitionParticipant::ViewTransitionParticipant() = default;
ViewTransitionParticipant::ViewTransitionParticipant(
    const ViewTransitionParticipant&) = default;
ViewTransitionParticipant& ViewTransitionParticipant::operator=(
    const ViewTransitionParticipant&) = default;
ViewTransitionParticipant::~ViewTransitionParticipant() = default;

void ViewTransitionParticipant::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element);
}

ViewTransitionParticipants FindViewTransitionParticipants(Document& document,
                                                          Element* scope) {
  ViewTransitionParticipants participants;
  const LayoutView* const view = document.GetLayoutView();
  if (!view) {
    return participants;
  }
  const PaintLayer* layer = &view->HitTestLayers().RootLayer();
  if (scope) {
    const LayoutObject* const object = scope->GetLayoutObject();
    layer = object ? FindLayerOf(*layer, *object) : nullptr;
  }
  if (layer) {
    ParticipantFinder(document, scope, participants).AddFrom(*layer);
  }
  return participants;
}

bool CanTakePart(Document& document,
                 const ViewTransitionParticipants& participants) {
  if (!document.DocumentElement()) {
    return false;
  }
  absl::flat_hash_set<std::u16string_view> names;
  for (const ViewTransitionParticipant& participant : participants) {
    const std::u16string& name = participant.name;
    if (!name.empty() && !names.insert(name).second) {
      AddConsoleError(document,
                      "Unexpected duplicate view-transition-name: ", name);
      return false;
    }
    if (document.GetViewTransitions()->RunOfParticipant(*participant.element)) {
      AddConsoleError(
          document,
          "Element cannot participate in multiple transitions: ", name);
      return false;
    }
  }
  return true;
}

}  // namespace mitto
