// Copyright 2018 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The URL that Chrome loads in place of a legacy Flash video embed, which an
// object or an embed asks for as an HTML document, as Chrome's renderer
// client rewrites one of YouTube, Dailymotion or Vimeo.
//
// Upstream: chrome/renderer/media/flash_embed_rewrite.cc
// Upstream: chrome/renderer/chrome_content_renderer_client.cc

#ifndef MITTO_DOM_FLASH_EMBED_REWRITE_H_
#define MITTO_DOM_FLASH_EMBED_REWRITE_H_

class GURL;

namespace mitto {

// ChromeContentRendererClient::OverrideFlashEmbedWithHTML(): the HTML
// player's URL for a Flash embed's `url`, or an empty one for a URL that
// does not parse or that is no such embed.
GURL OverrideFlashEmbedWithHtml(const GURL& url);

}  // namespace mitto

#endif  // MITTO_DOM_FLASH_EMBED_REWRITE_H_
