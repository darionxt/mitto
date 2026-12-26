// Which tree a style sheet is of, a document's or a shadow root's, for the
// names that only its own tree and those in it know.
//
// Blink's names hold the tree itself. The styles here are not the garbage
// collector's, so they hold a number that no other tree has, even after the
// tree is gone.

#ifndef MITTO_STYLE_STYLE_TREE_ID_H_
#define MITTO_STYLE_STYLE_TREE_ID_H_

#include "base/types/id_type.h"

namespace mitto {

// Null for what no author's sheet says.
using StyleTreeId = base::IdTypeU64<class StyleTreeIdTag>;

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_TREE_ID_H_
