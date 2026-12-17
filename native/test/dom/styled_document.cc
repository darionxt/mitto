#include "mitto/test/dom/styled_document.h"

#include "base/check.h"
#include "mitto/css/media_values.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/page_messages.h"
#include "mitto/style/computed_style.h"

namespace mitto {

StyledDocument::StyledDocument(std::u16string_view markup,
                               const StyledDocumentOptions& options)
    : document_(markup) {
  PageStart start;
  start.locale = "en-US";
  start.navigator.languages = "en-US,en";
  start.navigator.user_agent_data.platform_version = options.platform_version;
  start.viewport_width = 800;
  start.viewport_height = 600;
  start.scale = options.scale;
  start.contrast_theme = options.contrast_theme;
  MediaValues media;
  media.media_type = "screen";
  media.viewport_width = start.viewport_width;
  media.viewport_height = start.viewport_height;
  media.device_pixel_ratio = static_cast<float>(options.scale);
  media.preferred_color_scheme =
      options.prefers_dark ? MediaColorScheme::kDark : MediaColorScheme::kLight;
  document_->EnsureStyleEngine(start, media);
}

StyledDocument::~StyledDocument() = default;

StyleEngine& StyledDocument::Engine() const {
  return *document_->GetStyleEngine();
}

Element& StyledDocument::ById(std::u16string_view id) const {
  return document_.ById(id);
}

Element& StyledDocument::ById(std::u16string_view host,
                              std::u16string_view id) const {
  return document_.ById(host, id);
}

const ComputedStyle& StyledDocument::StyleOf(Element& element) const {
  const ComputedStyle* const style = Engine().EnsureComputedStyle(element);
  CHECK(style);
  return *style;
}

const ComputedStyle& StyledDocument::StyleOf(std::u16string_view id) const {
  return StyleOf(ById(id));
}

const ComputedStyle& StyledDocument::RootStyle() const {
  return StyleOf(*document_->DocumentElement());
}

}  // namespace mitto
