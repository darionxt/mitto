// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_grid_length.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_grid_track_list.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_grid_track_repeater.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_grid_track_size.cc

#include "mitto/style/interpolation/interpolable_grid_track_list.h"

#include <stddef.h>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/ptr_util.h"
#include "base/notreached.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/length.h"
#include "mitto/style/style_grid_types.h"

namespace mitto {

namespace {

struct Breadth {
  enum class Kind { kAuto, kMinContent, kMaxContent, kFlex, kLength };

  Kind kind;
  // An InterpolableNumber for a factor of fr, an InterpolableLength for a
  // length, and null for what the content sizes.
  std::unique_ptr<InterpolableValue> amount;
};

struct Track {
  GridTrackSize::Type type;
  // Both are the same unless the type is kMinMax.
  Breadth min;
  Breadth max;
};

Breadth::Kind KindOf(const Length& length) {
  switch (length.GetType()) {
    case Length::kAuto:
      return Breadth::Kind::kAuto;
    case Length::kMinContent:
      return Breadth::Kind::kMinContent;
    case Length::kMaxContent:
      return Breadth::Kind::kMaxContent;
    case Length::kFlex:
      return Breadth::Kind::kFlex;
    default:
      return Breadth::Kind::kLength;
  }
}

Breadth BreadthOf(const Length& length, CssPropertyId property_id, float zoom) {
  const Breadth::Kind kind = KindOf(length);
  switch (kind) {
    case Breadth::Kind::kAuto:
    case Breadth::Kind::kMinContent:
    case Breadth::Kind::kMaxContent:
      return {.kind = kind};
    case Breadth::Kind::kFlex:
      return {.kind = kind,
              .amount = std::make_unique<InterpolableNumber>(length.Flex())};
    case Breadth::Kind::kLength: {
      std::unique_ptr<InterpolableValue> amount =
          InterpolableLength::MaybeConvertLength(
              length, property_id, zoom, EInterpolateSize::kNumericOnly);
      DCHECK(amount);
      return {.kind = kind, .amount = std::move(amount)};
    }
  }
  NOTREACHED();
}

Length LengthOf(const Breadth& breadth, const CssLengthResolver& resolver) {
  switch (breadth.kind) {
    case Breadth::Kind::kAuto:
      return Length::Auto();
    case Breadth::Kind::kMinContent:
      return Length::MinContent();
    case Breadth::Kind::kMaxContent:
      return Length::MaxContent();
    case Breadth::Kind::kFlex:
      return Length::Flex(
          static_cast<const InterpolableNumber&>(*breadth.amount).Value());
    case Breadth::Kind::kLength:
      return InterpolableLength::From(*breadth.amount)
          .CreateLength(resolver, Length::ValueRange::kNonNegative);
  }
  NOTREACHED();
}

GridTrackSize TrackSizeOf(const Track& track,
                          const CssLengthResolver& resolver) {
  switch (track.type) {
    case GridTrackSize::Type::kLength:
      return GridTrackSize(LengthOf(track.min, resolver));
    case GridTrackSize::Type::kMinMax:
      return GridTrackSize(LengthOf(track.min, resolver),
                           LengthOf(track.max, resolver));
    case GridTrackSize::Type::kFitContent:
      return GridTrackSize::FitContent(LengthOf(track.min, resolver));
  }
  NOTREACHED();
}

Breadth CopyOf(const Breadth& breadth) {
  return {.kind = breadth.kind,
          .amount = breadth.amount ? breadth.amount->Clone() : nullptr};
}

Track CopyOf(const Track& track) {
  return {
      .type = track.type, .min = CopyOf(track.min), .max = CopyOf(track.max)};
}

Breadth NeutralOf(const Breadth& breadth) {
  switch (breadth.kind) {
    case Breadth::Kind::kAuto:
    case Breadth::Kind::kMinContent:
    case Breadth::Kind::kMaxContent:
      return {.kind = breadth.kind};
    case Breadth::Kind::kFlex:
      return {.kind = breadth.kind,
              .amount = std::make_unique<InterpolableNumber>(0)};
    case Breadth::Kind::kLength:
      return {.kind = breadth.kind,
              .amount = InterpolableLength::CreateNeutral()};
  }
  NOTREACHED();
}

Track NeutralOf(const Track& track) {
  return {.type = track.type,
          .min = NeutralOf(track.min),
          .max = NeutralOf(track.max)};
}

bool GoOver(const Breadth& a, const Breadth& b) {
  return a.kind == b.kind && a.amount && b.amount;
}

Breadth Between(const Breadth& from, const Breadth& to, double progress) {
  if (!GoOver(from, to)) {
    return CopyOf(progress < 0.5 ? from : to);
  }
  return {.kind = from.kind,
          .amount = from.amount->Interpolate(*to.amount, progress)};
}

Track Between(const Track& from, const Track& to, double progress) {
  if (from.type != to.type) {
    return CopyOf(progress < 0.5 ? from : to);
  }
  return {.type = from.type,
          .min = Between(from.min, to.min, progress),
          .max = Between(from.max, to.max, progress)};
}

void AddOnTop(Breadth& breadth, double scale, const Breadth& other) {
  if (GoOver(breadth, other)) {
    breadth.amount->ScaleAndAdd(scale, *other.amount);
  } else {
    breadth = CopyOf(other);
  }
}

void AddOnTop(Track& track, double scale, const Track& other) {
  if (track.type == other.type) {
    AddOnTop(track.min, scale, other.min);
    AddOnTop(track.max, scale, other.max);
  } else {
    track = CopyOf(other);
  }
}

std::vector<Track> ConvertTracks(const std::vector<Track>& tracks,
                                 Track (*convert)(const Track& track)) {
  std::vector<Track> result;
  for (const Track& track : tracks) {
    result.push_back(convert(track));
  }
  return result;
}

}  // namespace

// A part of the list, as in GridTrackList.
struct InterpolableGridTrackList::Repeater {
  GridTrackList::RepeatType type;
  size_t count;
  std::vector<Track> tracks;
};

InterpolableGridTrackList::InterpolableGridTrackList(
    std::vector<Repeater> repeaters,
    double progress)
    : repeaters_(std::move(repeaters)), progress_(progress) {}

InterpolableGridTrackList::~InterpolableGridTrackList() = default;

// static
std::unique_ptr<InterpolableGridTrackList>
InterpolableGridTrackList::MaybeCreate(const GridTrackList& list,
                                       CssPropertyId property_id,
                                       float zoom) {
  if (list.HasAutoRepeater()) {
    return nullptr;
  }
  std::vector<Repeater> repeaters;
  for (const GridTrackList::Repeater& repeater : list.Repeaters()) {
    std::vector<Track> tracks;
    for (const GridTrackSize& size : repeater.track_sizes) {
      tracks.push_back({.type = size.GetType(),
                        .min = BreadthOf(size.MinOrFitContentTrackBreadth(),
                                         property_id, zoom),
                        .max = BreadthOf(size.MaxOrFitContentTrackBreadth(),
                                         property_id, zoom)});
    }
    repeaters.push_back({.type = repeater.type,
                         .count = repeater.count,
                         .tracks = std::move(tracks)});
  }
  return base::WrapUnique(
      new InterpolableGridTrackList(std::move(repeaters), /*progress=*/0));
}

// static
InterpolableGridTrackList& InterpolableGridTrackList::From(
    InterpolableValue& value) {
  return static_cast<InterpolableGridTrackList&>(value);
}

// static
const InterpolableGridTrackList& InterpolableGridTrackList::From(
    const InterpolableValue& value) {
  return static_cast<const InterpolableGridTrackList&>(value);
}

bool InterpolableGridTrackList::IsCompatibleWith(
    const InterpolableGridTrackList& other) const {
  return std::ranges::equal(repeaters_, other.repeaters_,
                            [](const Repeater& a, const Repeater& b) {
                              return a.type == b.type && a.count == b.count &&
                                     a.tracks.size() == b.tracks.size();
                            });
}

std::unique_ptr<InterpolableGridTrackList>
InterpolableGridTrackList::CreateNeutral() const {
  std::vector<Repeater> repeaters;
  for (const Repeater& repeater : repeaters_) {
    repeaters.push_back({.type = repeater.type,
                         .count = repeater.count,
                         .tracks = ConvertTracks(repeater.tracks, &NeutralOf)});
  }
  return base::WrapUnique(
      new InterpolableGridTrackList(std::move(repeaters), progress_));
}

GridTrackList InterpolableGridTrackList::CreateTrackList(
    const CssLengthResolver& resolver) const {
  GridTrackList list;
  for (const Repeater& repeater : repeaters_) {
    std::vector<GridTrackSize> sizes;
    for (const Track& track : repeater.tracks) {
      sizes.push_back(TrackSizeOf(track, resolver));
    }
    list.AddRepeater(std::move(sizes), repeater.type, repeater.count);
  }
  return list;
}

std::unique_ptr<InterpolableValue> InterpolableGridTrackList::Clone() const {
  std::vector<Repeater> repeaters;
  for (const Repeater& repeater : repeaters_) {
    repeaters.push_back({.type = repeater.type,
                         .count = repeater.count,
                         .tracks = ConvertTracks(repeater.tracks, &CopyOf)});
  }
  return base::WrapUnique(
      new InterpolableGridTrackList(std::move(repeaters), progress_));
}

std::unique_ptr<InterpolableValue> InterpolableGridTrackList::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  const InterpolableGridTrackList& to_list = From(to);
  DCHECK(IsCompatibleWith(to_list));
  std::vector<Repeater> repeaters;
  for (size_t i = 0; i < repeaters_.size(); ++i) {
    const std::vector<Track>& from_tracks = repeaters_[i].tracks;
    const std::vector<Track>& to_tracks = to_list.repeaters_[i].tracks;
    std::vector<Track> tracks;
    for (size_t j = 0; j < from_tracks.size(); ++j) {
      tracks.push_back(Between(from_tracks[j], to_tracks[j], progress));
    }
    repeaters.push_back({.type = repeaters_[i].type,
                         .count = repeaters_[i].count,
                         .tracks = std::move(tracks)});
  }
  return base::WrapUnique(
      new InterpolableGridTrackList(std::move(repeaters), progress));
}

void InterpolableGridTrackList::ScaleAndAdd(double scale,
                                            const InterpolableValue& other) {
  const InterpolableGridTrackList& other_list = From(other);
  DCHECK(IsCompatibleWith(other_list));
  for (size_t i = 0; i < repeaters_.size(); ++i) {
    std::vector<Track>& tracks = repeaters_[i].tracks;
    const std::vector<Track>& other_tracks = other_list.repeaters_[i].tracks;
    for (size_t j = 0; j < tracks.size(); ++j) {
      AddOnTop(tracks[j], scale, other_tracks[j]);
    }
  }
  progress_ = other_list.progress_;
}

}  // namespace mitto
