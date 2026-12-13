// What a Page's windows share of their browsing instances, as Chrome's
// browser keeps BrowsingInstances for a tab and the windows that its pages
// open: the numbers that name them and the browsing context groups that Blink
// links related pages in, and what each browsing instance has fixed of each
// origin's agent cluster.

#ifndef MITTO_PAGE_BROWSING_CONTEXT_GROUPS_H_
#define MITTO_PAGE_BROWSING_CONTEXT_GROUPS_H_

#include <stdint.h>

#include "mitto/page/origin_agent_cluster.h"

namespace mitto {

class BrowsingContextGroups final {
 public:
  BrowsingContextGroups();

  BrowsingContextGroups(const BrowsingContextGroups&) = delete;
  BrowsingContextGroups& operator=(const BrowsingContextGroups&) = delete;

  ~BrowsingContextGroups();

  // The browsing instance of the Page's own window's first document.
  static constexpr uint64_t kFirstBrowsingInstance = 1;
  // The browsing context group of the Page's own window, and of each window
  // that one of its pages opens with an opener.
  static constexpr uint64_t kFirstGroup = 1;

  // The number of a new browsing instance, larger than each before it, as a
  // proactive swap, a traversal to an entry whose instance has gone, or a
  // window with no opener takes one.
  uint64_t NewBrowsingInstance() { return ++last_browsing_instance_; }
  // The last that NewBrowsingInstance() gave, which a commit may take next.
  uint64_t last_browsing_instance() const { return last_browsing_instance_; }

  // The number of a new browsing context group, as Blink's Page links the
  // pages that open each other, for a window with no opener.
  uint64_t NewGroup() { return ++last_group_; }

  // What each browsing instance keeps of its origins' agent clusters.
  OriginAgentClusters& origin_agent_clusters() {
    return origin_agent_clusters_;
  }

 private:
  uint64_t last_browsing_instance_ = kFirstBrowsingInstance;
  uint64_t last_group_ = kFirstGroup;
  OriginAgentClusters origin_agent_clusters_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_BROWSING_CONTEXT_GROUPS_H_
