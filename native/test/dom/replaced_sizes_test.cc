// The natural sizes of the boxes of images, canvases, videos and frames, and
// what layout makes of them.

#include <stdint.h>

#include <string>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/element.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/image_header.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/resource.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_font.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/size_f.h"
#include "url/gurl.h"

namespace mitto {

namespace {

// The size of the border box after layout, such as "30x40".
std::string SizeOf(const BoxedDocument& document, std::u16string_view id) {
  const std::string place = document.Place(id);
  return place.substr(0, place.find('@'));
}

LayoutImage& ImageOf(const BoxedDocument& document, std::u16string_view id) {
  document.Update();
  auto* const image =
      DynamicTo<LayoutImage>(document.ById(id).GetLayoutObject());
  CHECK(image);
  return *image;
}

Resource* StartLoading() {
  return bindings::MakeGarbageCollected<Resource>(
      ResourceType::kImage, GURL("https://site.test/image"), FetchMode::kNoCors,
      FetchCredentialsMode::kInclude);
}

void Finish(Resource& resource,
            const std::string& body,
            std::string mime_type) {
  FetchResponseHead head;
  head.status = 200;
  resource.ResponseReceived(std::move(head), std::move(mime_type));
  resource.AppendData(body);
  resource.Finish(/*net_error=*/0);
}

// The header of a GIF, which is all that is read of one.
std::string Gif(uint8_t width, uint8_t height) {
  std::string body = "GIF89a";
  body += {static_cast<char>(width), '\0', static_cast<char>(height), '\0'};
  body.resize(64);
  return body;
}

Resource* LoadedGif(uint8_t width, uint8_t height) {
  Resource* const resource = StartLoading();
  Finish(*resource, Gif(width, height), "image/gif");
  CHECK(resource->HasImage());
  return resource;
}

Resource* LoadedSvg(std::string_view attributes) {
  Resource* const resource = StartLoading();
  Finish(*resource,
         base::StrCat(
             {"<svg xmlns='http://www.w3.org/2000/svg' ", attributes, "/>"}),
         "image/svg+xml");
  CHECK(resource->HasImage());
  return resource;
}

TEST(ReplacedSizesTest, Bitmap) {
  const BoxedDocument document(u"<!DOCTYPE html><body><img id=i>");
  EXPECT_EQ(SizeOf(document, u"i"), "0x0");
  LayoutImageResource& image = *ImageOf(document, u"i").ImageResource();
  image.SetImageResource(LoadedGif(40, 20));
  EXPECT_TRUE(document.View().NeedsLayout());
  EXPECT_EQ(SizeOf(document, u"i"), "40x20");
  document.SetStyle(u"i", u"width: 100px");
  EXPECT_EQ(SizeOf(document, u"i"), "100x50");
  document.SetStyle(u"i", u"height: 10px; padding: 1px");
  EXPECT_EQ(SizeOf(document, u"i"), "22x12");
  document.SetStyle(u"i", u"max-width: 10px");
  EXPECT_EQ(SizeOf(document, u"i"), "10x5");
  document.SetStyle(u"i", u"");
  image.SetImageResource(LoadedGif(8, 9));
  EXPECT_EQ(SizeOf(document, u"i"), "8x9");
  image.SetImageResource(nullptr);
  EXPECT_EQ(SizeOf(document, u"i"), "0x0");
}

TEST(ReplacedSizesTest, ZoomKeepsAPixel) {
  const BoxedDocument document(u"<!DOCTYPE html><body><img id=i>");
  LayoutImageResource& image = *ImageOf(document, u"i").ImageResource();
  image.SetImageResource(LoadedGif(2, 40));
  document.SetStyle(u"i", u"zoom: 2");
  EXPECT_EQ(SizeOf(document, u"i"), "4x80");
  // Half a pixel of the width becomes one, and the height goes by the ratio.
  document.SetStyle(u"i", u"zoom: 0.25");
  EXPECT_EQ(SizeOf(document, u"i"), "1x20");
  // So a height of half a pixel, which also becomes one, does not count.
  image.SetImageResource(LoadedGif(40, 2));
  EXPECT_EQ(SizeOf(document, u"i"), "10x0.5");
  document.SetStyle(u"i", u"");
  EXPECT_EQ(SizeOf(document, u"i"), "40x2");
}

TEST(ReplacedSizesTest, Density) {
  const BoxedDocument document(u"<!DOCTYPE html><body><img id=i>");
  LayoutImage& image = ImageOf(document, u"i");
  image.ImageResource()->SetImageResource(LoadedGif(40, 20));
  image.SetImageDevicePixelRatio(0.5f);
  image.NaturalSizeChanged();
  EXPECT_EQ(SizeOf(document, u"i"), "20x10");
}

TEST(ReplacedSizesTest, SvgImages) {
  static constexpr struct {
    const char* attributes;
    const char* size;
  } kCases[] = {
      {"", "300x150"},
      {"width='40' height='20'", "40x20"},
      {"width='40'", "40x150"},
      {"height='20'", "300x20"},
      {"width='40' viewBox='0 0 1 2'", "40x80"},
      {"height='20' viewBox='0 0 1 2'", "10x20"},
      // As wide as there is room, for a ratio alone.
      {"viewBox='0 0 2 1'", "400x200"},
      // A percentage is no natural size.
      {"width='50%' height='20'", "300x20"},
  };
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div style='width: 400px'><img id=i></div>");
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.attributes);
    ImageOf(document, u"i")
        .ImageResource()
        ->SetImageResource(LoadedSvg(test.attributes));
    EXPECT_EQ(SizeOf(document, u"i"), test.size);
  }
}

TEST(ReplacedSizesTest, ImageThatFails) {
  const BoxedDocument document(u"<!DOCTYPE html><body><img id=i>");
  LayoutImageResource& image = *ImageOf(document, u"i").ImageResource();
  image.SetImageResource(LoadedGif(40, 20));
  EXPECT_EQ(SizeOf(document, u"i"), "40x20");
  Resource* const broken = StartLoading();
  image.SetImageResource(broken);
  Finish(*broken, "no image", "image/gif");
  EXPECT_TRUE(image.ErrorOccurred());
  EXPECT_FALSE(image.IsSizeAvailable());
  // It keeps the size that it had.
  EXPECT_EQ(SizeOf(document, u"i"), "40x20");
}

// The box takes the image's size as its load ends, and is a client of it until
// then, so that the load goes on.
TEST(ReplacedSizesTest, ImageThatLoads) {
  const BoxedDocument document(u"<!DOCTYPE html><body><img id=i>");
  Resource* const resource = StartLoading();
  ImageOf(document, u"i").ImageResource()->SetImageResource(resource);
  EXPECT_TRUE(resource->HasClients());
  EXPECT_EQ(SizeOf(document, u"i"), "0x0");
  EXPECT_FALSE(document.View().NeedsLayout());
  Finish(*resource, Gif(7, 5), "image/gif");
  EXPECT_TRUE(document.View().NeedsLayout());
  EXPECT_EQ(SizeOf(document, u"i"), "7x5");
  document.SetStyle(u"i", u"display: none");
  document.Update();
  EXPECT_FALSE(resource->HasClients());
}

TEST(ReplacedSizesTest, LayoutOnlyForSizesThatCount) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=d><img id=i></div>");
  const auto show = [&document](uint8_t width, uint8_t height) {
    ImageOf(document, u"i")
        .ImageResource()
        ->SetImageResource(LoadedGif(width, height));
  };
  document.SetStyle(u"i", u"width: 10px; height: 10px");
  EXPECT_EQ(SizeOf(document, u"i"), "10x10");
  show(40, 20);
  EXPECT_FALSE(document.View().NeedsLayout());
  document.SetStyle(u"i", u"width: 10px; height: 10px; max-width: 50%");
  document.Place(u"i");
  show(4, 2);
  EXPECT_TRUE(document.View().NeedsLayout());
  // A flexbox takes the natural size of an item into account in any case.
  document.SetStyle(u"i", u"width: 10px; height: 10px");
  document.SetStyle(u"d", u"display: flex");
  document.Place(u"i");
  show(40, 20);
  EXPECT_TRUE(document.View().NeedsLayout());
}

TEST(ReplacedSizesTest, Orientation) {
  ImageHeader image;
  image.width = 20;
  image.height = 40;
  image.is_transposed = true;
  EXPECT_TRUE(NaturalDimensionsOf(image, kRespectImageOrientation, 1).size ==
              gfx::SizeF(20, 40));
  EXPECT_TRUE(
      NaturalDimensionsOf(image, kDoNotRespectImageOrientation, 2).size ==
      gfx::SizeF(80, 40));
  image.is_transposed = false;
  EXPECT_TRUE(
      NaturalDimensionsOf(image, kDoNotRespectImageOrientation, 1).size ==
      gfx::SizeF(20, 40));
}

TEST(ReplacedSizesTest, Canvas) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><canvas id=c></canvas>"
      u"<canvas id=zoomed width=10 height=20 style='zoom: 3'></canvas>");
  EXPECT_EQ(SizeOf(document, u"c"), "300x150");
  EXPECT_EQ(SizeOf(document, u"zoomed"), "30x60");
  document.ById(u"c").SetAttributeWithoutValidation(u"width", u"20");
  EXPECT_EQ(SizeOf(document, u"c"), "20x150");
  document.SetStyle(u"c", u"width: 40px");
  EXPECT_EQ(SizeOf(document, u"c"), "40x300");
  document.ById(u"c").SetAttributeWithoutValidation(u"height", u"20");
  EXPECT_EQ(SizeOf(document, u"c"), "40x40");
  document.ById(u"c").SetAttributeWithoutValidation(u"height", u"0");
  document.SetStyle(u"c", u"");
  EXPECT_EQ(SizeOf(document, u"c"), "20x0");
}

TEST(ReplacedSizesTest, ObjectViewBox) {
  static constexpr struct {
    std::u16string_view style;
    const char* size;
  } kCases[] = {
      {u"object-view-box: inset(5px 10px)", "20x10"},
      {u"object-view-box: inset(5px 10px); width: 100px", "100x50"},
      {u"object-view-box: inset(0 0 10px); width: 100px", "100x25"},
      {u"object-view-box: inset(25%)", "20x10"},
      {u"object-view-box: inset(-10px)", "60x40"},
      {u"object-view-box: xywh(5px 5px 10px 10px)", "10x10"},
      {u"object-view-box: rect(0 30px 10px 10px)", "20x10"},
      // Its lengths are zoomed as the image is.
      {u"object-view-box: inset(5px 10px); zoom: 2", "40x20"},
      // One without an area counts for nothing.
      {u"object-view-box: inset(10px 0)", "40x20"},
      {u"object-view-box: inset(0 30px)", "40x20"},
  };
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div style='width: 400px'><img id=i>"
      u"<canvas id=c width=100 height=100></canvas>"
      u"<svg id=s width=40 height=20></svg></div>");
  LayoutImageResource& image = *ImageOf(document, u"i").ImageResource();
  image.SetImageResource(LoadedGif(40, 20));
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.size);
    document.SetStyle(u"i", test.style);
    EXPECT_EQ(SizeOf(document, u"i"), test.size);
  }

  // It takes a content with both sizes, and a ratio is none.
  image.SetImageResource(LoadedSvg("viewBox='0 0 2 1'"));
  document.SetStyle(u"i", u"object-view-box: inset(10px)");
  EXPECT_EQ(SizeOf(document, u"i"), "400x200");
  // An <svg> in the document has its own viewBox.
  document.SetStyle(u"s", u"object-view-box: inset(5px 10px)");
  EXPECT_EQ(SizeOf(document, u"s"), "40x20");

  // A new one lays the box out again.
  document.SetStyle(u"c", u"width: 100px");
  EXPECT_EQ(SizeOf(document, u"c"), "100x100");
  document.SetStyle(u"c", u"width: 100px; object-view-box: inset(0 0 50px)");
  EXPECT_EQ(SizeOf(document, u"c"), "100x50");
}

TEST(ReplacedSizesTest, VideoAndEmbed) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><video id=v></video>"
      u"<embed id=e type=text/plain>");
  for (const std::u16string_view id : {u"v", u"e"}) {
    SCOPED_TRACE(id);
    EXPECT_EQ(SizeOf(document, id), "300x150");
    // Neither has a ratio.
    document.SetStyle(id, u"width: 100px");
    EXPECT_EQ(SizeOf(document, id), "100x150");
    // The size that they get for want of a natural one is zoomed too.
    document.SetStyle(id, u"zoom: 2");
    EXPECT_EQ(SizeOf(document, id), "600x300");
  }
}

TEST(ReplacedSizesTest, Poster) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><video id=v poster=https://site.test/p></video>"
      u"<video id=s poster=' '></video><video id=b poster=http://a:b:c/>"
      u"</video>");
  // One that hasn't loaded, one of no URL and one whose URL doesn't parse.
  EXPECT_EQ(SizeOf(document, u"v"), "0x0");
  EXPECT_EQ(SizeOf(document, u"s"), "300x150");
  EXPECT_EQ(SizeOf(document, u"b"), "300x150");

  LayoutImageResource& image = *ImageOf(document, u"v").ImageResource();
  image.SetImageResource(LoadedGif(40, 20));
  EXPECT_EQ(SizeOf(document, u"v"), "40x20");
  document.SetStyle(u"v", u"width: 100px");
  EXPECT_EQ(SizeOf(document, u"v"), "100x50");
  document.SetStyle(u"v", u"zoom: 2");
  EXPECT_EQ(SizeOf(document, u"v"), "80x40");
  document.SetStyle(u"v", u"");

  // One that failed leaves the video no natural size, where an image keeps the
  // size that it had.
  Resource* const broken = StartLoading();
  image.SetImageResource(broken);
  Finish(*broken, "no image", "image/gif");
  EXPECT_EQ(SizeOf(document, u"v"), "300x150");
}

// The first box in that of the pseudo-element.
const LayoutBox& BoxIn(const BoxedDocument& document,
                       std::u16string_view id,
                       PseudoId pseudo_id) {
  const auto* const box = DynamicTo<LayoutBox>(document.ById(id)
                                                   .GetPseudoElement(pseudo_id)
                                                   ->GetLayoutObject()
                                                   ->SlowFirstChild());
  CHECK(box);
  return *box;
}

TEST(ReplacedSizesTest, GeneratedImagesOfContent) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>.g { content: linear-gradient(red, blue) }"
      u"p::before { content: linear-gradient(red, blue); display: block;"
      u" width: 40px; height: 20px }</style>"
      u"<body><p id=p></p><img id=i class=g><b id=b class=g>x</b>"
      u"<video id=v class=g></video>");
  // It is as large as the pseudo-element, and 0 by 0 on an element.
  document.Update();
  document.Place(u"p");
  EXPECT_TRUE(BoxIn(document, u"p", kPseudoIdBefore).StitchedSize() ==
              PhysicalSize(LayoutUnit(40), LayoutUnit(20)));
  EXPECT_EQ(SizeOf(document, u"b"), "0x0");
  EXPECT_EQ(SizeOf(document, u"i"), "0x0");
  EXPECT_TRUE(ImageOf(document, u"i").IsGeneratedContent());
  EXPECT_TRUE(ImageOf(document, u"b").IsGeneratedContent());
  EXPECT_EQ(SizeOf(document, u"v"), "0x0");
  EXPECT_TRUE(ImageOf(document, u"v").IsGeneratedContent());
  EXPECT_FALSE(ImageOf(document, u"v").IsVideo());
  EXPECT_TRUE(ImageOf(document, u"v").IsImage());
  // A zoom alone lets it have the default size.
  document.SetStyle(u"b", u"zoom: 2");
  EXPECT_EQ(SizeOf(document, u"b"), "600x300");
  // With another item in its `content`, an img is a box like any other.
  document.SetStyle(u"i", u"content: linear-gradient(red, blue) 'x'");
  document.Update();
  EXPECT_FALSE(document.ById(u"i").GetLayoutObject()->IsLayoutReplaced());
  document.SetStyle(u"i", u"content: normal");
  EXPECT_FALSE(ImageOf(document, u"i").IsGeneratedContent());
  EXPECT_EQ(SizeOf(document, u"i"), "0x0");
  document.SetStyle(u"v", u"content: normal");
  EXPECT_TRUE(ImageOf(document, u"v").IsVideo());
  EXPECT_FALSE(ImageOf(document, u"v").IsImage());
  EXPECT_EQ(SizeOf(document, u"v"), "300x150");
}

TEST(ReplacedSizesTest, GeneratedImageOfMarker) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>ol { list-style-image:"
      u" linear-gradient(red, blue) } .y::marker { content: 'y' }</style>"
      u"<body><ol><li id=a>x</li><li id=b style='list-style-position: inside'>"
      u"x</li></ol>");
  document.Place(u"a");
  for (const std::u16string_view id : {u"a", u"b"}) {
    SCOPED_TRACE(id);
    const LayoutBox& image = BoxIn(document, id, kPseudoIdMarker);
    EXPECT_TRUE(image.IsLayoutImage());
    // A square of half the font's ascent.
    const LayoutUnit ascent = image.Style()
                                  .GetFont()
                                  ->GetFont()
                                  .PrimaryFont()
                                  .metrics()
                                  .GetFontHeight()
                                  .ascent;
    EXPECT_TRUE(image.StitchedSize() == PhysicalSize(ascent / 2, ascent / 2));
  }
  document.SetStyle(u"a", u"list-style-image: none");
  EXPECT_EQ(document.Boxes(),
            "ol(li#a(::marker('1. ') 'x') li#b(::marker(*) 'x'))");

  // The margin that an image has inside goes with the image.
  const auto margin = [&document] {
    document.Update();
    return document.ById(u"b")
        .GetPseudoElement(kPseudoIdMarker)
        ->GetLayoutObject()
        ->Style()
        .MarginRight();
  };
  EXPECT_TRUE(margin() == Length::Fixed(7));
  document.ById(u"b").SetAttributeWithoutValidation(u"class", u"y");
  EXPECT_TRUE(margin() == Length::Fixed(0));
}

// The text of a marker, the image of an img and a video come back once the
// style's image has failed, as this one does at once for its URL.
TEST(ReplacedSizesTest, StyleImagesThatFail) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>.g { content: url(http://a:b:c/) }"
      u"ol { list-style-image: url(http://a:b:c/) }</style>"
      u"<body><ol><li id=a>x</li></ol><img id=i class=g><b id=b class=g>x</b>"
      u"<video id=v class=g></video>");
  document.Update();
  EXPECT_TRUE(BoxIn(document, u"a", kPseudoIdMarker).IsLayoutImage());
  EXPECT_TRUE(ImageOf(document, u"i").IsGeneratedContent());
  EXPECT_FALSE(ImageOf(document, u"v").IsVideo());
  BoxTree& tree = *document.View().GetBoxTree();
  EXPECT_FALSE(tree.HasFailedImage());
  tree.LoadImages();
  EXPECT_TRUE(tree.HasFailedImage());
  document.Update();
  EXPECT_FALSE(tree.HasFailedImage());
  EXPECT_FALSE(ImageOf(document, u"i").IsGeneratedContent());
  EXPECT_TRUE(ImageOf(document, u"b").IsGeneratedContent());
  EXPECT_EQ(SizeOf(document, u"b"), "0x0");
  EXPECT_EQ(SizeOf(document, u"v"), "300x150");
  EXPECT_EQ(document.Boxes(),
            "ol(li#a(::marker('1. ') 'x')) *(img#i b#b video#v)");
}

TEST(ReplacedSizesTest, ConcreteObjectSizes) {
  static constexpr gfx::SizeF kDefault(300, 150);
  EXPECT_TRUE(ConcreteObjectSize(NaturalSizingInfo::None(), kDefault) ==
              kDefault);
  EXPECT_TRUE(ConcreteObjectSize(NaturalSizingInfo::MakeFixed(gfx::SizeF(7, 5)),
                                 kDefault) == gfx::SizeF(7, 5));
  NaturalSizingInfo sizing_info = NaturalSizingInfo::None();
  // The largest of the ratio that the default holds.
  sizing_info.aspect_ratio = gfx::SizeF(4, 1);
  EXPECT_TRUE(ConcreteObjectSize(sizing_info, kDefault) == gfx::SizeF(300, 75));
  sizing_info.aspect_ratio = gfx::SizeF(1, 1);
  EXPECT_TRUE(ConcreteObjectSize(sizing_info, kDefault) ==
              gfx::SizeF(150, 150));
  sizing_info.size = gfx::SizeF(40, 0);
  sizing_info.has_width = true;
  EXPECT_TRUE(ConcreteObjectSize(sizing_info, kDefault) == gfx::SizeF(40, 40));
  sizing_info.aspect_ratio = gfx::SizeF();
  EXPECT_TRUE(ConcreteObjectSize(sizing_info, kDefault) == gfx::SizeF(40, 150));

  PhysicalNaturalSizingInfo physical = PhysicalNaturalSizingInfo::None();
  physical.aspect_ratio = PhysicalSize(LayoutUnit(1), LayoutUnit(2));
  EXPECT_TRUE(ConcreteObjectSize(physical,
                                 PhysicalSize(LayoutUnit(7), LayoutUnit(7))) ==
              PhysicalSize(LayoutUnit(3.5), LayoutUnit(7)));
}

}  // namespace

}  // namespace mitto
