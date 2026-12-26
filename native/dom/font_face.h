// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// CSS Font Loading's FontFace: a font that a page has of its own, from an
// @font-face rule of the document or from a script, with the descriptors that
// say which text it is for.
//
// Upstream: third_party/blink/renderer/core/css/font_face.h

#ifndef MITTO_DOM_FONT_FACE_H_
#define MITTO_DOM_FONT_FACE_H_

#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_metrics_override.h"
#include "mitto/fonts/font_selection_types.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace bindings {
class ExceptionState;
class ScriptPromiseResolver;
}  // namespace bindings

class CssFontFace;
class CssPrimitiveValue;
class CssPropertyValueSet;
class DOMException;
class Document;
class ExecutionContext;

class FontFace final : public bindings::ScriptWrappable {
 public:
  enum class LoadStatus : uint8_t { kUnloaded, kLoading, kLoaded, kError };

  // What hears once a face has loaded or failed.
  class LoadFontCallback : public cppgc::GarbageCollectedMixin {
   public:
    virtual void NotifyLoaded(FontFace& font_face) = 0;
    virtual void NotifyError(FontFace& font_face) = 0;
  };

  // new FontFace(family, source, descriptors).
  static FontFace* Create(
      const std::u16string& family,
      const bindings::DOMStringOrArrayBufferOrArrayBufferView& source,
      const bindings::FontFaceDescriptors& descriptors);
  // The face of an @font-face rule in the cascade layer of the order, or null
  // for a rule without a family or a source.
  static FontFace* Create(Document& document,
                          scoped_refptr<const StyleRuleFontFace> rule,
                          uint16_t layer_order);

  FontFace(ExecutionContext& context,
           const std::u16string& family,
           const bindings::FontFaceDescriptors& descriptors);
  // Null for `context` is for a document that no window shows, whose face no
  // script sees.
  FontFace(ExecutionContext* context,
           scoped_refptr<const StyleRuleFontFace> rule,
           uint16_t layer_order);
  ~FontFace() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. Its `width` is `stretch` by its new name.
  std::u16string Family() const;
  std::u16string Style() const;
  std::u16string Weight() const;
  std::u16string Stretch() const;
  std::u16string UnicodeRange() const;
  std::u16string Variant() const;
  std::u16string FeatureSettings() const;
  std::u16string VariationSettings() const;
  std::u16string Display() const;
  std::u16string AscentOverride() const;
  std::u16string DescentOverride() const;
  std::u16string LineGapOverride() const;
  std::u16string SizeAdjust() const;
  void SetFamily(const std::u16string& value,
                 bindings::ExceptionState& exception_state);
  void SetStyle(const std::u16string& value,
                bindings::ExceptionState& exception_state);
  void SetWeight(const std::u16string& value,
                 bindings::ExceptionState& exception_state);
  void SetStretch(const std::u16string& value,
                  bindings::ExceptionState& exception_state);
  void SetUnicodeRange(const std::u16string& value,
                       bindings::ExceptionState& exception_state);
  void SetVariant(const std::u16string& value,
                  bindings::ExceptionState& exception_state);
  void SetFeatureSettings(const std::u16string& value,
                          bindings::ExceptionState& exception_state);
  void SetVariationSettings(const std::u16string& value,
                            bindings::ExceptionState& exception_state);
  void SetDisplay(const std::u16string& value,
                  bindings::ExceptionState& exception_state);
  void SetAscentOverride(const std::u16string& value,
                         bindings::ExceptionState& exception_state);
  void SetDescentOverride(const std::u16string& value,
                          bindings::ExceptionState& exception_state);
  void SetLineGapOverride(const std::u16string& value,
                          bindings::ExceptionState& exception_state);
  void SetSizeAdjust(const std::u16string& value,
                     bindings::ExceptionState& exception_state);
  std::u16string Status() const;
  v8::Local<v8::Promise> Loaded();
  v8::Local<v8::Promise> Load();

  // The family as text asks for it, in no quotes.
  const std::u16string& FamilyNameUnquoted() const { return family_; }
  fonts::FontSelectionCapabilities GetFontSelectionCapabilities() const;
  bool HasSizeAdjust() const { return !!size_adjust_; }
  // 1 for 100%.
  float GetSizeAdjust() const;
  bool HasFontMetricsOverride() const {
    return ascent_override_ || descent_override_ || line_gap_override_;
  }
  fonts::FontMetricsOverride GetFontMetricsOverride() const;
  std::vector<fonts::FontSetting<int>> GetFontFeatureSettings() const;
  std::vector<fonts::FontSetting<float>> GetFontVariationSettings() const;

  // That of the window, or null in a worker.
  Document* GetDocument() const;
  CssFontFace& GetCssFontFace() const { return *css_font_face_; }
  LoadStatus GetLoadStatus() const { return status_; }
  void SetLoadStatus(LoadStatus status);
  // Tells `callback` of the end of the load, at once if that was before.
  void AddCallback(LoadFontCallback& callback);
  // The same, and begins the load if nothing did.
  void LoadWithCallback(LoadFontCallback& callback);
  // Null for a face that has not failed.
  DOMException* GetError() const { return error_.Get(); }
  // A script asked for the load, not text: the document may wait for it to be
  // shown.
  void DidBeginImperativeLoad();
  // The load has failed. The first error is the one that counts.
  void SetError(DOMException* error = nullptr);

  // Of a rule: where its cascade layer comes among those of the document. A
  // higher one wins.
  uint16_t LayerOrder() const { return layer_order_; }
  void SetLayerOrder(uint16_t layer_order) { layer_order_ = layer_order; }

 private:
  // Null once the context has gone.
  ExecutionContext* GetExecutionContext() const;
  scoped_refptr<const CssValue> ParseDescriptor(std::u16string_view text,
                                                CssPropertyId id) const;
  // Sets the descriptor, or tells `exception_state` or, for null, the face of
  // the error.
  void SetDescriptor(const std::u16string& text,
                     CssPropertyId id,
                     bindings::ExceptionState* exception_state = nullptr);
  // The same for one that text goes by, whose fonts change with it.
  void ChangeDescriptor(const std::u16string& text,
                        CssPropertyId id,
                        bindings::ExceptionState& exception_state);
  // Whether the value can be one of the descriptor's. Null is for none.
  bool SetDescriptorValue(scoped_refptr<const CssValue> value,
                          CssPropertyId id);
  scoped_refptr<const CssValue>& ValueOf(CssPropertyId id);

  // `document` is the one whose fonts local() names, or null in a worker.
  void InitCssFontFace(const CssValue* src, Document* document);
  void InitCssFontFace(base::span<const uint8_t> data);
  void InvalidateFontFaceOnDescriptorUpdate();
  // Of the viewport's units: a descriptor goes by no element.
  CssFixedLengthResolver LengthResolver() const;
  // The number in a value, in its canonical unit.
  double Compute(const CssValue& value) const;

  bool HasContextGone(v8::Isolate* isolate);
  void RunCallbacks();

  const cppgc::WeakMember<ExecutionContext> context_;
  // Null for one of a script.
  const scoped_refptr<const StyleRuleFontFace> rule_;
  uint16_t layer_order_ = 0;

  std::u16string family_;
  bool family_needs_quoting_ = false;
  // Null for one that the rule does not have, and for the initial value of the
  // overrides and of size-adjust.
  scoped_refptr<const CssValue> style_;
  scoped_refptr<const CssValue> weight_;
  scoped_refptr<const CssValue> stretch_;
  scoped_refptr<const CssValue> unicode_range_;
  scoped_refptr<const CssValue> variant_;
  scoped_refptr<const CssValue> feature_settings_;
  scoped_refptr<const CssValue> variation_settings_;
  scoped_refptr<const CssValue> display_;
  scoped_refptr<const CssValue> ascent_override_;
  scoped_refptr<const CssValue> descent_override_;
  scoped_refptr<const CssValue> line_gap_override_;
  scoped_refptr<const CssValue> size_adjust_;

  // Null only while Create() makes the face, or drops it.
  cppgc::Member<CssFontFace> css_font_face_;
  LoadStatus status_ = LoadStatus::kUnloaded;
  cppgc::Member<DOMException> error_;
  HeapVector<LoadFontCallback> callbacks_;
  // None until a script asks for the promise.
  cppgc::Member<bindings::ScriptPromiseResolver> loaded_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FONT_FACE_H_
