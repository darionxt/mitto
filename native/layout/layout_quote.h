// The box of a quotation mark that `content` asks for, with the mark as a text
// in it. Which mark it is goes by the `quotes` of its style, or its language,
// and by how many quotes are open before it in the document, which BoxTree
// counts.
//
// Upstream: third_party/blink/renderer/core/layout/layout_quote.h
// Upstream: third_party/blink/renderer/core/layout/layout_quote.cc
// Upstream: third_party/blink/renderer/platform/text/layout_locale.cc

#ifndef MITTO_LAYOUT_LAYOUT_QUOTE_H_
#define MITTO_LAYOUT_LAYOUT_QUOTE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value_id.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/quotes_data.h"

namespace mitto {

class Document;

class LayoutQuote final : public LayoutInline {
 public:
  // `quote` is kOpenQuote, kCloseQuote, or one of the two that only count.
  LayoutQuote(Document& document, CssValueId quote);

  const char* GetName() const override;

  // How many quotes are open before it, and how many after it.
  void SetDepth(int depth);
  int GetNextDepth() const;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

 private:
  void UpdateText();
  std::u16string ComputeText() const;
  scoped_refptr<const QuotesData> GetQuotesData() const;

  const CssValueId quote_;
  int depth_ = 0;
};

template <>
struct DowncastTraits<LayoutQuote> {
  static bool AllowFrom(const LayoutObject& object) { return object.IsQuote(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_QUOTE_H_
