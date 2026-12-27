// Copyright 2014 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of ComputedStyle and its builder, which are Blink's where they need
// no document, with more for the setters that do more than to set a field.
//
// Upstream: third_party/blink/renderer/core/style/computed_style_test.cc
// Upstream: third_party/blink/renderer/core/style/computed_style_constants_test.cc

#include "mitto/style/computed_style.h"

#include <stdint.h>

#include <initializer_list>
#include <limits>
#include <set>
#include <string>
#include <string_view>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/color.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/font_table.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_font.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using StylePtr = scoped_refptr<const ComputedStyle>;

// Builds a style from the initial one, which `set` changes.
template <typename Set>
StylePtr Build(Set set) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  set(builder);
  return builder.BuildStyle();
}

// The style of a child of `parent` that no rule matches.
StylePtr BuildChild(const ComputedStyle& parent) {
  return ComputedStyleBuilder(ComputedStyle::Initial(), parent).BuildStyle();
}

scoped_refptr<const CssVariableData> CreateVariableData(
    std::u16string_view text) {
  return CssVariableData::Create(text, false, false, false);
}

PseudoIdFlags FlagsOf(std::initializer_list<PseudoId> pseudo_ids) {
  PseudoIdFlags flags;
  for (const PseudoId pseudo_id : pseudo_ids) {
    flags.Set(pseudo_id);
  }
  return flags;
}

void ExpectFlags(const PseudoIdFlags& flags, const std::set<int>& expected) {
  for (int i = kFirstPublicPseudoId; i <= kLastTrackedPublicPseudoId; ++i) {
    EXPECT_EQ(expected.contains(i), flags.Has(static_cast<PseudoId>(i)));
  }
}

}  // namespace

TEST(ComputedStyleTest, InitialValues) {
  const ComputedStyle& initial = ComputedStyle::Initial();
  EXPECT_EQ(initial.Display(), EDisplay::kInline);
  EXPECT_EQ(initial.GetPosition(), EPosition::kStatic);
  EXPECT_TRUE(initial.Width().IsAuto());
  EXPECT_TRUE(initial.MaxWidth().IsNone());
  EXPECT_TRUE(initial.MarginTop() == Length::Fixed(0));
  EXPECT_FALSE(initial.MayHaveMargin());
  EXPECT_EQ(initial.SpecifiedBorderTopWidth(), 3);
  EXPECT_EQ(initial.BorderTopWidth(), 0);
  EXPECT_TRUE(initial.HasAutoZIndex());
  EXPECT_TRUE(initial.HasAutoColumnCount());
  EXPECT_EQ(initial.Opacity(), 1.0f);
  EXPECT_EQ(initial.EffectiveZoom(), 1.0f);
  EXPECT_EQ(initial.Orphans(), 2);
  EXPECT_TRUE(initial.Color() == StyleColor(Color::kBlack));
  EXPECT_TRUE(initial.BorderTopColor().IsCurrentColor());
  EXPECT_EQ(initial.VerticalAlign(), EVerticalAlign::kBaseline);
  EXPECT_TRUE(initial.GetFontDescription() ==
              StyleFont::Initial()->GetFontDescription());
}

TEST(ComputedStyleTest, Equality) {
  EXPECT_TRUE(ComputedStyle::Initial() == *Build([](ComputedStyleBuilder&) {}));

  const auto wide = [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(10));
  };
  EXPECT_TRUE(*Build(wide) == *Build(wide));
  EXPECT_FALSE(*Build(wide) == ComputedStyle::Initial());

  // An inherited field, one of the style itself and a custom property.
  EXPECT_FALSE(*Build([](ComputedStyleBuilder& builder) {
    builder.SetTextIndent(Length::Fixed(10));
  }) == ComputedStyle::Initial());
  EXPECT_FALSE(*Build([](ComputedStyleBuilder& builder) {
    builder.SetDisplay(EDisplay::kBlock);
  }) == ComputedStyle::Initial());
  EXPECT_FALSE(*Build([](ComputedStyleBuilder& builder) {
    builder.SetVariableData(u"--x", CreateVariableData(u"a"), true);
  }) == ComputedStyle::Initial());
}

TEST(ComputedStyleTest, Inheritance) {
  const StylePtr parent = Build([](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(10));
    builder.SetDisplay(EDisplay::kFlex);
    builder.SetVisibility(EVisibility::kHidden);
    builder.SetTextIndent(Length::Fixed(20));
    builder.SetVariableData(u"--a", CreateVariableData(u"inherited"), true);
    builder.SetVariableData(u"--b", CreateVariableData(u"own"), false);
  });
  const StylePtr child = BuildChild(*parent);
  EXPECT_TRUE(child->Width().IsAuto());
  EXPECT_EQ(child->Display(), EDisplay::kInline);
  EXPECT_EQ(child->Visibility(), EVisibility::kHidden);
  EXPECT_TRUE(child->TextIndent() == Length::Fixed(20));
  ASSERT_TRUE(child->GetVariableData(u"--a"));
  EXPECT_EQ(child->GetVariableData(u"--a")->OriginalText(), u"inherited");
  EXPECT_FALSE(child->GetVariableData(u"--b"));
  EXPECT_EQ(parent->GetVariableData(u"--b")->OriginalText(), u"own");
}

// A child that sets what it has inherited goes on to share it.
TEST(ComputedStyleTest, UnchangedVariablesAreShared) {
  const StylePtr parent = Build([](ComputedStyleBuilder& builder) {
    builder.SetVariableData(u"--a", CreateVariableData(u"a"), true);
    builder.SetVariableData(u"--b", nullptr, true);
  });
  const auto child_with = [&](std::u16string_view name,
                              scoped_refptr<const CssVariableData> data) {
    ComputedStyleBuilder builder(ComputedStyle::Initial(), *parent);
    builder.SetVariableData(name, std::move(data), true);
    return builder.BuildStyle();
  };
  const auto shares = [&](const StylePtr& child) {
    return &child->InheritedVariables() == &parent->InheritedVariables();
  };
  EXPECT_TRUE(shares(child_with(u"--a", CreateVariableData(u"a"))));
  EXPECT_TRUE(shares(child_with(u"--b", nullptr)));
  EXPECT_FALSE(shares(child_with(u"--a", CreateVariableData(u"b"))));
  EXPECT_FALSE(shares(child_with(u"--a", nullptr)));
  const StylePtr tainted = child_with(
      u"--a", CssVariableData::Create(u"a", /*is_animation_tainted=*/true,
                                      /*is_attr_tainted=*/false,
                                      /*has_references=*/false));
  EXPECT_FALSE(shares(tainted));
  EXPECT_TRUE(tainted->GetVariableData(u"--a")->IsAnimationTainted());

  // A property that is invalid differs from one that is not set.
  const StylePtr invalid = child_with(u"--c", nullptr);
  EXPECT_FALSE(shares(invalid));
  EXPECT_TRUE(invalid->InheritedVariables().GetData(u"--c").has_value());
}

// What the children of one style raise in it, no other style takes from it.
TEST(ComputedStyleTest, FlagsOfChildrenAreNotPassedOn) {
  const StylePtr style = Build([](ComputedStyleBuilder& builder) {});
  style->SetChildHasExplicitInheritance();
  EXPECT_TRUE(style->ChildHasExplicitInheritance());
  EXPECT_FALSE(ComputedStyleBuilder(*style, *style)
                   .BuildStyle()
                   ->ChildHasExplicitInheritance());

  // So does a flag of a group that the child shares with another style.
  const StylePtr highlighted = Build([](ComputedStyleBuilder& builder) {
    builder.SetHasNonUaHighlightPseudoStyles(true);
  });
  const StylePtr child =
      ComputedStyleBuilder(*highlighted, *highlighted).BuildStyle();
  EXPECT_FALSE(child->HasNonUaHighlightPseudoStyles());
  EXPECT_TRUE(highlighted->HasNonUaHighlightPseudoStyles());
}

TEST(ComputedStyleTest, InheritanceOfUserModifyAndUserSelect) {
  const StylePtr parent = Build([](ComputedStyleBuilder& builder) {
    builder.SetUserModify(EUserModify::kReadWrite);
    builder.SetUserSelect(EUserSelect::kContain);
  });
  EXPECT_EQ(BuildChild(*parent)->UserModify(), EUserModify::kReadWrite);
  EXPECT_EQ(BuildChild(*parent)->UserSelect(), EUserSelect::kAuto);

  const StylePtr in_shadow_tree =
      ComputedStyleBuilder(ComputedStyle::Initial(), *parent,
                           ComputedStyleBuilder::ShadowBoundary::kCrossed)
          .BuildStyle();
  EXPECT_EQ(in_shadow_tree->UserModify(), EUserModify::kReadOnly);
}

TEST(ComputedStyleTest, UsedUserModify) {
  EXPECT_EQ(ComputedStyle::Initial().UsedUserModify(), EUserModify::kReadOnly);
  const StylePtr editable = Build([](ComputedStyleBuilder& builder) {
    builder.SetUserModify(EUserModify::kReadWrite);
  });
  EXPECT_EQ(editable->UsedUserModify(), EUserModify::kReadWrite);

  // An inert element is read-only, whatever user-modify says.
  for (const bool html : {true, false}) {
    const StylePtr inert = Build([html](ComputedStyleBuilder& builder) {
      if (html) {
        builder.SetIsHTMLInert(true);
      } else {
        builder.SetIsCSSInert(true);
      }
      builder.SetUserModify(EUserModify::kReadWrite);
    });
    EXPECT_EQ(inert->UsedUserModify(), EUserModify::kReadOnly);
  }
}

// A style and what is built from it share their fields until one changes.
TEST(ComputedStyleTest, CopyOnWrite) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetWidth(Length::Fixed(1));
  const StylePtr first = builder.BuildStyle();
  builder.SetWidth(Length::Fixed(2));
  builder.SetTextIndent(Length::Fixed(3));
  const StylePtr second = builder.BuildStyle();

  EXPECT_TRUE(first->Width() == Length::Fixed(1));
  EXPECT_TRUE(first->TextIndent() == Length::Fixed(0));
  EXPECT_TRUE(second->Width() == Length::Fixed(2));
  EXPECT_TRUE(second->TextIndent() == Length::Fixed(3));
  EXPECT_TRUE(ComputedStyle::Initial().Width().IsAuto());
}

TEST(ComputedStyleTest, StyleWithoutItsAnimations) {
  const StylePtr base = Build([](auto& builder) { builder.SetOpacity(0.5f); });
  EXPECT_TRUE(&base->BaseStyleOrThis() == base.get());
  const StylePtr animated = Build([&base](auto& builder) {
    builder.SetOpacity(0.7f);
    builder.SetBaseStyle(base);
  });
  EXPECT_TRUE(&animated->BaseStyleOrThis() == base.get());
  // No value of the style.
  EXPECT_TRUE(*animated ==
              *Build([](auto& builder) { builder.SetOpacity(0.7f); }));
  const StylePtr copy = ComputedStyleBuilder(*animated).BuildStyle();
  EXPECT_TRUE(&copy->BaseStyleOrThis() == copy.get());
}

TEST(ComputedStyleTest, BasicBuilder) {
  const ComputedStyle& original = ComputedStyle::Initial();
  const Length left = Length::Fixed(1);
  const Length right = Length::Fixed(2);

  ComputedStyleBuilder builder(original);
  builder.SetScrollPaddingLeft(left);
  builder.SetScrollPaddingRight(right);
  const StylePtr style = builder.BuildStyle();

  EXPECT_FALSE(left == original.ScrollPaddingLeft());
  EXPECT_FALSE(right == original.ScrollPaddingRight());
  EXPECT_TRUE(left == style->ScrollPaddingLeft());
  EXPECT_TRUE(right == style->ScrollPaddingRight());
}

TEST(ComputedStyleTest, BuilderClampsValues) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetOpacity(2);
  EXPECT_EQ(builder.Opacity(), 1.0f);
  builder.SetOpacity(-1);
  EXPECT_EQ(builder.Opacity(), 0.0f);
  builder.SetShapeImageThreshold(1.5);
  EXPECT_EQ(builder.ShapeImageThreshold(), 1.0f);
  builder.SetOrphans(0);
  EXPECT_EQ(builder.Orphans(), 1);
  builder.SetWidows(-3);
  EXPECT_EQ(builder.Widows(), 1);
  builder.SetColumnCount(0);
  EXPECT_EQ(builder.ColumnCount(), 1);
  EXPECT_FALSE(builder.HasAutoColumnCount());
  builder.SetBoxOrdinalGroup(std::numeric_limits<unsigned>::max());
  EXPECT_EQ(builder.BoxOrdinalGroup(),
            std::numeric_limits<unsigned>::max() - 1);
  EXPECT_TRUE(builder.SetEffectiveZoom(1e9f));
  EXPECT_EQ(builder.EffectiveZoom(), 1e6f);
  EXPECT_FALSE(builder.SetEffectiveZoom(2e9f));
}

TEST(ComputedStyleTest, BuilderSetsAuto) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetZIndex(5);
  EXPECT_FALSE(builder.HasAutoZIndex());
  EXPECT_EQ(builder.ZIndex(), 5);
  builder.SetHasAutoZIndex();
  EXPECT_TRUE(builder.HasAutoZIndex());
  EXPECT_EQ(builder.ZIndex(), 0);

  builder.SetClip(LengthBox(Length::Fixed(1), Length::Auto(), Length::Auto(),
                            Length::Auto()));
  EXPECT_FALSE(builder.HasAutoClip());
  builder.SetHasAutoClip();
  EXPECT_TRUE(builder.HasAutoClip());

  builder.SetColumnWidth(7);
  EXPECT_FALSE(builder.HasAutoColumnWidth());
  builder.SetHasAutoColumnWidth();
  EXPECT_TRUE(builder.HasAutoColumnWidth());
  // All that was set is back to its initial value.
  EXPECT_TRUE(*builder.BuildStyle() == ComputedStyle::Initial());
}

TEST(ComputedStyleTest, MayHaveMarginAndPadding) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetMarginLeft(Length::Fixed(0));
  EXPECT_FALSE(builder.MayHaveMargin());
  builder.SetMarginLeft(Length::Auto());
  EXPECT_TRUE(builder.MayHaveMargin());
  builder.SetPaddingTop(Length::Percent(0));
  EXPECT_FALSE(builder.MayHavePadding());
  builder.SetPaddingTop(Length::Percent(10));
  EXPECT_TRUE(builder.MayHavePadding());
}

TEST(ComputedStyleTest, VerticalAlign) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetVerticalAlign(EVerticalAlign::kMiddle);
  EXPECT_EQ(builder.VerticalAlign(), EVerticalAlign::kMiddle);
  builder.SetVerticalAlignLength(Length::Fixed(4));
  EXPECT_EQ(builder.VerticalAlign(), EVerticalAlign::kLength);
  EXPECT_TRUE(builder.GetVerticalAlignLength() == Length::Fixed(4));
}

TEST(ComputedStyleTest, CurrentColor) {
  const StylePtr style = Build([](ComputedStyleBuilder& builder) {
    builder.SetColor(StyleColor(Color(1, 2, 3)));
  });
  EXPECT_TRUE(style->GetCurrentColor() == Color(1, 2, 3));
  EXPECT_TRUE(style->ResolvedColor(style->BorderTopColor()) == Color(1, 2, 3));
  EXPECT_TRUE(style->ResolvedColor(StyleColor(Color(4, 5, 6))) ==
              Color(4, 5, 6));
}

TEST(ComputedStyleTest, TrackedPseudoStyle) {
  for (int i = kFirstPublicPseudoId; i <= kLastTrackedPublicPseudoId; ++i) {
    const auto pseudo_id = static_cast<PseudoId>(i);
    const StylePtr style = Build([pseudo_id](ComputedStyleBuilder& builder) {
      builder.SetPseudoElementStyles(FlagsOf({pseudo_id}).bits());
    });
    EXPECT_TRUE(style->HasPseudoElementStyle(pseudo_id));
    EXPECT_FALSE(ComputedStyle::Initial().HasPseudoElementStyle(pseudo_id));
  }
}

TEST(ComputedStyleTest, BorderWidth) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetBorderBottomWidth(5);
  EXPECT_EQ(builder.BuildStyle()->BorderBottomWidth(), 0);
  builder.SetBorderBottomStyle(EBorderStyle::kSolid);
  EXPECT_EQ(builder.BuildStyle()->BorderBottomWidth(), 5);
}

TEST(ComputedStyleTest, BorderStyle) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetBorderTopWidth(1);
  builder.SetBorderRightWidth(1);
  builder.SetBorderBottomWidth(1);
  builder.SetBorderLeftWidth(1);
  EXPECT_FALSE(builder.HasBorder());

  for (const EBorderStyle none : {EBorderStyle::kHidden, EBorderStyle::kNone}) {
    builder.SetBorderTopStyle(EBorderStyle::kSolid);
    builder.SetBorderRightStyle(EBorderStyle::kSolid);
    builder.SetBorderBottomStyle(EBorderStyle::kSolid);
    builder.SetBorderLeftStyle(EBorderStyle::kSolid);
    EXPECT_EQ(builder.BorderTopWidth(), 1);
    EXPECT_EQ(builder.BorderRightWidth(), 1);
    EXPECT_EQ(builder.BorderBottomWidth(), 1);
    EXPECT_EQ(builder.BorderLeftWidth(), 1);

    builder.SetBorderTopStyle(none);
    EXPECT_EQ(builder.BorderTopWidth(), 0);
    EXPECT_TRUE(builder.HasBorder());
    builder.SetBorderRightStyle(none);
    EXPECT_EQ(builder.BorderRightWidth(), 0);
    EXPECT_TRUE(builder.HasBorder());
    builder.SetBorderBottomStyle(none);
    EXPECT_EQ(builder.BorderBottomWidth(), 0);
    EXPECT_TRUE(builder.HasBorder());
    builder.SetBorderLeftStyle(none);
    EXPECT_EQ(builder.BorderLeftWidth(), 0);
    EXPECT_FALSE(builder.HasBorder());
  }
}

TEST(ComputedStyleTest, CustomPropertiesEqual_Values) {
  const auto with = [](double pixels) {
    return Build([pixels](ComputedStyleBuilder& builder) {
      builder.SetVariableValue(
          u"--x", CssNumericLiteralValue::Create(pixels, CssUnit::kPixels),
          false);
    });
  };
  EXPECT_TRUE(*with(1) == *with(1));
  EXPECT_FALSE(*with(1) == *with(2));
  EXPECT_EQ(with(1)->GetVariableValue(u"--x")->CssText(), u"1px");
}

TEST(ComputedStyleTest, CustomPropertiesEqual_Data) {
  const auto with = [](std::u16string_view text) {
    return Build([text](ComputedStyleBuilder& builder) {
      builder.SetVariableData(u"--x", CreateVariableData(text), false);
    });
  };
  EXPECT_TRUE(*with(u"foo") == *with(u"foo"));
  EXPECT_FALSE(*with(u"foo") == *with(u"bar"));
}

TEST(ComputedStyleTest, SvgStyleShouldCompareValue) {
  // A style that sets a field of SVG's to the value it has is no other style.
  const ComputedStyle& initial = ComputedStyle::Initial();
  EXPECT_TRUE(*Build([&initial](ComputedStyleBuilder& builder) {
    builder.SetStrokeOpacity(initial.StrokeOpacity());
    builder.SetStrokeMiterLimit(initial.StrokeMiterLimit());
    builder.SetStrokeDashOffset(initial.StrokeDashOffset());
    builder.SetFloodColor(initial.FloodColor());
    builder.SetFloodOpacity(initial.FloodOpacity());
    builder.SetLightingColor(initial.LightingColor());
    builder.SetBaselineShift(initial.BaselineShift());
  }) == initial);
}

TEST(ComputedStyleTest, SingleAxisScrollContainers) {
  const auto overflow = [](EOverflow x, EOverflow y) {
    return Build([x, y](ComputedStyleBuilder& builder) {
      builder.SetOverflowX(x);
      builder.SetOverflowY(y);
    });
  };
  EXPECT_TRUE(
      overflow(EOverflow::kClip, EOverflow::kScroll)->IsScrollContainer());
  EXPECT_TRUE(
      overflow(EOverflow::kHidden, EOverflow::kClip)->IsScrollContainer());
  EXPECT_FALSE(
      overflow(EOverflow::kClip, EOverflow::kVisible)->IsScrollContainer());
  EXPECT_TRUE(ComputedStyle::Initial().IsOverflowVisibleAlongBothAxes());
}

TEST(ComputedStyleTest, Preserve3dForceStackingContext) {
  const StylePtr style = Build([](ComputedStyleBuilder& builder) {
    builder.SetTransformStyle3D(ETransformStyle3D::kPreserve3d);
    builder.SetOverflowX(EOverflow::kHidden);
    builder.SetOverflowY(EOverflow::kHidden);
  });
  EXPECT_EQ(ETransformStyle3D::kFlat, style->UsedTransformStyle3D());
  EXPECT_TRUE(style->IsStackingContextWithoutContainment());
}

TEST(ComputedStyleTest, ForcesStackingContext) {
  const StylePtr style = Build([](ComputedStyleBuilder& builder) {
    builder.SetForcesStackingContext(true);
  });
  EXPECT_TRUE(style->IsStackingContextWithoutContainment());
}

TEST(ComputedStyleTest, LayoutContainmentStackingContext) {
  EXPECT_FALSE(ComputedStyle::Initial().IsStackingContextWithoutContainment());

  const StylePtr style = Build([](ComputedStyleBuilder& builder) {
    builder.SetContain(kContainsLayout);
  });
  // Containment doesn't change IsStackingContextWithoutContainment
  EXPECT_FALSE(style->IsStackingContextWithoutContainment());
}

TEST(ComputedStyleTest, IsStackingContextWithoutContainmentAfterClone) {
  const StylePtr style1 = Build([](ComputedStyleBuilder& builder) {
    builder.SetForcesStackingContext(true);
  });
  EXPECT_TRUE(style1->IsStackingContextWithoutContainment());

  const StylePtr style2 = ComputedStyleBuilder(*style1).BuildStyle();
  EXPECT_TRUE(style2->IsStackingContextWithoutContainment());

  // Verify that the value for IsStackingContextWithoutContainment isn't copied
  // from `style1`.
  ComputedStyleBuilder builder3(*style1);
  builder3.SetForcesStackingContext(false);
  EXPECT_FALSE(builder3.BuildStyle()->IsStackingContextWithoutContainment());
}

// The positions and effects that make a stacking context of their own, and
// one that does not.
TEST(ComputedStyleTest, StackingContextsWithoutContainment) {
  for (const EPosition position : {EPosition::kFixed, EPosition::kSticky}) {
    const StylePtr style = Build([position](ComputedStyleBuilder& builder) {
      builder.SetPosition(position);
    });
    EXPECT_TRUE(style->IsStackingContextWithoutContainment());
  }
  const StylePtr relative = Build([](ComputedStyleBuilder& builder) {
    builder.SetPosition(EPosition::kRelative);
  });
  EXPECT_FALSE(relative->IsStackingContextWithoutContainment());
  const StylePtr translucent =
      Build([](ComputedStyleBuilder& builder) { builder.SetOpacity(0.5); });
  EXPECT_TRUE(translucent->IsStackingContextWithoutContainment());
  const StylePtr perspective =
      Build([](ComputedStyleBuilder& builder) { builder.SetPerspective(100); });
  EXPECT_TRUE(perspective->IsStackingContextWithoutContainment());
}

// What takes pointer events and what may be resized.
TEST(ComputedStyleTest, InertnessPointerEventsAndResize) {
  const ComputedStyle& initial = ComputedStyle::Initial();
  EXPECT_FALSE(initial.IsInert());
  EXPECT_EQ(initial.UsedPointerEvents(), EPointerEvents::kAuto);
  EXPECT_FALSE(initial.HasResize());

  const StylePtr none = Build([](ComputedStyleBuilder& builder) {
    builder.SetPointerEvents(EPointerEvents::kNone);
  });
  EXPECT_FALSE(none->IsInert());
  EXPECT_EQ(none->UsedPointerEvents(), EPointerEvents::kNone);

  // An inert element takes none, whatever pointer-events says.
  for (const bool html : {true, false}) {
    const StylePtr inert = Build([html](ComputedStyleBuilder& builder) {
      if (html) {
        builder.SetIsHTMLInert(true);
      } else {
        builder.SetIsCSSInert(true);
      }
      builder.SetPointerEvents(EPointerEvents::kAll);
    });
    EXPECT_TRUE(inert->IsInert());
    EXPECT_EQ(inert->UsedPointerEvents(), EPointerEvents::kNone);
  }

  const StylePtr resizable = Build(
      [](ComputedStyleBuilder& builder) { builder.SetResize(EResize::kBoth); });
  EXPECT_TRUE(resizable->HasResize());
  const StylePtr pseudo = Build([](ComputedStyleBuilder& builder) {
    builder.SetResize(EResize::kBoth);
    builder.SetStyleType(kPseudoIdBefore);
  });
  EXPECT_FALSE(pseudo->HasResize());
}

// A corner shape so close to a square that it has no curve.
TEST(ComputedStyleTest, DegenerateCornerShapes) {
  EXPECT_TRUE(Superellipse::Square().IsDegenerate());
  EXPECT_TRUE(
      Superellipse(Superellipse::kHighCurvatureThreshold).IsDegenerate());
  EXPECT_FALSE(Superellipse(15.9).IsDegenerate());
  EXPECT_FALSE(Superellipse::Round().IsDegenerate());
  EXPECT_FALSE(Superellipse::Notch().IsDegenerate());
}

TEST(ComputedStyleTest, GroupingPropertiesFlattenPreserve3d) {
  const StylePtr preserved = Build([](ComputedStyleBuilder& builder) {
    builder.SetTransformStyle3D(ETransformStyle3D::kPreserve3d);
  });
  EXPECT_TRUE(preserved->Preserves3D());
  EXPECT_FALSE(preserved->HasStackingGroupingProperty(false));
  EXPECT_TRUE(preserved->HasTransformRelatedProperty());
  EXPECT_FALSE(preserved->HasTransform());

  const StylePtr translucent = Build([](ComputedStyleBuilder& builder) {
    builder.SetTransformStyle3D(ETransformStyle3D::kPreserve3d);
    builder.SetOpacity(0.5);
  });
  EXPECT_FALSE(translucent->Preserves3D());
  EXPECT_TRUE(translucent->HasStackingGroupingProperty(false));
  EXPECT_TRUE(translucent->HasGroupingProperty(false));

  const ComputedStyle& initial = ComputedStyle::Initial();
  EXPECT_FALSE(initial.Preserves3D());
  EXPECT_FALSE(initial.HasTransformRelatedProperty());
  EXPECT_FALSE(initial.HasGroupingProperty(false));
  EXPECT_TRUE(initial.HasGroupingProperty(true));
}

TEST(ComputedStyleTest, ViewTransitionScopeUsedContainment) {
  const ComputedStyle& initial = ComputedStyle::Initial();
  EXPECT_EQ(initial.Contain(), unsigned{kContainsNone});
  EXPECT_FALSE(initial.ContainsLayout());
  EXPECT_FALSE(initial.ContainsSize());
  EXPECT_FALSE(initial.ContainsInlineSize());
  EXPECT_FALSE(initial.ContainsBlockSize());

  const StylePtr layout = Build([](ComputedStyleBuilder& builder) {
    builder.SetHasLayoutContainmentForViewTransitionScope(true);
  });
  // The computed value stays.
  EXPECT_EQ(layout->Contain(), unsigned{kContainsNone});
  EXPECT_TRUE(layout->ContainsLayout());
  EXPECT_FALSE(layout->ContainsSize());

  const StylePtr size = Build([](ComputedStyleBuilder& builder) {
    builder.SetHasSizeContainmentForViewTransitionScope(true);
  });
  EXPECT_EQ(size->Contain(), unsigned{kContainsNone});
  EXPECT_FALSE(size->ContainsLayout());
  EXPECT_TRUE(size->ContainsSize());
  EXPECT_TRUE(size->ContainsInlineSize());
  EXPECT_TRUE(size->ContainsBlockSize());
}

TEST(PseudoIdFlagsTest, DefaultConstructor) {
  const PseudoIdFlags flags;
  EXPECT_FALSE(flags.HasAny());
}

TEST(PseudoIdFlagsTest, Or) {
  PseudoIdFlags flags = FlagsOf({kPseudoIdBefore, kPseudoIdSelection});
  flags |= FlagsOf({kPseudoIdAfter, kPseudoIdSelection});
  ExpectFlags(flags, {kPseudoIdBefore, kPseudoIdAfter, kPseudoIdSelection});
}

TEST(PseudoIdFlagsTest, Set) {
  PseudoIdFlags flags;
  flags.Set(kPseudoIdBefore);
  flags.Set(kPseudoIdAfter);
  flags.Set(kPseudoIdSelection);
  EXPECT_TRUE(flags.HasAny());
  ExpectFlags(flags, {kPseudoIdBefore, kPseudoIdAfter, kPseudoIdSelection});
}

TEST(PseudoIdFlagsTest, Equality) {
  const PseudoIdFlags before = FlagsOf({kPseudoIdBefore});
  const PseudoIdFlags after = FlagsOf({kPseudoIdAfter});
  const PseudoIdFlags both = FlagsOf({kPseudoIdBefore, kPseudoIdAfter});
  EXPECT_TRUE(before == FlagsOf({kPseudoIdBefore}));
  EXPECT_FALSE(before == after);
  EXPECT_FALSE(before == both);
  EXPECT_FALSE(after == both);
}

TEST(ComputedStyleTest, LogicalSizesAndSides) {
  const auto set = [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(1));
    builder.SetHeight(Length::Fixed(2));
    builder.SetMinWidth(Length::Fixed(3));
    builder.SetMinHeight(Length::Fixed(4));
    builder.SetMaxWidth(Length::Fixed(5));
    builder.SetMaxHeight(Length::Fixed(6));
    builder.SetMarginTop(Length::Fixed(7));
    builder.SetMarginRight(Length::Fixed(8));
    builder.SetMarginBottom(Length::Fixed(9));
    builder.SetMarginLeft(Length::Fixed(10));
    builder.SetPaddingTop(Length::Fixed(11));
    builder.SetPaddingRight(Length::Fixed(12));
    builder.SetPaddingBottom(Length::Fixed(13));
    builder.SetPaddingLeft(Length::Fixed(14));
    builder.SetBorderTopStyle(EBorderStyle::kSolid);
    builder.SetBorderTopWidth(15);
  };
  const StylePtr horizontal = Build(set);
  EXPECT_TRUE(horizontal->LogicalWidth() == Length::Fixed(1));
  EXPECT_TRUE(horizontal->LogicalHeight() == Length::Fixed(2));
  EXPECT_TRUE(horizontal->LogicalMinWidth() == Length::Fixed(3));
  EXPECT_TRUE(horizontal->LogicalMaxHeight() == Length::Fixed(6));
  EXPECT_TRUE(horizontal->LogicalMargins().InlineStart() == Length::Fixed(10));
  EXPECT_TRUE(horizontal->LogicalPaddings().BlockEnd() == Length::Fixed(13));
  EXPECT_EQ(horizontal->LogicalBorderWidths().BlockStart(), 15);

  const StylePtr vertical = Build([&](ComputedStyleBuilder& builder) {
    set(builder);
    builder.SetWritingMode(WritingMode::kVerticalRl);
    builder.SetDirection(TextDirection::kRtl);
  });
  EXPECT_TRUE(vertical->LogicalWidth() == Length::Fixed(2));
  EXPECT_TRUE(vertical->LogicalHeight() == Length::Fixed(1));
  EXPECT_TRUE(vertical->LogicalMinHeight() == Length::Fixed(3));
  EXPECT_TRUE(vertical->LogicalMaxWidth() == Length::Fixed(6));
  EXPECT_TRUE(vertical->LogicalMargins().InlineStart() == Length::Fixed(9));
  EXPECT_TRUE(vertical->LogicalMargins().BlockStart() == Length::Fixed(8));
  EXPECT_TRUE(vertical->LogicalPaddings().BlockEnd() == Length::Fixed(14));
  EXPECT_EQ(vertical->LogicalBorderWidths().InlineEnd(), 15);
  // The margins by the container's writing mode.
  EXPECT_TRUE(vertical->LogicalMargins(horizontal->GetWritingDirection())
                  .InlineStart() == Length::Fixed(10));
}

TEST(ComputedStyleTest, ComputedLineHeightAsFixed) {
  EXPECT_EQ(Build([](ComputedStyleBuilder& builder) {
              builder.SetLineHeight(Length::Fixed(20.01));
            })->ComputedLineHeightAsFixed(),
            LayoutUnit::FromFloatRound(20.01f));
  // A percentage is of the font's size, and the initial font has none.
  EXPECT_EQ(Build([](ComputedStyleBuilder& builder) {
              builder.SetLineHeight(Length::Percent(150));
            })->ComputedLineHeightAsFixed(),
            LayoutUnit());
  fonts::FontCache cache(fonts::FontTable::Of(fonts::WindowsVersion::k11),
                         /*accept_languages=*/{});
  StyleFontDescription description;
  description.computed_size = 16;
  EXPECT_EQ(
      Build([&](ComputedStyleBuilder& builder) {
        builder.SetFont(base::MakeRefCounted<StyleFont>(description, cache));
        builder.SetLineHeight(Length::Percent(150));
      })->ComputedLineHeightAsFixed(),
      LayoutUnit(24));
}

// Not one of Blink's tests: the fonts' orientation, which text-orientation
// changes in vertical typographic modes alone.
TEST(ComputedStyleTest, FontOrientation) {
  using fonts::FontOrientation;
  static constexpr struct {
    WritingMode writing_mode;
    ETextOrientation text_orientation;
    FontOrientation orientation;
  } kCases[] = {
      {WritingMode::kHorizontalTb, ETextOrientation::kUpright,
       FontOrientation::kHorizontal},
      {WritingMode::kSidewaysRl, ETextOrientation::kUpright,
       FontOrientation::kHorizontal},
      {WritingMode::kSidewaysLr, ETextOrientation::kMixed,
       FontOrientation::kHorizontal},
      {WritingMode::kVerticalRl, ETextOrientation::kMixed,
       FontOrientation::kVerticalMixed},
      {WritingMode::kVerticalLr, ETextOrientation::kUpright,
       FontOrientation::kVerticalUpright},
      {WritingMode::kVerticalRl, ETextOrientation::kSideways,
       FontOrientation::kVerticalRotated},
  };
  fonts::FontCache cache(fonts::FontTable::Of(fonts::WindowsVersion::k11),
                         /*accept_languages=*/{});
  StyleFontDescription description;
  description.computed_size = 16;
  for (const auto& test_case : kCases) {
    ComputedStyleBuilder builder(ComputedStyle::Initial());
    builder.SetFont(base::MakeRefCounted<StyleFont>(description, cache));
    builder.SetWritingMode(test_case.writing_mode);
    builder.SetTextOrientation(test_case.text_orientation);
    EXPECT_EQ(builder.ComputeFontOrientation(), test_case.orientation);

    // UpdateFontOrientation() gives the font that orientation, and keeps the
    // font that has it.
    const StyleFont* const before = builder.GetFont();
    builder.UpdateFontOrientation();
    EXPECT_EQ(builder.GetFontDescription().orientation, test_case.orientation);
    EXPECT_EQ(builder.GetFont() == before,
              test_case.orientation == FontOrientation::kHorizontal);
    EXPECT_EQ(builder.GetFont()
                  ->GetFont()
                  .PrimaryFont()
                  .platform_data()
                  .Orientation(),
              test_case.orientation);
  }
}

}  // namespace mitto
