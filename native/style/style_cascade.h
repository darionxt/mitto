// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Chooses the value of every property of an element among its declarations:
// https://drafts.csswg.org/css-cascade-5/
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.cc

#ifndef MITTO_STYLE_STYLE_CASCADE_H_
#define MITTO_STYLE_STYLE_CASCADE_H_

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_pending_substitution_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/style/cascade_map.h"
#include "mitto/style/cascade_priority.h"
#include "mitto/style/cascade_resolver.h"
#include "mitto/style/css_property_ref.h"
#include "mitto/style/css_token_sequence.h"
#include "mitto/style/match_result.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

// Applies the declarations of a MatchResult to the style of a state. The order
// matters, as lengths go by the font, and shorthands by the direction: first
// what decides which property a declaration is for, then the font, and then
// the rest. A var() applies the property that it names before the one it is in.
//
// Not here yet are animations, attr(), if(), inherit(), the functions of
// @function, registered custom properties, and the flips of @position-try.
class StyleCascade {
  STACK_ALLOCATED();

 public:
  // Both outlive the cascade.
  StyleCascade(const MatchResult& match_result, StyleResolverState& state);
  StyleCascade(const StyleCascade&) = delete;
  StyleCascade& operator=(const StyleCascade&) = delete;
  ~StyleCascade();

  // Sets every property that has a declaration. The state's style must be as
  // it was made.
  void Apply();

 private:
  using Value = scoped_refptr<const CssValue>;

  void Collect();
  // The widths that snap to the pixels of the screen, and other lengths that
  // an element with another zoom than its parent cannot just inherit.
  void AddExplicitDefaults();

  void ApplyCascadeAffecting(CascadeResolver& resolver);
  void ApplyViewportUnitAffecting(CascadeResolver& resolver);
  void ApplyHighPriority(CascadeResolver& resolver);
  // A legacy property that sets fields of others, so that of both the one with
  // the higher declaration counts.
  void ApplyWideOverlapping(CascadeResolver& resolver);
  void ApplyOthers(CascadeResolver& resolver);

  // Applies the property's winning declaration, if it has one that is not
  // applied yet.
  void LookupAndApply(const CssPropertyRef& property,
                      CascadeResolver& resolver);

  // What `value` of the declaration with `priority` comes to, without
  // references and the keywords that go back to another declaration. `origin`
  // gets the origin of the one that counts.
  Value Resolve(const CssPropertyRef& property,
                const CssValue& value,
                CascadePriority priority,
                CascadeOrigin& origin,
                CascadeResolver& resolver);
  Value ResolveSubstitutions(const CssPropertyRef& property,
                             const CssValue& value,
                             CascadeResolver& resolver);
  Value ResolveCustomProperty(const CssPropertyRef& property,
                              const CssUnparsedDeclarationValue& declaration,
                              CascadeResolver& resolver);
  Value ResolveVariableReference(const CssPropertyRef& property,
                                 const CssUnparsedDeclarationValue& value,
                                 CascadeResolver& resolver);
  Value ResolvePendingSubstitution(const CssPropertyRef& property,
                                   const CssPendingSubstitutionValue& value,
                                   CascadeResolver& resolver);
  // Goes on with the declaration at `to`, or with none for null.
  Value ResolveRevertTo(const CascadePriority* to,
                        const CssPropertyRef& property,
                        CascadePriority priority,
                        CascadeOrigin& origin,
                        CascadeResolver& resolver);

  // These append to `out` what the rest of the stream, or the arguments of the
  // function that it is in, come to. They return false where that is invalid.
  bool ResolveTokensInto(CssTokenStream& stream,
                         CascadeResolver& resolver,
                         CssTokenType stop_type,
                         CssTokenSequence& out);
  bool ResolveVarInto(CssTokenStream& stream,
                      CascadeResolver& resolver,
                      CssTokenSequence& out);
  bool ResolveEnvInto(CssTokenStream& stream,
                      CascadeResolver& resolver,
                      CssTokenSequence& out);
  bool ResolveAutoBaseInto(CssTokenStream& stream,
                           CascadeResolver& resolver,
                           CssTokenSequence& out);
  // Appends `data`, or the fallback that the stream has next for null.
  bool AppendDataWithFallback(const CssVariableData* data,
                              CssTokenStream& stream,
                              CascadeResolver& resolver,
                              CssTokenSequence& out);

  const CssValue& ValueAt(CascadePriority priority) const;
  const CssParserContext& ParserContextOf(
      const CssUnparsedDeclarationValue& value) const;
  // The property that a surrogate stands for, or `property` itself.
  CssPropertyRef PhysicalProperty(const CssPropertyRef& property);
  bool HasBaseAppearance() const;

  const MatchResult& match_result_;
  StyleResolverState& state_;
  CascadeMap map_;
  // Whether a declaration was for a surrogate, so that it would be for another
  // property in another writing mode or direction.
  bool has_surrogates_ = false;
  bool effective_zoom_changed_ = false;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_CASCADE_H_
