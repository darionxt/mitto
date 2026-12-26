#ifndef MITTO_DOM_SVG_LENGTH_MODE_H_
#define MITTO_DOM_SVG_LENGTH_MODE_H_

namespace mitto {

// Which size of the viewport a percentage is of. kOther is for lengths that are
// neither horizontal nor vertical, such as a circle's radius.
enum class SVGLengthMode { kWidth, kHeight, kOther };

}  // namespace mitto

#endif  // MITTO_DOM_SVG_LENGTH_MODE_H_
