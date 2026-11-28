/*
 * Copyright (C) 2007 Apple Inc. All rights reserved.
 * Copyright (C) 2007, 2008, 2009 Apple Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1.  Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 * 2.  Redistributions in binary form must reproduce the above copyright
 *     notice, this list of conditions and the following disclaimer in the
 *     documentation and/or other materials provided with the distribution.
 * 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
 *     its contributors may be used to endorse or promote products derived
 *     from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "mitto/dom/xslt_unicode_sort.h"

#include <libxslt/templates.h>
#include <libxslt/xsltutils.h>

#include <array>
#include <memory>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "third_party/icu/source/common/unicode/uloc.h"
#include "third_party/icu/source/i18n/unicode/ucol.h"

namespace mitto {

namespace {

class UCollatorDeleter {
 public:
  void operator()(UCollator* collator) { ucol_close(collator); }
};

struct UCollatorHolder {
  std::unique_ptr<UCollator, UCollatorDeleter> collator;
  std::array<char, ULOC_FULLNAME_CAPACITY> equivalent_locale = {};
  bool lower_first = false;

  operator UCollator*() const { return collator.get(); }
};

const xmlChar* ToXmlChar(const char* string) {
  return reinterpret_cast<const xmlChar*>(string);
}

// A string of libxslt's as Blink's String::FromUTF8() reads it: none for null
// or for bytes that are not UTF-8.
std::u16string FromUtf8(const xmlChar* string) {
  if (!string) {
    return std::u16string();
  }
  const std::string_view utf8(reinterpret_cast<const char*>(string));
  if (!base::IsStringUTF8AllowingNoncharacters(utf8)) {
    return std::u16string();
  }
  return base::UTF8ToUTF16(utf8);
}

int Collate(const UCollatorHolder& collator,
            const xmlChar* first,
            const xmlChar* second) {
  const std::u16string string1 = FromUtf8(first);
  const std::u16string string2 = FromUtf8(second);
  return ucol_strcoll(
      collator, string1.data(), base::checked_cast<int32_t>(string1.size()),
      string2.data(), base::checked_cast<int32_t>(string2.size()));
}

// How two results of a numeric sort compare, with NaN below any number, as
// XSLT says.
int CompareNumbers(xmlXPathObjectPtr first, xmlXPathObjectPtr second) {
  if (xmlXPathIsNaN(first->floatval)) {
    return xmlXPathIsNaN(second->floatval) ? 0 : -1;
  }
  if (xmlXPathIsNaN(second->floatval)) {
    return 1;
  }
  if (first->floatval == second->floatval) {
    return 0;
  }
  return first->floatval > second->floatval ? 1 : -1;
}

}  // namespace

// Blink's, from libxslt 1.1.22's default and its xsltICUSort.c example.
void XsltUnicodeSortFunction(xsltTransformContextPtr context,
                             xmlNodePtr* sorts_pointer,
                             int nbsorts) {
  xsltStylePreCompPtr comp = nullptr;
  std::array<xmlXPathObjectPtr*, XSLT_MAX_SORT> results_tab;
  std::array<int, XSLT_MAX_SORT> tempstype;
  std::array<int, XSLT_MAX_SORT> temporder;

  if (!context || !sorts_pointer || nbsorts <= 0 || nbsorts >= XSLT_MAX_SORT) {
    return;
  }

  // SAFETY: `sorts_pointer` points to `nbsorts` elements.
  const auto sorts = UNSAFE_BUFFERS(
      base::span(base::unchecked, sorts_pointer, static_cast<size_t>(nbsorts)));

  if (!sorts[0]) {
    return;
  }
  comp = static_cast<xsltStylePreCompPtr>(sorts[0]->psvi);
  if (!comp) {
    return;
  }

  xmlNodeSetPtr const list = context->nodeList;
  if (!list || list->nodeNr <= 1) {
    // Nothing to do.
    return;
  }

  for (int j = 0; j < nbsorts; ++j) {
    comp = static_cast<xsltStylePreCompPtr>(sorts[j]->psvi);
    tempstype[j] = 0;
    if (!comp->stype && comp->has_stype) {
      comp->stype = xsltEvalAttrValueTemplate(
          context, sorts[j], ToXmlChar("data-type"), XSLT_NAMESPACE);
      if (comp->stype) {
        tempstype[j] = 1;
        if (xmlStrEqual(comp->stype, ToXmlChar("text"))) {
          comp->number = 0;
        } else if (xmlStrEqual(comp->stype, ToXmlChar("number"))) {
          comp->number = 1;
        } else {
          UNSAFE_TODO(xsltTransformError(
              context, nullptr, sorts[j],
              "xsltDoSortFunction: no support for data-type = %s\n",
              comp->stype));
          // The default.
          comp->number = 0;
        }
      }
    }
    temporder[j] = 0;
    if (!comp->order && comp->has_order) {
      comp->order = xsltEvalAttrValueTemplate(
          context, sorts[j], ToXmlChar("order"), XSLT_NAMESPACE);
      if (comp->order) {
        temporder[j] = 1;
        if (xmlStrEqual(comp->order, ToXmlChar("ascending"))) {
          comp->descending = 0;
        } else if (xmlStrEqual(comp->order, ToXmlChar("descending"))) {
          comp->descending = 1;
        } else {
          UNSAFE_TODO(xsltTransformError(
              context, nullptr, sorts[j],
              "xsltDoSortFunction: invalid value %s for order\n", comp->order));
          // The default.
          comp->descending = 0;
        }
      }
    }
  }

  const size_t len = static_cast<size_t>(list->nodeNr);

  results_tab[0] = xsltComputeSortResult(context, sorts[0]);
  for (int i = 1; i < XSLT_MAX_SORT; ++i) {
    results_tab[i] = nullptr;
  }

  if (!results_tab[0]) {
    return;
  }

  // SAFETY: xsltComputeSortResult() returns as many results as the list has
  // nodes, `len`.
  const auto results =
      UNSAFE_BUFFERS(base::span(base::unchecked, results_tab[0], len));

  comp = static_cast<xsltStylePreCompPtr>(sorts[0]->psvi);
  const int descending = comp->descending;
  const int number = comp->number;

  // The language goes where ICU takes a locale, which it reads leniently, as
  // both "en-US" and "en_US", so that an author can name rules beyond the
  // language, such as "de_DE@collation=phonebook".
  const char* const lang =
      comp->has_lang ? reinterpret_cast<const char*>(comp->lang) : "en";

  UErrorCode status = U_ZERO_ERROR;
  std::array<char, ULOC_FULLNAME_CAPACITY> equivalent_locale = {};

  UBool is_available;
  ucol_getFunctionalEquivalent(equivalent_locale.data(), ULOC_FULLNAME_CAPACITY,
                               "collation", lang, &is_available, &status);
  if (U_FAILURE(status)) {
    base::span(equivalent_locale)
        .copy_prefix_from(base::span_with_nul_from_cstring("root"));
    status = U_ZERO_ERROR;
  }

  // The last collator, which the next sort of the same locale and case order
  // takes again.
  static base::NoDestructor<std::unique_ptr<UCollatorHolder>> cached_collator;
  std::unique_ptr<UCollatorHolder> collator;
  if (*cached_collator &&
      std::string_view((*cached_collator)->equivalent_locale.data()) ==
          std::string_view(equivalent_locale.data()) &&
      (*cached_collator)->lower_first == comp->lower_first) {
    collator = std::move(*cached_collator);
  } else {
    collator = std::make_unique<UCollatorHolder>();
    collator->equivalent_locale = equivalent_locale;
    collator->lower_first = comp->lower_first;

    collator->collator.reset(ucol_open(lang, &status));
    if (U_FAILURE(status)) {
      status = U_ZERO_ERROR;
      collator->collator.reset(ucol_open("", &status));
    }
    DCHECK(U_SUCCESS(status));
    ucol_setAttribute(*collator, UCOL_CASE_FIRST,
                      comp->lower_first ? UCOL_LOWER_FIRST : UCOL_UPPER_FIRST,
                      &status);
    DCHECK(U_SUCCESS(status));
    ucol_setAttribute(*collator, UCOL_NORMALIZATION_MODE, UCOL_ON, &status);
    DCHECK(U_SUCCESS(status));
  }

  // Shell's sort of the node-set.
  for (size_t incr = len / 2; incr > 0; incr /= 2) {
    for (size_t i = incr; i < len; ++i) {
      // `i` and `incr` are at most `len`, an int's, so their difference fits
      // in an int.
      int j = static_cast<int>(i - incr);
      if (!results[i]) {
        continue;
      }

      while (j >= 0) {
        int tst;
        if (!results[j]) {
          tst = 1;
        } else {
          if (number) {
            tst = CompareNumbers(results[j], results[j + incr]);
          } else {
            tst = Collate(*collator, results[j]->stringval,
                          results[j + incr]->stringval);
          }
          if (descending) {
            tst = -tst;
          }
        }
        if (tst == 0) {
          // The sorts after the first decide.
          int depth = 1;
          while (depth < nbsorts) {
            if (!sorts[depth]) {
              break;
            }
            comp = static_cast<xsltStylePreCompPtr>(sorts[depth]->psvi);
            if (!comp) {
              break;
            }
            const int desc = comp->descending;
            const int numb = comp->number;

            // The results of the next sort for the whole set.
            if (!results_tab[depth]) {
              results_tab[depth] = xsltComputeSortResult(context, sorts[depth]);
            }
            xmlXPathObjectPtr* const res_pointer = results_tab[depth];
            if (!res_pointer) {
              break;
            }

            // SAFETY: as many as the list has nodes, as above.
            const auto res =
                UNSAFE_BUFFERS(base::span(base::unchecked, res_pointer, len));
            if (!res[j]) {
              if (res[j + incr]) {
                tst = 1;
              }
            } else if (!res[j + incr]) {
              // A key that failed to evaluate, which Blink's copy would read,
              // as libxslt's own sort does not.
              tst = -1;
            } else {
              if (numb) {
                tst = CompareNumbers(res[j], res[j + incr]);
              } else {
                tst = Collate(*collator, res[j]->stringval,
                              res[j + incr]->stringval);
              }
              if (desc) {
                tst = -tst;
              }
            }

            // If this sort cannot tell them apart either, the next one may.
            if (tst != 0) {
              break;
            }
            ++depth;
          }
        }
        if (tst == 0) {
          tst = results[j]->index > results[j + incr]->index;
        }
        if (tst > 0) {
          std::swap(results[j], results[j + incr]);

          CHECK_LT(j + incr, base::checked_cast<size_t>(list->nodeNr));
          // SAFETY: the CHECK above holds.
          UNSAFE_BUFFERS({
            xmlNodePtr const node = list->nodeTab[j];
            list->nodeTab[j] = list->nodeTab[j + incr];
            list->nodeTab[j + incr] = node;
          });
          int depth = 1;
          while (depth < nbsorts) {
            if (!sorts[depth]) {
              break;
            }
            if (!results_tab[depth]) {
              break;
            }
            xmlXPathObjectPtr* const res = results_tab[depth];

            // SAFETY: j + incr is less than len.
            UNSAFE_BUFFERS({
              xmlXPathObjectPtr const tmp = res[j];
              res[j] = res[j + incr];
              res[j + incr] = tmp;
            });
            ++depth;
          }
          j -= static_cast<int>(incr);
        } else {
          break;
        }
      }
    }
  }

  for (int j = 0; j < nbsorts; ++j) {
    comp = static_cast<xsltStylePreCompPtr>(sorts[j]->psvi);
    if (tempstype[j] == 1) {
      // The data-type is evaluated again each time.
      xmlFree(const_cast<xmlChar*>(comp->stype));
      comp->stype = nullptr;
    }
    if (temporder[j] == 1) {
      // So is the order.
      xmlFree(const_cast<xmlChar*>(comp->order));
      comp->order = nullptr;
    }
    if (results_tab[j]) {
      for (size_t i = 0; i < len; ++i) {
        // SAFETY: j is below nbsorts, which is below XSLT_MAX_SORT, and
        // xsltComputeSortResult() gave `len` results.
        xmlXPathFreeObject(UNSAFE_BUFFERS(results_tab[j][i]));
      }
      xmlFree(results_tab[j]);
    }
  }

  *cached_collator = std::move(collator);
}

}  // namespace mitto
