#include "mitto/request_client.h"

namespace mitto {

bool RequestClient::HoldsRedirect(const GURL& new_url,
                                  bool insecure_scheme_was_upgraded) {
  return false;
}

}  // namespace mitto
