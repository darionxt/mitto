// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A keyframe of an animation effect, as a page or a style sheet gives it.
//
// Upstream: third_party/blink/renderer/core/animation/keyframe.h
// Upstream: third_party/blink/renderer/core/animation/keyframe.cc

#ifndef MITTO_DOM_ANIMATION_KEYFRAME_H_
#define MITTO_DOM_ANIMATION_KEYFRAME_H_

#include <stddef.h>

#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_value.h"
#include "mitto/dom/animation/effect_model.h"
#include "mitto/style/style_tree_id.h"
#include "mitto/style/timing_function.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

class ComputedStyle;
class Element;
class InterpolationType;

// A keyframe's offset in a named range of a view timeline, such as
// `entry 50%`. As mitto has no such timelines, no keyframe with one is ever
// reached.
struct TimelineOffset {
  bool operator==(const TimelineOffset&) const = default;

  std::u16string range_name;
  float percent = 0;
};

class Keyframe {
 public:
  // The members of the object that stands for a keyframe in script.
  using ScriptMembers =
      std::vector<std::pair<std::string, v8::Local<v8::Value>>>;

  Keyframe& operator=(const Keyframe&) = delete;
  virtual ~Keyframe();

  // The offset that the keyframe was given.
  std::optional<double> Offset() const { return offset_; }
  void SetOffset(std::optional<double> offset) { offset_ = offset; }

  // The one it has among the others of its model, or NaN if it is never
  // reached.
  double ComputedOffset() const { return computed_offset_; }
  void SetComputedOffset(double offset) { computed_offset_ = offset; }
  bool HasComputedOffset() const { return !std::isnan(computed_offset_); }

  const std::optional<TimelineOffset>& GetTimelineOffset() const {
    return timeline_offset_;
  }
  void SetTimelineOffset(std::optional<TimelineOffset> offset) {
    timeline_offset_ = std::move(offset);
  }

  // Which one it was in what gave the keyframes, for one of an @keyframes rule.
  size_t Index() const { return index_; }
  void SetIndex(size_t index) { index_ = index; }

  // The tree that names in it are of: that of the sheet with its @keyframes or,
  // for a transition, with the value. Null for a keyframe that a script gave.
  StyleTreeId Tree() const { return tree_; }
  void SetTree(StyleTreeId tree) { tree_ = tree; }

  // Nullopt for that of the effect.
  std::optional<CompositeOperation> Composite() const { return composite_; }
  void SetComposite(CompositeOperation composite) { composite_ = composite; }

  // How it goes on to the next keyframe.
  const TimingFunction& Easing() const { return *easing_; }
  void SetEasing(scoped_refptr<const TimingFunction> easing) {
    easing_ = std::move(easing);
  }

  // The longhands and custom properties that it sets, each once, on an element
  // whose text runs as SetLogicalPropertyResolutionContext() says. A change of
  // the keyframe ends the span.
  virtual base::span<const CssPropertyValue> PropertyValues() const = 0;
  // The style that has them, for a keyframe of a transition, or null.
  virtual scoped_refptr<const ComputedStyle> StyleOfValues() const;
  // KeyframeValue::controls_style of those, or null.
  virtual scoped_refptr<const ComputedStyle> ControlsStyle() const;
  // KeyframeValue::jumps_halfway of those.
  virtual bool JumpsHalfway() const;
  // KeyframeValue::type of those, or null.
  virtual const InterpolationType* TypeOfValues() const;
  // KeyframeValue::is_attr_tainted of those.
  virtual bool IsAttrTainted() const;

  // Whether it was given a property that goes by how the text of the element
  // runs, such as margin-inline-start.
  virtual bool HasLogicalProperty() const = 0;
  // How the text of the element runs, which says what margin-inline-start and
  // its like are. It is horizontal and left to right to begin with. Returns
  // whether what the keyframe sets may be another now.
  virtual bool SetLogicalPropertyResolutionContext(
      WritingDirectionMode writing_direction) = 0;

  virtual std::unique_ptr<Keyframe> Clone() const = 0;

  // Adds what getKeyframes() says of it, but for its computed offset. `target`
  // is that of its effect, or null.
  virtual void AddScriptMembers(v8::Isolate* isolate,
                                const Element* target,
                                ScriptMembers& members) const;

 protected:
  Keyframe();
  Keyframe(const Keyframe&);

 private:
  std::optional<double> offset_;
  double computed_offset_;
  std::optional<TimelineOffset> timeline_offset_;
  size_t index_ = 0;
  StyleTreeId tree_;
  std::optional<CompositeOperation> composite_;
  scoped_refptr<const TimingFunction> easing_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_KEYFRAME_H_
