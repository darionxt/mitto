// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: chrome/renderer/media/flash_embed_rewrite.cc

#include "mitto/dom/flash_embed_rewrite.h"

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "url/gurl.h"

namespace mitto {

namespace {

// FlashEmbedRewrite::RewriteYouTubeFlashEmbedURL(): youtube.com/v/VIDEO_ID
// goes to /embed/VIDEO_ID, its parameters put right where the first of them
// begins with "&", as Flash's player put them right.
GURL RewriteYouTubeFlashEmbedUrl(const GURL& url) {
  if (!base::StartsWith(url.GetPath(), "/v/")) {
    return GURL();
  }
  std::string url_str = url.spec();
  const size_t index = url_str.find_first_of("&?");
  if (index != std::string::npos && url_str.at(index) == '&') {
    // "?" comes before all parameters, and "&" before each after the first.
    url_str.replace(index, 1, "?");
    for (size_t pos = index + 1;
         (pos = url_str.find('?', pos)) != std::string::npos; pos += 1) {
      url_str.replace(pos, 1, "&");
    }
  }
  const GURL corrected_url(url_str);
  std::string path = corrected_url.GetPath();
  // The path that the fixes left still starts with /v/.
  if (!base::StartsWith(path, "/v/")) {
    return GURL();
  }
  path.replace(0, 3, "/embed/");
  GURL::Replacements replacements;
  replacements.SetPathStr(path);
  return corrected_url.ReplaceComponents(replacements);
}

// FlashEmbedRewrite::RewriteDailymotionFlashEmbedURL(): /swf/ and
// /swf/video/ go to /embed/video/.
GURL RewriteDailymotionFlashEmbedUrl(const GURL& url) {
  if (!base::StartsWith(url.GetPath(), "/swf/")) {
    return GURL();
  }
  std::string path = url.GetPath();
  const size_t replace_length = path.find("/swf/video/") == 0 ? 11 : 5;
  path.replace(0, replace_length, "/embed/video/");
  GURL::Replacements replacements;
  replacements.SetPathStr(path);
  return url.ReplaceComponents(replacements);
}

// FlashEmbedRewrite::RewriteVimeoFlashEmbedURL(): /moogaloop.swf?clip_id=XXX
// goes to player.vimeo.com/video/XXX.
GURL RewriteVimeoFlashEmbedUrl(const GURL& url) {
  if (!base::StartsWith(url.path(), "/moogaloop.swf")) {
    return GURL();
  }
  const std::string_view url_str = url.spec();
  size_t clip_id_start = url_str.find("clip_id=");
  if (clip_id_start == std::string_view::npos) {
    return GURL();
  }
  clip_id_start += 8;
  const size_t clip_id_end = url_str.find('&', clip_id_start);
  const std::string_view clip_id =
      url_str.substr(clip_id_start, clip_id_end - clip_id_start);
  return GURL(
      base::StrCat({url.scheme(), "://player.vimeo.com/video/", clip_id}));
}

}  // namespace

GURL OverrideFlashEmbedWithHtml(const GURL& url) {
  if (!url.is_valid()) {
    return GURL();
  }
  // FlashEmbedRewrite::RewriteFlashEmbedURL().
  if (url.DomainIs("youtube.com") || url.DomainIs("youtube-nocookie.com")) {
    return RewriteYouTubeFlashEmbedUrl(url);
  }
  if (url.DomainIs("dailymotion.com")) {
    return RewriteDailymotionFlashEmbedUrl(url);
  }
  if (url.DomainIs("vimeo.com")) {
    return RewriteVimeoFlashEmbedUrl(url);
  }
  return GURL();
}

}  // namespace mitto
