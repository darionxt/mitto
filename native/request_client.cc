#include "mitto/request_client.h"

namespace mitto {

bool RequestClient::HoldsRedirect(const GURL& new_url) {
  return false;
}

}  // namespace mitto
