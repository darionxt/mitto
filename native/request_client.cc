// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/request_client.h"

namespace mitto {

bool RequestClient::HoldsRedirect(const GURL& new_url,
                                  bool insecure_scheme_was_upgraded) {
  return false;
}

}  // namespace mitto
