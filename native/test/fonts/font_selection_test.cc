// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values that a style asks a family for, and which of its faces fits them
// best. Blink's tests of the values print them, and go by a hash that nothing
// here has. It has none of its own for the choice, whose cases follow the steps
// of https://drafts.csswg.org/css-fonts-4/#font-style-matching.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_selection_types_test.cc

#include <stddef.h>

#include <set>
#include <vector>

#include "mitto/fonts/font_selection_algorithm.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

FontSelectionRange RangeOf(double minimum, double maximum) {
  return {.minimum = FontSelectionValue(minimum),
          .maximum = FontSelectionValue(maximum),
          .is_set_from_auto = false};
}

// A face that is as wide, as slanted and as heavy as the numbers say.
FontSelectionCapabilities FaceOf(double width, double slope, double weight) {
  return {.width = RangeOf(width, width),
          .slope = RangeOf(slope, slope),
          .weight = RangeOf(weight, weight)};
}

FontSelectionRequest RequestOf(double width, double slope, double weight) {
  return {.weight = FontSelectionValue(weight),
          .width = FontSelectionValue(width),
          .slope = FontSelectionValue(slope)};
}

// The places of `faces` from the best to the worst, each found among those that
// the ones before it leave.
std::vector<size_t> OrderOf(const FontSelectionRequest& request,
                            std::vector<FontSelectionCapabilities> faces) {
  std::vector<size_t> places;
  for (size_t i = 0; i < faces.size(); ++i) {
    places.push_back(i);
  }
  std::vector<size_t> order;
  while (!places.empty()) {
    FontSelectionCapabilities bounds = faces[places.front()];
    for (const size_t place : places) {
      bounds.Expand(faces[place]);
    }
    const FontSelectionAlgorithm algorithm(request, bounds);
    auto best = places.begin();
    for (auto each = places.begin(); each != places.end(); ++each) {
      if (algorithm.IsBetterMatchForRequest(faces[*each], faces[*best])) {
        best = each;
      }
    }
    order.push_back(*best);
    places.erase(best);
  }
  return order;
}

std::vector<double> InOrder(const std::vector<double>& values,
                            const std::vector<size_t>& order) {
  std::vector<double> sorted;
  for (const size_t place : order) {
    sorted.push_back(values[place]);
  }
  return sorted;
}

std::vector<double> WeightsFor(double request) {
  const std::vector<double> weights = {100, 300, 400, 450, 500, 600, 900};
  std::vector<FontSelectionCapabilities> faces;
  for (const double weight : weights) {
    faces.push_back(FaceOf(100, 0, weight));
  }
  return InOrder(weights, OrderOf(RequestOf(100, 0, request), faces));
}

std::vector<double> WidthsFor(double request) {
  const std::vector<double> widths = {50, 75, 100, 125, 200};
  std::vector<FontSelectionCapabilities> faces;
  for (const double width : widths) {
    faces.push_back(FaceOf(width, 0, 400));
  }
  return InOrder(widths, OrderOf(RequestOf(request, 0, 400), faces));
}

TEST(FontSelectionTypesTest, NoTwoRequestsAreAlike) {
  std::set<FontSelectionRequest> requests;
  size_t count = 0;
  for (const double weight : {100, 200, 300, 400, 500, 600, 700, 800, 900}) {
    for (const double slope : {-90.0, -67.5, -30.0, -20.0, -10.0, 0.0, 10.0,
                               20.0, 30.0, 67.5, 90.0}) {
      for (const double width :
           {50.0, 67.5, 75.0, 100.0, 125.0, 150.0, 167.5, 175.0, 200.0}) {
        requests.insert(RequestOf(width, slope, weight));
        ++count;
      }
    }
  }
  EXPECT_EQ(requests.size(), count);
}

TEST(FontSelectionTypesTest, Values) {
  EXPECT_EQ(FontSelectionValue(42).value(), 42);
  EXPECT_EQ(FontSelectionValue(42.81f).value(), 42.75f);
  EXPECT_EQ(FontSelectionValue(42.923456789123456789).value(), 42.75f);
  EXPECT_EQ((FontSelectionValue(100) - FontSelectionValue(0.25)).value(),
            99.75f);
  EXPECT_EQ((-FontSelectionValue(14)).value(), -14);
}

TEST(FontSelectionTypesTest, Ranges) {
  // The first that is added is the range, and each other one widens it.
  FontSelectionRange range;
  EXPECT_FALSE(range.IsValid());
  range.Expand(RangeOf(400, 400));
  EXPECT_TRUE(range == RangeOf(400, 400));
  EXPECT_TRUE(range.IsValid());
  EXPECT_FALSE(range.IsRange());
  range.Expand(RangeOf(600, 700));
  EXPECT_TRUE(range == RangeOf(400, 700));
  EXPECT_TRUE(range.IsRange());

  EXPECT_TRUE(range.Includes(FontSelectionValue(400)));
  EXPECT_TRUE(range.Includes(FontSelectionValue(700)));
  EXPECT_FALSE(range.Includes(FontSelectionValue(700.25)));
  EXPECT_EQ(range.ClampToRange(FontSelectionValue(100)).value(), 400);
  EXPECT_EQ(range.ClampToRange(FontSelectionValue(500)).value(), 500);
  EXPECT_EQ(range.ClampToRange(FontSelectionValue(900)).value(), 700);
}

TEST(FontSelectionAlgorithmTest, Weights) {
  using Weights = std::vector<double>;
  // From 400 to 500: up to 500, then down, then up.
  EXPECT_EQ(WeightsFor(400), Weights({400, 450, 500, 300, 100, 600, 900}));
  EXPECT_EQ(WeightsFor(450), Weights({450, 500, 400, 300, 100, 600, 900}));
  EXPECT_EQ(WeightsFor(500), Weights({500, 450, 400, 300, 100, 600, 900}));
  // Below: down, then up. Above: up, then down.
  EXPECT_EQ(WeightsFor(350), Weights({300, 100, 400, 450, 500, 600, 900}));
  EXPECT_EQ(WeightsFor(700), Weights({900, 600, 500, 450, 400, 300, 100}));
}

TEST(FontSelectionAlgorithmTest, Widths) {
  using Widths = std::vector<double>;
  // Up to the normal width the narrower ones come first, and above it the
  // wider.
  EXPECT_EQ(WidthsFor(100), Widths({100, 75, 50, 125, 200}));
  EXPECT_EQ(WidthsFor(80), Widths({75, 50, 100, 125, 200}));
  EXPECT_EQ(WidthsFor(110), Widths({125, 200, 100, 75, 50}));
}

TEST(FontSelectionAlgorithmTest, WidthThenStyleThenWeight) {
  const FontSelectionCapabilities wide_exact = FaceOf(125, 0, 400);
  const FontSelectionCapabilities italic_exact = FaceOf(100, 14, 400);
  const FontSelectionCapabilities heavy = FaceOf(100, 0, 900);
  using Order = std::vector<size_t>;
  EXPECT_EQ(OrderOf(RequestOf(100, 0, 400), {wide_exact, italic_exact, heavy}),
            Order({2, 1, 0}));
  EXPECT_EQ(OrderOf(RequestOf(100, 14, 400), {wide_exact, heavy, italic_exact}),
            Order({2, 1, 0}));
}

TEST(FontSelectionAlgorithmTest, AFaceWithARange) {
  const FontSelectionCapabilities variable = {.width = RangeOf(75, 100),
                                              .slope = RangeOf(0, 0),
                                              .weight = RangeOf(300, 700)};
  const FontSelectionCapabilities heavy = FaceOf(100, 0, 900);
  using Order = std::vector<size_t>;
  EXPECT_EQ(OrderOf(RequestOf(100, 0, 650), {heavy, variable}), Order({1, 0}));
  EXPECT_EQ(OrderOf(RequestOf(100, 0, 800), {variable, heavy}), Order({1, 0}));
}

}  // namespace

}  // namespace mitto::fonts
