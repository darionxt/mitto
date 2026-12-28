// Copyright 2020 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: content/browser/renderer_host/data_transfer_util.cc
// Upstream: content/browser/web_contents/web_contents_view_aura.cc
// Upstream: ui/base/dragdrop/os_exchange_data_provider_win.cc

#include "mitto/dom/drop_data.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/data_object.h"
#include "mitto/dom/data_object_item.h"
#include "url/gurl.h"

namespace mitto {
namespace {

constexpr char16_t kMimeTypePlainText[] = u"text/plain";
constexpr char16_t kMimeTypeUriList[] = u"text/uri-list";
constexpr char16_t kMimeTypeHtml[] = u"text/html";
constexpr char16_t kMimeTypeDownloadUrl[] = u"downloadurl";

// The URLs of a text/uri-list, with RFC 2483 support.
std::vector<GURL> ParseUriList(std::u16string_view uri_list) {
  std::vector<GURL> urls;
  for (const std::u16string_view line :
       base::SplitStringPiece(uri_list, u"\r\n", base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    // Skip comment lines as per RFC 2483
    if (line.starts_with(u'#')) {
      continue;
    }
    GURL url(line);
    if (url.is_valid()) {
      urls.push_back(std::move(url));
    }
  }
  return urls;
}

// The text that OSExchangeDataProviderWin::SetURLs() adds behind that of the
// page: several URLs have their titles between them, which are empty.
std::u16string TextOfUrls(const std::vector<GURL>& urls) {
  if (urls.size() == 1) {
    return base::UTF8ToUTF16(urls.front().spec());
  }
  std::string text;
  for (const GURL& url : urls) {
    base::StrAppend(&text, {text.empty() ? "" : "\n", url.spec(), "\n"});
  }
  return base::UTF8ToUTF16(text);
}

// OSExchangeDataProviderWin::GetPlainTextURL().
std::optional<GURL> UrlOfText(std::u16string_view text) {
  GURL url(text);
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return std::nullopt;
  }
  return url;
}

}  // namespace

DropData::DropData() = default;

DropData::DropData(DataObject& data) {
  for (uint32_t i = 0; i < data.length(); ++i) {
    const DataObjectItem* const item = data.Item(i);
    if (item->Kind() != DataObjectItem::kStringKind) {
      continue;
    }
    const std::u16string& type = item->GetType();
    if (type == kMimeTypePlainText) {
      text = item->GetAsString();
    } else if (type == kMimeTypeUriList) {
      urls = ParseUriList(item->GetAsString());
    } else if (type == kMimeTypeHtml) {
      html = item->GetAsString();
    } else if (type != kMimeTypeDownloadUrl) {
      custom_data.emplace_back(type, item->GetAsString());
    }
  }
  if (!text && !urls.empty()) {
    text = TextOfUrls(urls);
  }
  if (text && text->empty()) {
    text = std::nullopt;
  }
  // OSExchangeDataProviderWin::GetURLs(): a text that is a URL is one too.
  if (text && urls.empty()) {
    if (std::optional<GURL> url = UrlOfText(*text)) {
      urls.push_back(*std::move(url));
    }
  }
  if (html && html->empty()) {
    html = std::nullopt;
  }
}

DropData::DropData(const DropData&) = default;
DropData::DropData(DropData&&) = default;
DropData& DropData::operator=(const DropData&) = default;
DropData& DropData::operator=(DropData&&) = default;
DropData::~DropData() = default;

DataObject* DropData::ToDataObject() const {
  DataObject* const data = DataObject::Create();
  if (text) {
    data->SetData(kMimeTypePlainText, *text);
  }
  if (!urls.empty()) {
    // Merge all URLs into a single item with CRLF as separator.
    // This is the format used by the text/uri-list MIME type.
    std::string merged_urls;
    for (const GURL& url : urls) {
      base::StrAppend(&merged_urls,
                      {merged_urls.empty() ? "" : "\r\n", url.spec()});
    }
    data->SetData(kMimeTypeUriList, base::UTF8ToUTF16(merged_urls));
  }
  if (html) {
    data->SetData(kMimeTypeHtml, *html);
  }
  for (const auto& [type, value] : custom_data) {
    data->SetData(type, value);
  }
  return data;
}

}  // namespace mitto
