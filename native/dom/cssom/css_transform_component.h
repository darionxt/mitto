// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The transform functions of the CSS Typed OM.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_transform_component.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_transform_component.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_translate.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_translate.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_rotate.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_rotate.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_scale.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_scale.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_skew.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_skew.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_skew_x.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_skew_x.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_skew_y.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_skew_y.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_perspective.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_perspective.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_matrix_component.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_matrix_component.cc

#ifndef MITTO_DOM_CSSOM_CSS_TRANSFORM_COMPONENT_H_
#define MITTO_DOM_CSSOM_CSS_TRANSFORM_COMPONENT_H_

#include <optional>
#include <string>
#include <variant>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/cssom/css_style_value.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSKeywordValue;
class CssFunctionValue;
class DOMMatrix;
class DOMMatrixReadOnly;

// https://drafts.css-houdini.org/css-typed-om-1/#csstransformcomponent
class CSSTransformComponent : public bindings::ScriptWrappable {
 public:
  ~CSSTransformComponent() override;

  // The component that a transform function is, or null.
  static CSSTransformComponent* FromCssValue(const CssValue& value);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The function as a declaration holds it, or null for one that CSS has no
  // text for.
  virtual scoped_refptr<const CssValue> ToCssValue() const = 0;

  // The members of the interface.
  bool Is2D() const { return is_2d_; }
  virtual void SetIs2D(bool is_2d);
  virtual DOMMatrix* ToMatrix(
      bindings::ExceptionState& exception_state) const = 0;
  std::u16string ToString() const;

 protected:
  explicit CSSTransformComponent(bool is_2d);

 private:
  bool is_2d_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#csstranslate
class CSSTranslate final : public CSSTransformComponent {
 public:
  // The constructor of the interface.
  static CSSTranslate* Create(CSSNumericValue* x,
                              CSSNumericValue* y,
                              std::optional<CSSNumericValue*> z,
                              bindings::ExceptionState& exception_state);

  CSSTranslate(CSSNumericValue* x,
               CSSNumericValue* y,
               CSSNumericValue* z,
               bool is_2d);
  ~CSSTranslate() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  scoped_refptr<const CssValue> ToCssValue() const override;
  DOMMatrix* ToMatrix(bindings::ExceptionState& exception_state) const override;

  // The members of the interface.
  CSSNumericValue* X() const { return x_.Get(); }
  void SetX(CSSNumericValue* x, bindings::ExceptionState& exception_state);
  CSSNumericValue* Y() const { return y_.Get(); }
  void SetY(CSSNumericValue* y, bindings::ExceptionState& exception_state);
  CSSNumericValue* Z() const { return z_.Get(); }
  void SetZ(CSSNumericValue* z, bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<CSSNumericValue> x_;
  cppgc::Member<CSSNumericValue> y_;
  cppgc::Member<CSSNumericValue> z_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssrotate
class CSSRotate final : public CSSTransformComponent {
 public:
  // The constructors of the interface.
  static CSSRotate* Create(CSSNumericValue* angle,
                           bindings::ExceptionState& exception_state);
  static CSSRotate* Create(const CSSNumberish& x,
                           const CSSNumberish& y,
                           const CSSNumberish& z,
                           CSSNumericValue* angle,
                           bindings::ExceptionState& exception_state);

  CSSRotate(CSSNumericValue* x,
            CSSNumericValue* y,
            CSSNumericValue* z,
            CSSNumericValue* angle,
            bool is_2d);
  ~CSSRotate() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  scoped_refptr<const CssValue> ToCssValue() const override;
  DOMMatrix* ToMatrix(bindings::ExceptionState& exception_state) const override;

  // The members of the interface.
  CSSNumericValue* Angle() const { return angle_.Get(); }
  void SetAngle(CSSNumericValue* angle,
                bindings::ExceptionState& exception_state);
  v8::Local<v8::Value> X() const { return NumericValueToV8(x_.Get()); }
  void SetX(const CSSNumberish& x, bindings::ExceptionState& exception_state);
  v8::Local<v8::Value> Y() const { return NumericValueToV8(y_.Get()); }
  void SetY(const CSSNumberish& y, bindings::ExceptionState& exception_state);
  v8::Local<v8::Value> Z() const { return NumericValueToV8(z_.Get()); }
  void SetZ(const CSSNumberish& z, bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<CSSNumericValue> x_;
  cppgc::Member<CSSNumericValue> y_;
  cppgc::Member<CSSNumericValue> z_;
  cppgc::Member<CSSNumericValue> angle_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssscale
class CSSScale final : public CSSTransformComponent {
 public:
  // The constructor of the interface.
  static CSSScale* Create(const CSSNumberish& x,
                          const CSSNumberish& y,
                          const std::optional<CSSNumberish>& z,
                          bindings::ExceptionState& exception_state);

  CSSScale(CSSNumericValue* x,
           CSSNumericValue* y,
           CSSNumericValue* z,
           bool is_2d);
  ~CSSScale() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  scoped_refptr<const CssValue> ToCssValue() const override;
  DOMMatrix* ToMatrix(bindings::ExceptionState& exception_state) const override;

  // The members of the interface.
  v8::Local<v8::Value> X() const { return NumericValueToV8(x_.Get()); }
  void SetX(const CSSNumberish& x, bindings::ExceptionState& exception_state);
  v8::Local<v8::Value> Y() const { return NumericValueToV8(y_.Get()); }
  void SetY(const CSSNumberish& y, bindings::ExceptionState& exception_state);
  v8::Local<v8::Value> Z() const { return NumericValueToV8(z_.Get()); }
  void SetZ(const CSSNumberish& z, bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<CSSNumericValue> x_;
  cppgc::Member<CSSNumericValue> y_;
  cppgc::Member<CSSNumericValue> z_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssskew
class CSSSkew final : public CSSTransformComponent {
 public:
  // The constructor of the interface.
  static CSSSkew* Create(CSSNumericValue* ax,
                         CSSNumericValue* ay,
                         bindings::ExceptionState& exception_state);

  CSSSkew(CSSNumericValue* ax, CSSNumericValue* ay);
  ~CSSSkew() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  scoped_refptr<const CssValue> ToCssValue() const override;
  DOMMatrix* ToMatrix(bindings::ExceptionState& exception_state) const override;

  // The members of the interface.
  // It stays a transform of two dimensions.
  void SetIs2D(bool is_2d) override;
  CSSNumericValue* Ax() const { return ax_.Get(); }
  void SetAx(CSSNumericValue* ax, bindings::ExceptionState& exception_state);
  CSSNumericValue* Ay() const { return ay_.Get(); }
  void SetAy(CSSNumericValue* ay, bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<CSSNumericValue> ax_;
  cppgc::Member<CSSNumericValue> ay_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssskewx
class CSSSkewX final : public CSSTransformComponent {
 public:
  // The constructor of the interface.
  static CSSSkewX* Create(CSSNumericValue* ax,
                          bindings::ExceptionState& exception_state);

  explicit CSSSkewX(CSSNumericValue* ax);
  ~CSSSkewX() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  scoped_refptr<const CssValue> ToCssValue() const override;
  DOMMatrix* ToMatrix(bindings::ExceptionState& exception_state) const override;

  // The members of the interface.
  // It stays a transform of two dimensions.
  void SetIs2D(bool is_2d) override;
  CSSNumericValue* Ax() const { return ax_.Get(); }
  void SetAx(CSSNumericValue* ax, bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<CSSNumericValue> ax_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssskewy
class CSSSkewY final : public CSSTransformComponent {
 public:
  // The constructor of the interface.
  static CSSSkewY* Create(CSSNumericValue* ay,
                          bindings::ExceptionState& exception_state);

  explicit CSSSkewY(CSSNumericValue* ay);
  ~CSSSkewY() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  scoped_refptr<const CssValue> ToCssValue() const override;
  DOMMatrix* ToMatrix(bindings::ExceptionState& exception_state) const override;

  // The members of the interface.
  // It stays a transform of two dimensions.
  void SetIs2D(bool is_2d) override;
  CSSNumericValue* Ay() const { return ay_.Get(); }
  void SetAy(CSSNumericValue* ay, bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<CSSNumericValue> ay_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#typedefdef-cssperspectivevalue
using CSSPerspectiveValue =
    std::variant<CSSNumericValue*, std::u16string, CSSKeywordValue*>;

// https://drafts.css-houdini.org/css-typed-om-1/#cssperspective
class CSSPerspective final : public CSSTransformComponent {
 public:
  // The constructor of the interface.
  static CSSPerspective* Create(const CSSPerspectiveValue& length,
                                bindings::ExceptionState& exception_state);

  explicit CSSPerspective(CSSStyleValue* length);
  ~CSSPerspective() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  scoped_refptr<const CssValue> ToCssValue() const override;
  DOMMatrix* ToMatrix(bindings::ExceptionState& exception_state) const override;

  // The members of the interface.
  // It stays a transform of three dimensions.
  void SetIs2D(bool is_2d) override;
  v8::Local<v8::Value> Length() const;
  void SetLength(const CSSPerspectiveValue& length,
                 bindings::ExceptionState& exception_state);

 private:
  // A numeric value, or the keyword none.
  cppgc::Member<CSSStyleValue> length_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssmatrixcomponent
class CSSMatrixComponent final : public CSSTransformComponent {
 public:
  // The constructor of the interface. The component has a copy of `matrix`.
  static CSSMatrixComponent* Create(
      DOMMatrixReadOnly* matrix,
      const bindings::CSSMatrixComponentOptions& options);

  // The component of a matrix() or matrix3d(), or null if an argument has no
  // value yet, such as sibling-index().
  static CSSMatrixComponent* FromCssValue(const CssFunctionValue& value);

  CSSMatrixComponent(const DOMMatrixReadOnly& matrix, bool is_2d);
  ~CSSMatrixComponent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  scoped_refptr<const CssValue> ToCssValue() const override;
  DOMMatrix* ToMatrix(bindings::ExceptionState& exception_state) const override;

  // The members of the interface.
  DOMMatrix* Matrix() const { return matrix_.Get(); }
  void SetMatrix(DOMMatrix* matrix);

 private:
  cppgc::Member<DOMMatrix> matrix_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_TRANSFORM_COMPONENT_H_
