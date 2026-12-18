// The tests of the properties of layout: alignment, anchors, animations and
// timelines, grids, gaps and their rules, flexible boxes, containers, pages and
// scrolling. Blink tests most of their parsing in Web Platform Tests alone, so
// the texts here are those that Chrome for Testing 157 gave for each
// declaration, with no shorthand put together.

#include "mitto/css/css_grid_values.h"
#include "mitto/test/css/declaration_expectations.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

TEST(CssLayoutPropertiesTest, Alignment) {
  ExpectDeclarations({
      {u"align-content: normal;"},
      {u"align-content: center;"},
      {u"align-content: safe center;"},
      {u"align-content: space-between;"},
      {u"align-content: first baseline", u"align-content: baseline;"},
      {u"align-content: baseline;"},
      {u"align-content: unsafe flex-end;"},
      {u"justify-content: left;"},
      {u"justify-content: safe right;"},
      {u"justify-content: stretch;"},
      {u"align-items: normal;"},
      {u"align-items: self-start;"},
      {u"align-items: last baseline;"},
      {u"align-items: safe self-end;"},
      {u"align-self: auto;"},
      {u"align-self: anchor-center;"},
      {u"align-self: unsafe anchor-center;"},
      {u"justify-self: left;"},
      {u"justify-self: auto;"},
      {u"justify-items: legacy;"},
      {u"justify-items: legacy left;"},
      {u"justify-items: center legacy", u"justify-items: legacy center;"},
      {u"justify-items: right;"},
      {u"place-content: center",
       u"align-content: center; justify-content: center;"},
      {u"place-content: first baseline",
       u"align-content: baseline; justify-content: start;"},
      {u"place-content: first baseline left",
       u"align-content: baseline; justify-content: left;"},
      {u"place-content: start end",
       u"align-content: start; justify-content: end;"},
      {u"place-items: center", u"align-items: center; justify-items: center;"},
      {u"place-items: center legacy",
       u"align-items: center; justify-items: legacy;"},
      {u"place-items: baseline legacy left",
       u"align-items: baseline; justify-items: legacy left;"},
      {u"place-self: auto", u"align-self: auto; justify-self: auto;"},
      {u"place-self: auto left", u"align-self: auto; justify-self: left;"},
      {u"align-content: first center", u"align-content: center;"},
  });
  ExpectRefused({u"align-content: last baseline",
                 u"align-content: auto",
                 u"align-content: left",
                 u"align-content: legacy",
                 u"align-content: center safe",
                 u"align-content: safe baseline",
                 u"align-content: safe stretch",
                 u"align-content: baseline first",
                 u"align-content: safe unsafe center",
                 u"justify-content: baseline",
                 u"justify-content: first baseline",
                 u"justify-content: self-start",
                 u"align-items: auto",
                 u"align-items: left",
                 u"align-items: legacy",
                 u"align-items: space-between",
                 u"align-self: normal auto",
                 u"justify-items: auto",
                 u"justify-items: legacy safe left",
                 u"justify-items: legacy start",
                 u"justify-items: legacy legacy",
                 u"justify-self: legacy",
                 u"place-content: center center center",
                 u"place-content: baseline safe",
                 u"place-content: baseline unsafe",
                 u"place-content: center safe",
                 u"place-items: auto",
                 u"place-content: start / end"});
}

TEST(CssLayoutPropertiesTest, Anchors) {
  ExpectDeclarations({
      {u"anchor-name: none;"},
      {u"anchor-name: --a;"},
      {u"anchor-name: --a, --B;"},
      {u"anchor-scope: none;"},
      {u"anchor-scope: all;"},
      {u"anchor-scope: --a, --b;"},
      {u"position-anchor: auto;"},
      {u"position-anchor: --a;"},
      {u"position-anchor: none;"},
      {u"position-anchor: normal;"},
      {u"position-area: none;"},
      {u"position-area: top;"},
      {u"position-area: top left", u"position-area: left top;"},
      {u"position-area: left top;"},
      {u"position-area: center;"},
      {u"position-area: center center", u"position-area: center;"},
      {u"position-area: span-all;"},
      {u"position-area: top span-all", u"position-area: top;"},
      {u"position-area: span-all top", u"position-area: top;"},
      {u"position-area: block-start inline-end;"},
      {u"position-area: inline-end block-start",
       u"position-area: block-start inline-end;"},
      {u"position-area: start end;"},
      {u"position-area: start;"},
      {u"position-area: start start", u"position-area: start;"},
      {u"position-area: self-start span-self-end;"},
      {u"position-area: x-start y-end;"},
      {u"position-area: y-end x-start", u"position-area: x-start y-end;"},
      {u"position-area: span-left center;"},
      {u"position-area: self-x-start bottom;"},
      {u"position-try-fallbacks: none;"},
      {u"position-try-fallbacks: --a;"},
      {u"position-try-fallbacks: flip-block;"},
      {u"position-try-fallbacks: flip-block flip-inline --a, top left",
       u"position-try-fallbacks: --a flip-block flip-inline, left top;"},
      {u"position-try-fallbacks: flip-start flip-block flip-inline;"},
      {u"position-try-fallbacks: --a flip-x;"},
      {u"position-try-fallbacks: span-all top, center",
       u"position-try-fallbacks: top, center;"},
      {u"position-try-order: most-width;"},
      {u"position-try-order: normal;"},
      {u"position-try: none",
       u"position-try-order: normal; position-try-fallbacks: none;"},
      {u"position-try: most-height none",
       u"position-try-order: most-height; position-try-fallbacks: none;"},
      {u"position-try: normal flip-block",
       u"position-try-order: normal; position-try-fallbacks: flip-block;"},
      {u"position-try: most-block-size --a, flip-inline",
       u"position-try-order: most-block-size; position-try-fallbacks: --a, "
       u"flip-inline;"},
      {u"position-visibility: always;"},
      {u"position-visibility: anchors-visible",
       u"position-visibility: anchor-visible;"},
      {u"position-visibility: no-overflow;"},
      {u"position-visibility: anchors-visible no-overflow",
       u"position-visibility: anchor-visible no-overflow;"},
  });
  ExpectRefused({u"position-area: all",
                 u"position-visibility: anchors-valid",
                 u"anchor-name: a",
                 u"anchor-name: none, --a",
                 u"anchor-name: --a --b",
                 u"anchor-scope: all, --a",
                 u"anchor-scope: inherit, --a",
                 u"position-anchor: a",
                 u"position-anchor: --a --b",
                 u"position-area: top bottom",
                 u"position-area: left right",
                 u"position-area: top block-start",
                 u"position-area: start top",
                 u"position-area: block-start start",
                 u"position-area: none top",
                 u"position-area: top left center",
                 u"position-area: any",
                 u"position-try-fallbacks: none, --a",
                 u"position-try-fallbacks: --a --b",
                 u"position-try-fallbacks: flip-block flip-block",
                 u"position-try-fallbacks: top --a",
                 u"position-try-fallbacks: top bottom",
                 u"position-try-fallbacks: none flip-block",
                 u"position-try: none most-height",
                 u"position-try: most-height",
                 u"position-visibility: always no-overflow",
                 u"position-visibility: no-overflow no-overflow"});
}

TEST(CssLayoutPropertiesTest, TimingFunctions) {
  ExpectDeclarations({
      {u"animation-timing-function: ease, linear, ease-in, ease-out, "
       u"ease-in-out;"},
      {u"animation-timing-function: step-start, step-end;"},
      {u"animation-timing-function: cubic-bezier(0.1, 0.7, 1, 0.1);"},
      {u"animation-timing-function: cubic-bezier(0, -1, 1, 2);"},
      {u"animation-timing-function: cubic-bezier(calc(0.5), 0, 0.5, 1)",
       u"animation-timing-function: cubic-bezier(0.5, 0, 0.5, 1);"},
      {u"animation-timing-function: cubic-bezier(0.25, 0.1, 0.25, 1);"},
      {u"animation-timing-function: steps(4);"},
      {u"animation-timing-function: steps(4, end)",
       u"animation-timing-function: steps(4);"},
      {u"animation-timing-function: steps(4, jump-end)",
       u"animation-timing-function: steps(4);"},
      {u"animation-timing-function: steps(3, start);"},
      {u"animation-timing-function: steps(3, jump-start);"},
      {u"animation-timing-function: steps(2, jump-none);"},
      {u"animation-timing-function: steps(1, jump-both);"},
      {u"animation-timing-function: steps(1, start);"},
      {u"animation-timing-function: steps(1, end)",
       u"animation-timing-function: steps(1);"},
      {u"animation-timing-function: steps(calc(1 + 1))",
       u"animation-timing-function: steps(calc(2));"},
      {u"animation-timing-function: linear(0, 1)",
       u"animation-timing-function: linear(0 0%, 1 100%);"},
      {u"animation-timing-function: linear(0, 0.5 25% 75%, 1)",
       u"animation-timing-function: linear(0 0%, 0.5 25%, 0.5 75%, 1 100%);"},
      {u"animation-timing-function: linear(0 0%, 1 100%);"},
      {u"animation-timing-function: linear(0, 0.5, 1)",
       u"animation-timing-function: linear(0 0%, 0.5 50%, 1 100%);"},
      {u"animation-timing-function: linear(10% 0, 1)",
       u"animation-timing-function: linear(0 10%, 1 100%);"},
      {u"animation-timing-function: linear(0 0 10%, 1)",
       u"animation-timing-function: linear(0 10%, 1 100%);"},
      {u"animation-timing-function: linear(0 calc(1% + 2%), 1)",
       u"animation-timing-function: linear(0 3%, 1 100%);"},
      {u"animation-timing-function: linear(calc(1 / 2), 1)",
       u"animation-timing-function: linear(0.5 0%, 1 100%);"},
      {u"animation-timing-function: linear(0, 0.2 50%, 0.1 20%, 1)",
       u"animation-timing-function: linear(0 0%, 0.2 50%, 0.1 50%, 1 100%);"},
  });
  ExpectRefused({u"animation-timing-function: linear(0)",
                 u"animation-timing-function: linear(0 0% 100%)",
                 u"animation-timing-function: steps(0)",
                 u"animation-timing-function: cubic-bezier(2, 0, 0, 1)",
                 u"animation-timing-function: cubic-bezier(0, 0, 1)",
                 u"animation-timing-function: cubic-bezier(0 0 1 1)",
                 u"animation-timing-function: cubic-bezier(0, 0, 1, 1,)",
                 u"animation-timing-function: steps()",
                 u"animation-timing-function: steps(1, jump-none)",
                 u"animation-timing-function: steps(1.5)",
                 u"animation-timing-function: steps(-1)",
                 u"animation-timing-function: steps(2, middle)",
                 u"animation-timing-function: steps(2 start)",
                 u"animation-timing-function: linear()",
                 u"animation-timing-function: linear(0,)",
                 u"animation-timing-function: linear(10%, 1)",
                 u"animation-timing-function: linear(0 10% 20% 30%, 1)",
                 u"animation-timing-function: linear(0 10px, 1)",
                 u"animation-timing-function: ease ease",
                 u"animation-timing-function: ease,",
                 u"animation-timing-function: auto",
                 u"animation-timing-function: spring(1)"});
}

TEST(CssLayoutPropertiesTest, Animations) {
  ExpectDeclarations({
      {u"animation-name: none;"},
      {u"animation-name: a, 'b c', none", u"animation-name: a, b\\ c, none;"},
      {u"animation-name: 'none'", u"animation-name: \"none\";"},
      {u"animation-name: Foo;"},
      {u"animation-duration: auto;"},
      {u"animation-duration: 1s, 0.5s, 200ms;"},
      {u"animation-duration: calc(1s + 100ms)",
       u"animation-duration: calc(1.1s);"},
      {u"animation-duration: 0s;"},
      {u"animation-delay: -1s;"},
      {u"animation-direction: reverse, alternate-reverse;"},
      {u"animation-fill-mode: both, none;"},
      {u"animation-iteration-count: infinite, 0.5;"},
      {u"animation-iteration-count: calc(1 + 1)",
       u"animation-iteration-count: calc(2);"},
      {u"animation-play-state: paused, running;"},
      {u"animation-composition: add, accumulate, replace;"},
      {u"-webkit-animation-name: a", u"animation-name: a;"},
      {u"-webkit-animation: a 1s",
       u"animation-duration: 1s; animation-timing-function: ease; "
       u"animation-delay: 0s; animation-iteration-count: 1; "
       u"animation-direction: normal; animation-fill-mode: none; "
       u"animation-play-state: running; animation-name: a; animation-timeline: "
       u"auto; animation-range-start: normal; animation-range-end: normal;"},
      {u"animation-timeline: auto;"},
      {u"animation-timeline: none, --a;"},
      {u"animation-timeline: scroll();"},
      {u"animation-timeline: scroll(block nearest)",
       u"animation-timeline: scroll();"},
      {u"animation-timeline: scroll(root x);"},
      {u"animation-timeline: scroll(self inline);"},
      {u"animation-timeline: view();"},
      {u"animation-timeline: view(block auto)", u"animation-timeline: view();"},
      {u"animation-timeline: view(1px 1px y)",
       u"animation-timeline: view(y 1px);"},
      {u"animation-timeline: view(x 10% auto);"},
      {u"animation-range-start: normal;"},
      {u"animation-range-start: cover;"},
      {u"animation-range-start: entry 10%, 20px;"},
      {u"animation-range-start: cover 0%", u"animation-range-start: cover;"},
      {u"animation-range-start: contain 1%;"},
      {u"animation-range-end: cover 100%", u"animation-range-end: cover;"},
      {u"animation-range-end: exit 50%;"},
      {u"animation-range-end: scroll;"},
      {u"animation-range: normal",
       u"animation-range-start: normal; animation-range-end: normal;"},
      {u"animation-range: cover",
       u"animation-range-start: cover; animation-range-end: cover;"},
      {u"animation-range: cover 10%",
       u"animation-range-start: cover 10%; animation-range-end: cover;"},
      {u"animation-range: cover contain",
       u"animation-range-start: cover; animation-range-end: contain;"},
      {u"animation-range: entry 10% exit 90%, normal",
       u"animation-range-start: entry 10%, normal; animation-range-end: exit "
       u"90%, normal;"},
      {u"animation-range: 10% 90%",
       u"animation-range-start: 10%; animation-range-end: 90%;"},
      {u"animation-range: cover 0% cover 100%",
       u"animation-range-start: cover; animation-range-end: cover;"},
      {u"animation-range: 10px",
       u"animation-range-start: 10px; animation-range-end: normal;"},
      {u"animation-range: entry-crossing exit-crossing 10%",
       u"animation-range-start: entry-crossing; animation-range-end: "
       u"exit-crossing 10%;"},
      {u"animation-trigger: none;"},
      {u"animation-trigger: --a play;"},
      {u"animation-trigger: --a play pause;"},
      {u"animation-trigger: --a play-forwards play-backwards, none;"},
      // The name of a trigger without a behavior is lost.
      {u"animation-trigger: --a play --b", u"animation-trigger: --a play;"},
      {u"animation-trigger: --a play pause --b, none",
       u"animation-trigger: --a play pause, none;"},
      {u"timeline-scope: none;"},
      {u"timeline-scope: --a, --b;"},
  });
  ExpectRefused({u"animation-name: 1a",
                 u"animation-name: a b",
                 u"animation-name: inherit, a",
                 u"animation-name: default",
                 u"animation-duration: -1s",
                 u"animation-duration: 0",
                 u"animation-duration: 1",
                 u"animation-duration: 1px",
                 u"animation-delay: auto",
                 u"animation-direction: none",
                 u"animation-iteration-count: -1",
                 u"animation-iteration-count: auto",
                 u"animation-iteration-count: 10%",
                 u"animation-play-state: running paused",
                 u"animation-composition: none",
                 u"animation-timeline: a",
                 u"animation-timeline: scroll(a)",
                 u"animation-timeline: scroll(x y)",
                 u"animation-timeline: scroll(root, x)",
                 u"animation-timeline: view(1px 2px 3px)",
                 u"animation-timeline: view(nearest)",
                 u"animation-timeline: --a --b",
                 u"animation-range-start: auto",
                 u"animation-range-start: 10% cover",
                 u"animation-range-start: cover 1s",
                 u"animation-range-start: cover cover",
                 u"animation-range: a",
                 u"animation-range: cover 1% 2% 3%",
                 u"animation-trigger: --a",
                 u"animation-trigger: play",
                 u"animation-trigger: --a play pause reset",
                 u"animation-trigger: --a play --b play",
                 u"animation-trigger: --a play --b --c",
                 u"animation-trigger: --a none none none",
                 u"timeline-scope: all",
                 u"timeline-scope: a"});
}

TEST(CssLayoutPropertiesTest, AnimationShorthands) {
  ExpectDeclarations({
      {u"animation: none",
       u"animation-duration: auto; animation-timing-function: ease; "
       u"animation-delay: 0s; animation-iteration-count: 1; "
       u"animation-direction: normal; animation-fill-mode: none; "
       u"animation-play-state: running; animation-name: none; "
       u"animation-timeline: auto; animation-range-start: normal; "
       u"animation-range-end: normal;"},
      {u"animation: a",
       u"animation-duration: auto; animation-timing-function: ease; "
       u"animation-delay: 0s; animation-iteration-count: 1; "
       u"animation-direction: normal; animation-fill-mode: none; "
       u"animation-play-state: running; animation-name: a; animation-timeline: "
       u"auto; animation-range-start: normal; animation-range-end: normal;"},
      {u"animation: 1s",
       u"animation-duration: 1s; animation-timing-function: ease; "
       u"animation-delay: 0s; animation-iteration-count: 1; "
       u"animation-direction: normal; animation-fill-mode: none; "
       u"animation-play-state: running; animation-name: none; "
       u"animation-timeline: auto; animation-range-start: normal; "
       u"animation-range-end: normal;"},
      {u"animation: 1s 2s a",
       u"animation-duration: 1s; animation-timing-function: ease; "
       u"animation-delay: 2s; animation-iteration-count: 1; "
       u"animation-direction: normal; animation-fill-mode: none; "
       u"animation-play-state: running; animation-name: a; animation-timeline: "
       u"auto; animation-range-start: normal; animation-range-end: normal;"},
      {u"animation: 2s ease-in 1s infinite alternate both paused a",
       u"animation-duration: 2s; animation-timing-function: ease-in; "
       u"animation-delay: 1s; animation-iteration-count: infinite; "
       u"animation-direction: alternate; animation-fill-mode: both; "
       u"animation-play-state: paused; animation-name: a; animation-timeline: "
       u"auto; animation-range-start: normal; animation-range-end: normal;"},
      {u"animation: 'a b' 1s, none",
       u"animation-duration: 1s, auto; animation-timing-function: ease, ease; "
       u"animation-delay: 0s, 0s; animation-iteration-count: 1, 1; "
       u"animation-direction: normal, normal; animation-fill-mode: none, none; "
       u"animation-play-state: running, running; animation-name: a\\ b, none; "
       u"animation-timeline: auto; animation-range-start: normal; "
       u"animation-range-end: normal;"},
      {u"animation: ease ease 1s",
       u"animation-duration: 1s; animation-timing-function: ease; "
       u"animation-delay: 0s; animation-iteration-count: 1; "
       u"animation-direction: normal; animation-fill-mode: none; "
       u"animation-play-state: running; animation-name: ease; "
       u"animation-timeline: auto; animation-range-start: normal; "
       u"animation-range-end: normal;"},
      {u"animation: none none",
       u"animation-duration: auto; animation-timing-function: ease; "
       u"animation-delay: 0s; animation-iteration-count: 1; "
       u"animation-direction: normal; animation-fill-mode: none; "
       u"animation-play-state: running; animation-name: none; "
       u"animation-timeline: auto; animation-range-start: normal; "
       u"animation-range-end: normal;"},
      {u"animation: forwards backwards",
       u"animation-duration: auto; animation-timing-function: ease; "
       u"animation-delay: 0s; animation-iteration-count: 1; "
       u"animation-direction: normal; animation-fill-mode: forwards; "
       u"animation-play-state: running; animation-name: backwards; "
       u"animation-timeline: auto; animation-range-start: normal; "
       u"animation-range-end: normal;"},
      {u"animation: 1 normal running",
       u"animation-duration: auto; animation-timing-function: ease; "
       u"animation-delay: 0s; animation-iteration-count: 1; "
       u"animation-direction: normal; animation-fill-mode: none; "
       u"animation-play-state: running; animation-name: none; "
       u"animation-timeline: auto; animation-range-start: normal; "
       u"animation-range-end: normal;"},
      {u"animation: 3 2s steps(2)",
       u"animation-duration: 2s; animation-timing-function: steps(2); "
       u"animation-delay: 0s; animation-iteration-count: 3; "
       u"animation-direction: normal; animation-fill-mode: none; "
       u"animation-play-state: running; animation-name: none; "
       u"animation-timeline: auto; animation-range-start: normal; "
       u"animation-range-end: normal;"},
      {u"transition: none",
       u"transition-behavior: normal; transition-duration: 0s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: none;"},
      {u"transition: all",
       u"transition-behavior: normal; transition-duration: 0s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: all;"},
      {u"transition: opacity",
       u"transition-behavior: normal; transition-duration: 0s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: opacity;"},
      {u"transition: opacity 1s",
       u"transition-behavior: normal; transition-duration: 1s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: opacity;"},
      {u"transition: opacity 1s 2s, width 3s ease-in",
       u"transition-behavior: normal, normal; transition-duration: 1s, 3s; "
       u"transition-timing-function: ease, ease-in; transition-delay: 2s, 0s; "
       u"transition-property: opacity, width;"},
      {u"transition: 1s linear allow-discrete --x",
       u"transition-behavior: allow-discrete; transition-duration: 1s; "
       u"transition-timing-function: linear; transition-delay: 0s; "
       u"transition-property: --x;"},
      {u"transition: foo 1s",
       u"transition-behavior: normal; transition-duration: 1s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: foo;"},
      {u"transition: -webkit-transform 1s",
       u"transition-behavior: normal; transition-duration: 1s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: -webkit-transform;"},
      {u"transition: 1s",
       u"transition-behavior: normal; transition-duration: 1s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: all;"},
      {u"transition: allow-discrete",
       u"transition-behavior: allow-discrete; transition-duration: 0s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: all;"},
      {u"transition: normal",
       u"transition-behavior: normal; transition-duration: 0s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: all;"},
      {u"-webkit-transition: grid-gap 1s",
       u"transition-behavior: normal; transition-duration: 1s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: grid-gap;"},
      {u"transition-property: none;"},
      {u"transition-property: opacity, all, foo;"},
      {u"transition-property: Margin, -webkit-transform, word-wrap",
       u"transition-property: margin, -webkit-transform, word-wrap;"},
      {u"transition-property: --X;"},
      {u"transition-duration: 1s, 2ms;"},
      {u"transition-delay: -1s;"},
      {u"transition-behavior: normal, allow-discrete;"},
      {u"transition-timing-function: steps(3), ease;"},
      {u"transition: all 0s ease 0s",
       u"transition-behavior: normal; transition-duration: 0s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: all;"},
      {u"transition: auto",
       u"transition-behavior: normal; transition-duration: 0s; "
       u"transition-timing-function: ease; transition-delay: 0s; "
       u"transition-property: auto;"},
  });
  ExpectRefused({u"animation: 1s 2s 3s", u"animation: a b", u"animation: a,",
                 u"animation: 1s -1s -1s", u"animation: inherit 1s",
                 u"animation: 1px", u"animation: 1s / a",
                 u"transition: none, opacity", u"transition: opacity width",
                 u"transition: 1s 2s 3s", u"transition: inherit 1s",
                 u"transition: 1s,", u"transition-property: none, opacity",
                 u"transition-property: opacity width",
                 u"transition-property: default", u"transition-duration: auto",
                 u"transition-duration: -1s",
                 u"transition-behavior: discrete"});
}

TEST(CssLayoutPropertiesTest, Timelines) {
  ExpectDeclarations({
      {u"scroll-timeline-name: none;"},
      {u"scroll-timeline-name: --a, none;"},
      {u"scroll-timeline-axis: block, x;"},
      {u"scroll-timeline: --a",
       u"scroll-timeline-name: --a; scroll-timeline-axis: block;"},
      {u"scroll-timeline: none",
       u"scroll-timeline-name: none; scroll-timeline-axis: block;"},
      {u"scroll-timeline: --a inline, --b",
       u"scroll-timeline-name: --a, --b; scroll-timeline-axis: inline, block;"},
      {u"scroll-timeline: none y",
       u"scroll-timeline-name: none; scroll-timeline-axis: y;"},
      {u"view-timeline-name: --a;"},
      {u"view-timeline-axis: y;"},
      {u"view-timeline-inset: auto;"},
      {u"view-timeline-inset: 1px;"},
      {u"view-timeline-inset: auto 10%, 1px 1px",
       u"view-timeline-inset: auto 10%, 1px;"},
      {u"view-timeline: --a",
       u"view-timeline-name: --a; view-timeline-axis: block; "
       u"view-timeline-inset: auto;"},
      {u"view-timeline: --a x 1px",
       u"view-timeline-name: --a; view-timeline-axis: x; view-timeline-inset: "
       u"1px;"},
      {u"view-timeline: --a 1px 2px y",
       u"view-timeline-name: --a; view-timeline-axis: y; view-timeline-inset: "
       u"1px 2px;"},
      {u"view-timeline: --a auto, none block",
       u"view-timeline-name: --a, none; view-timeline-axis: block, block; "
       u"view-timeline-inset: auto, auto;"},
      {u"timeline-trigger-name: --a;"},
      {u"timeline-trigger-name: none;"},
      {u"timeline-trigger-source: auto;"},
      {u"timeline-trigger-source: --a, scroll(x);"},
      {u"timeline-trigger-activation-range-start: cover 10%;"},
      {u"timeline-trigger-activation-range-end: normal;"},
      {u"timeline-trigger-activation-range: entry 10% exit",
       u"timeline-trigger-activation-range-start: entry 10%; "
       u"timeline-trigger-activation-range-end: exit;"},
      {u"timeline-trigger-active-range-start: auto;"},
      {u"timeline-trigger-active-range-end: exit 5%;"},
      {u"timeline-trigger-active-range: auto",
       u"timeline-trigger-active-range-start: auto; "
       u"timeline-trigger-active-range-end: auto;"},
      {u"timeline-trigger-active-range: cover auto",
       u"timeline-trigger-active-range-start: cover; "
       u"timeline-trigger-active-range-end: auto;"},
      {u"timeline-trigger-active-range: normal",
       u"timeline-trigger-active-range-start: normal; "
       u"timeline-trigger-active-range-end: auto;"},
      {u"timeline-trigger-active-range: contain 10%",
       u"timeline-trigger-active-range-start: contain 10%; "
       u"timeline-trigger-active-range-end: contain;"},
      {u"timeline-trigger: none",
       u"timeline-trigger-name: none; timeline-trigger-source: auto; "
       u"timeline-trigger-activation-range-start: normal; "
       u"timeline-trigger-activation-range-end: normal; "
       u"timeline-trigger-active-range-start: auto; "
       u"timeline-trigger-active-range-end: auto;"},
      {u"timeline-trigger: --a",
       u"timeline-trigger-name: --a; timeline-trigger-source: auto; "
       u"timeline-trigger-activation-range-start: normal; "
       u"timeline-trigger-activation-range-end: normal; "
       u"timeline-trigger-active-range-start: auto; "
       u"timeline-trigger-active-range-end: auto;"},
      {u"timeline-trigger: --a view()",
       u"timeline-trigger-name: --a; timeline-trigger-source: view(); "
       u"timeline-trigger-activation-range-start: normal; "
       u"timeline-trigger-activation-range-end: normal; "
       u"timeline-trigger-active-range-start: auto; "
       u"timeline-trigger-active-range-end: auto;"},
      {u"timeline-trigger: --a --b entry 10% / exit",
       u"timeline-trigger-name: --a; timeline-trigger-source: --b; "
       u"timeline-trigger-activation-range-start: entry 10%; "
       u"timeline-trigger-activation-range-end: entry; "
       u"timeline-trigger-active-range-start: exit; "
       u"timeline-trigger-active-range-end: exit;"},
      {u"timeline-trigger: --a scroll() cover, --b view(x) entry exit 50% / "
       u"normal",
       u"timeline-trigger-name: --a, --b; timeline-trigger-source: scroll(), "
       u"view(x); timeline-trigger-activation-range-start: cover, entry; "
       u"timeline-trigger-activation-range-end: cover, exit 50%; "
       u"timeline-trigger-active-range-start: auto, normal; "
       u"timeline-trigger-active-range-end: auto, auto;"},
      {u"timeline-trigger-name: none, --a;"},
      {u"timeline-trigger: view()",
       u"timeline-trigger-name: none; timeline-trigger-source: view(); "
       u"timeline-trigger-activation-range-start: normal; "
       u"timeline-trigger-activation-range-end: normal; "
       u"timeline-trigger-active-range-start: auto; "
       u"timeline-trigger-active-range-end: auto;"},
      {u"timeline-trigger: none, --a",
       u"timeline-trigger-name: none, --a; timeline-trigger-source: auto, "
       u"auto; timeline-trigger-activation-range-start: normal, normal; "
       u"timeline-trigger-activation-range-end: normal, normal; "
       u"timeline-trigger-active-range-start: auto, auto; "
       u"timeline-trigger-active-range-end: auto, auto;"},
  });
  ExpectRefused(
      {u"scroll-timeline-name: a", u"scroll-timeline-axis: none",
       u"scroll-timeline: x", u"scroll-timeline: x --a",
       u"scroll-timeline: --a x y", u"view-timeline-inset: 1px 2px 3px",
       u"view-timeline-inset: none", u"view-timeline: 1px --a",
       u"view-timeline: --a 1px x 1px", u"view-timeline: --a x y",
       u"timeline-trigger-name: a",
       u"timeline-trigger-activation-range-start: auto",
       u"timeline-trigger-active-range: none", u"timeline-trigger: --a / ",
       u"timeline-trigger: --a / cover / exit"});
}

TEST(CssLayoutPropertiesTest, GridTracks) {
  ExpectDeclarations({
      {u"grid-template-columns: none;"},
      {u"grid-template-columns: auto;"},
      {u"grid-template-columns: 10px;"},
      {u"grid-template-columns: 1fr 2fr;"},
      {u"grid-template-columns: 10% min-content max-content;"},
      {u"grid-template-columns: minmax(10px, 1fr);"},
      {u"grid-template-columns: minmax(auto, max-content);"},
      {u"grid-template-columns: minmax(min-content, 10%);"},
      {u"grid-template-columns: fit-content(10px);"},
      {u"grid-template-columns: fit-content(20%);"},
      {u"grid-template-columns: [a] 10px;"},
      {u"grid-template-columns: [a b] 10px [c];"},
      {u"grid-template-columns: [] 10px", u"grid-template-columns: 10px;"},
      {u"grid-template-columns: repeat(2, 1fr);"},
      {u"grid-template-columns: repeat(2, [a] 10px [b] 20px);"},
      {u"grid-template-columns: repeat(auto-fill, 10px);"},
      {u"grid-template-columns: repeat(auto-fit, [a] minmax(10px, 1fr) [b]);"},
      {u"grid-template-columns: 10px repeat(auto-fill, 20px) 30px;"},
      {u"grid-template-columns: repeat(2, 1px) repeat(auto-fill, 20px);"},
      {u"grid-template-columns: repeat(calc(1 + 1), 1fr)",
       u"grid-template-columns: repeat(calc(2), 1fr);"},
      {u"grid-template-columns: subgrid;"},
      {u"grid-template-columns: subgrid [a] [b c];"},
      {u"grid-template-columns: subgrid repeat(2, [a] [b]);"},
      {u"grid-template-columns: subgrid [a] repeat(auto-fill, [b]);"},
      {u"grid-template-columns: calc(10px + 1em) 0",
       u"grid-template-columns: calc(1em + 10px) 0px;"},
      {u"grid-template-columns: repeat(100, 1fr) repeat(3, 1px);"},
  });
  ExpectRefused(
      {u"grid-template-columns: 10px [a] [b]",
       u"grid-template-columns: repeat(0, 1fr)",
       u"grid-template-columns: calc(1fr)",
       u"grid-template-columns: -webkit-min-content",
       u"grid-template-columns: [a]",
       u"grid-template-columns: 10px none",
       u"grid-template-columns: 1fr,2fr",
       u"grid-template-columns: minmax(1fr, 10px)",
       u"grid-template-columns: minmax(10px)",
       u"grid-template-columns: minmax(10px 1fr)",
       u"grid-template-columns: fit-content(1fr)",
       u"grid-template-columns: fit-content(auto)",
       u"grid-template-columns: fit-content(-1px)",
       u"grid-template-columns: [auto] 10px",
       u"grid-template-columns: [span] 10px",
       u"grid-template-columns: [a, b] 10px",
       u"grid-template-columns: [a 10px",
       u"grid-template-columns: repeat(-1, 1fr)",
       u"grid-template-columns: repeat(1.5, 1fr)",
       u"grid-template-columns: repeat(auto-fill, 1fr)",
       u"grid-template-columns: repeat(auto-fill, auto)",
       u"grid-template-columns: repeat(auto-fill, 10px) repeat(auto-fit, 10px)",
       u"grid-template-columns: 1fr repeat(auto-fill, min-content)",
       u"grid-template-columns: auto repeat(auto-fill, auto)",
       u"grid-template-columns: repeat(2, repeat(2, 1fr))",
       u"grid-template-columns: repeat(2, [a])",
       u"grid-template-columns: repeat(2)",
       u"grid-template-columns: subgrid 10px",
       u"grid-template-columns: subgrid repeat(2, 10px)",
       u"grid-template-columns: subgrid repeat(auto-fit, [a])",
       u"grid-template-columns: subgrid repeat(auto-fill, [a]) "
       u"repeat(auto-fill, [b])",
       u"grid-template-columns: -1px",
       u"grid-template-columns: -1fr",
       u"grid-template-columns: 1dpi"});
}

TEST(CssLayoutPropertiesTest, GridAreasAndLines) {
  ExpectDeclarations({
      {u"grid-template-areas: none;"},
      {u"grid-template-areas: 'a'", u"grid-template-areas: \"a\";"},
      {u"grid-template-areas: 'a b' 'a b'",
       u"grid-template-areas: \"a b\" \"a b\";"},
      {u"grid-template-areas: 'a . b'", u"grid-template-areas: \"a . b\";"},
      {u"grid-template-areas: ' a   ... b '",
       u"grid-template-areas: \"a . b\";"},
      {u"grid-template-areas: 'a a' '. b'",
       u"grid-template-areas: \"a a\" \". b\";"},
      {u"grid-auto-flow: row;"},
      {u"grid-auto-flow: column;"},
      {u"grid-auto-flow: dense;"},
      {u"grid-auto-flow: row dense", u"grid-auto-flow: dense;"},
      {u"grid-auto-flow: dense column", u"grid-auto-flow: column dense;"},
      {u"grid-auto-rows: auto;"},
      {u"grid-auto-rows: 1fr 10px;"},
      {u"grid-auto-columns: minmax(1px, 2fr) fit-content(1px);"},
      {u"grid-row-start: auto;"},
      {u"grid-row-start: 2;"},
      {u"grid-row-start: -1;"},
      {u"grid-row-start: a;"},
      {u"grid-row-start: 2 a;"},
      {u"grid-row-start: a 2", u"grid-row-start: 2 a;"},
      {u"grid-row-start: span 2;"},
      {u"grid-row-start: span a;"},
      {u"grid-row-start: 2 span", u"grid-row-start: span 2;"},
      {u"grid-row-start: span a 2", u"grid-row-start: span 2 a;"},
      {u"grid-row-start: a 2 span", u"grid-row-start: span 2 a;"},
      {u"grid-row-start: calc(1 + 1)", u"grid-row-start: calc(2);"},
      {u"grid-row-start: span 1;"},
      {u"grid-row: 1", u"grid-row-start: 1; grid-row-end: auto;"},
      {u"grid-row: a", u"grid-row-start: a; grid-row-end: a;"},
      {u"grid-row: a / a", u"grid-row-start: a; grid-row-end: a;"},
      {u"grid-row: 1 / auto", u"grid-row-start: 1; grid-row-end: auto;"},
      {u"grid-row: a / b", u"grid-row-start: a; grid-row-end: b;"},
      {u"grid-row: span 2 / 3", u"grid-row-start: span 2; grid-row-end: 3;"},
      {u"grid-column: auto / 2",
       u"grid-column-start: auto; grid-column-end: 2;"},
      {u"grid-column: 1 / 1", u"grid-column-start: 1; grid-column-end: 1;"},
      {u"grid-area: a",
       u"grid-row-start: a; grid-column-start: a; grid-row-end: a; "
       u"grid-column-end: a;"},
      {u"grid-area: 1",
       u"grid-row-start: 1; grid-column-start: auto; grid-row-end: auto; "
       u"grid-column-end: auto;"},
      {u"grid-area: 1 / 2",
       u"grid-row-start: 1; grid-column-start: 2; grid-row-end: auto; "
       u"grid-column-end: auto;"},
      {u"grid-area: a / b",
       u"grid-row-start: a; grid-column-start: b; grid-row-end: a; "
       u"grid-column-end: b;"},
      {u"grid-area: a / b / a",
       u"grid-row-start: a; grid-column-start: b; grid-row-end: a; "
       u"grid-column-end: b;"},
      {u"grid-area: a / b / a / b",
       u"grid-row-start: a; grid-column-start: b; grid-row-end: a; "
       u"grid-column-end: b;"},
      {u"grid-area: 1 / 2 / auto / auto",
       u"grid-row-start: 1; grid-column-start: 2; grid-row-end: auto; "
       u"grid-column-end: auto;"},
      {u"grid-area: auto / auto / 1",
       u"grid-row-start: auto; grid-column-start: auto; grid-row-end: 1; "
       u"grid-column-end: auto;"},
      {u"grid-area: a / a / a / a",
       u"grid-row-start: a; grid-column-start: a; grid-row-end: a; "
       u"grid-column-end: a;"},
  });
  ExpectRefused({u"grid-template-areas: ''",
                 u"grid-template-areas: 'a' 'a b'",
                 u"grid-template-areas: 'a b a'",
                 u"grid-template-areas: 'a a' 'a b'",
                 u"grid-template-areas: 'a!'",
                 u"grid-template-areas: a",
                 u"grid-template-areas: 'a' none",
                 u"grid-auto-flow: row column",
                 u"grid-auto-flow: dense dense",
                 u"grid-auto-flow: auto",
                 u"grid-auto-rows: none",
                 u"grid-auto-rows: [a] 1px",
                 u"grid-auto-rows: repeat(2, 1px)",
                 u"grid-row-start: 0",
                 u"grid-row-start: 1.5",
                 u"grid-row-start: span",
                 u"grid-row-start: span 0",
                 u"grid-row-start: span -1",
                 u"grid-row-start: a b",
                 u"grid-row-start: 1 2",
                 u"grid-row-start: 2 span a",
                 u"grid-row-start: auto 1",
                 u"grid-row-start: span auto",
                 u"grid-row: 1 2",
                 u"grid-row: 1 / 2 / 3",
                 u"grid-row: / 1",
                 u"grid-area: 1 / 2 / 3 / 4 / 5",
                 u"grid-area: a /"});
}

// In Chrome 157 two equal rows of kGridMaxTracks cells are an area, and with
// one cell more they are not, since the area keeps its lines within the limit.
TEST(CssLayoutPropertiesTest, GridSpanPastTheLimitOfTracks) {
  EXPECT_TRUE(CssGridSpan::Clamped(0, kGridMaxTracks) ==
              (CssGridSpan{0, kGridMaxTracks}));
  EXPECT_TRUE(CssGridSpan::Clamped(0, kGridMaxTracks + 1) ==
              (CssGridSpan{0, kGridMaxTracks}));
  EXPECT_TRUE(CssGridSpan::Clamped(kGridMaxTracks, kGridMaxTracks + 1) ==
              (CssGridSpan{kGridMaxTracks - 1, kGridMaxTracks}));
}

TEST(CssLayoutPropertiesTest, GridShorthands) {
  ExpectDeclarations({
      {u"grid-template: none",
       u"grid-template-rows: none; grid-template-columns: none; "
       u"grid-template-areas: none;"},
      {u"grid-template: none / none",
       u"grid-template-rows: none; grid-template-columns: none; "
       u"grid-template-areas: none;"},
      {u"grid-template: 10px / 1fr",
       u"grid-template-rows: 10px; grid-template-columns: 1fr; "
       u"grid-template-areas: none;"},
      {u"grid-template: none / 1fr",
       u"grid-template-rows: none; grid-template-columns: 1fr; "
       u"grid-template-areas: none;"},
      {u"grid-template: [a] 10px / [b] 20px [c]",
       u"grid-template-rows: [a] 10px; grid-template-columns: [b] 20px [c]; "
       u"grid-template-areas: none;"},
      {u"grid-template: repeat(2, 1fr) / auto",
       u"grid-template-rows: repeat(2, 1fr); grid-template-columns: auto; "
       u"grid-template-areas: none;"},
      {u"grid-template: subgrid / subgrid [a]",
       u"grid-template-rows: subgrid; grid-template-columns: subgrid [a]; "
       u"grid-template-areas: none;"},
      {u"grid-template: 'a'",
       u"grid-template-rows: auto; grid-template-columns: none; "
       u"grid-template-areas: \"a\";"},
      {u"grid-template: 'a b' 10px 'c d'",
       u"grid-template-rows: 10px auto; grid-template-columns: none; "
       u"grid-template-areas: \"a b\" \"c d\";"},
      {u"grid-template: [x] 'a' 10px [y] [z] 'b' auto [w] / 1fr",
       u"grid-template-rows: [x] 10px [y z] auto [w]; grid-template-columns: "
       u"1fr; grid-template-areas: \"a\" \"b\";"},
      {u"grid-template: [x] 'a' [y] [z] 'b' / 1fr 2fr",
       u"grid-template-rows: [x] auto [y z] auto; grid-template-columns: 1fr "
       u"2fr; grid-template-areas: \"a\" \"b\";"},
      {u"grid-template: 'a' minmax(1px, 1fr) / auto 10px",
       u"grid-template-rows: minmax(1px, 1fr); grid-template-columns: auto "
       u"10px; grid-template-areas: \"a\";"},
      {u"grid: none",
       u"grid-template-rows: none; grid-template-columns: none; "
       u"grid-template-areas: none; grid-auto-flow: row; grid-auto-columns: "
       u"auto; grid-auto-rows: auto;"},
      {u"grid: 'a' 10px / 1fr",
       u"grid-template-rows: 10px; grid-template-columns: 1fr; "
       u"grid-template-areas: \"a\"; grid-auto-flow: row; grid-auto-columns: "
       u"auto; grid-auto-rows: auto;"},
      {u"grid: 10px / 20px",
       u"grid-template-rows: 10px; grid-template-columns: 20px; "
       u"grid-template-areas: none; grid-auto-flow: row; grid-auto-columns: "
       u"auto; grid-auto-rows: auto;"},
      {u"grid: auto-flow / 10px",
       u"grid-template-columns: 10px; grid-template-rows: none; "
       u"grid-template-areas: none; grid-auto-flow: row; grid-auto-columns: "
       u"auto; grid-auto-rows: auto;"},
      {u"grid: auto-flow dense / 10px",
       u"grid-template-columns: 10px; grid-template-rows: none; "
       u"grid-template-areas: none; grid-auto-flow: dense; grid-auto-columns: "
       u"auto; grid-auto-rows: auto;"},
      {u"grid: dense auto-flow 1fr / 10px 20px",
       u"grid-template-columns: 10px 20px; grid-template-rows: none; "
       u"grid-template-areas: none; grid-auto-flow: dense; grid-auto-columns: "
       u"auto; grid-auto-rows: 1fr;"},
      {u"grid: 10px / auto-flow",
       u"grid-template-columns: none; grid-template-rows: 10px; "
       u"grid-template-areas: none; grid-auto-flow: column; grid-auto-columns: "
       u"auto; grid-auto-rows: auto;"},
      {u"grid: 10px / auto-flow dense 1fr 2fr",
       u"grid-template-columns: none; grid-template-rows: 10px; "
       u"grid-template-areas: none; grid-auto-flow: column dense; "
       u"grid-auto-columns: 1fr 2fr; grid-auto-rows: auto;"},
      {u"grid: none / auto-flow",
       u"grid-template-columns: none; grid-template-rows: none; "
       u"grid-template-areas: none; grid-auto-flow: column; grid-auto-columns: "
       u"auto; grid-auto-rows: auto;"},
      {u"grid: auto-flow / none",
       u"grid-template-columns: none; grid-template-rows: none; "
       u"grid-template-areas: none; grid-auto-flow: row; grid-auto-columns: "
       u"auto; grid-auto-rows: auto;"},
      {u"grid: auto-flow auto / 10px",
       u"grid-template-columns: 10px; grid-template-rows: none; "
       u"grid-template-areas: none; grid-auto-flow: row; grid-auto-columns: "
       u"auto; grid-auto-rows: auto;"},
  });
  ExpectRefused(
      {u"grid-template: 10px", u"grid-template: 'a' / repeat(2, 1fr)",
       u"grid-template: 'a' repeat(2, 1fr)", u"grid-template: 'a' 'a b'",
       u"grid-template: 'a' / none", u"grid-template: 10px 'a'",
       u"grid-template: / 1fr", u"grid-template: 10px / 1fr / 1fr",
       u"grid-template: 'a' 10px 20px", u"grid: auto-flow",
       u"grid: auto-flow / auto-flow", u"grid: 10px auto-flow / 10px",
       u"grid: dense / 10px", u"grid: auto-flow row / 10px",
       u"grid: 'a' / auto-flow", u"grid: 10px / auto-flow repeat(2, 1px)"});
}

TEST(CssLayoutPropertiesTest, Gaps) {
  ExpectDeclarations({
      {u"gap: normal", u"row-gap: normal; column-gap: normal;"},
      {u"gap: 10px", u"row-gap: 10px; column-gap: 10px;"},
      {u"gap: 10px 10%", u"row-gap: 10px; column-gap: 10%;"},
      {u"gap: 1px 1px", u"row-gap: 1px; column-gap: 1px;"},
      {u"gap: normal 1em", u"row-gap: normal; column-gap: 1em;"},
      {u"row-gap: 10%;"},
      {u"column-gap: normal;"},
      {u"column-gap: 0", u"column-gap: 0px;"},
      {u"grid-gap: 1px 2px", u"row-gap: 1px; column-gap: 2px;"},
      {u"grid-row-gap: 5px", u"row-gap: 5px;"},
      {u"columns: auto",
       u"column-width: auto; column-count: auto; column-height: auto; "
       u"column-wrap: auto;"},
      {u"columns: 2",
       u"column-width: auto; column-count: 2; column-height: auto; "
       u"column-wrap: auto;"},
      {u"columns: 10em",
       u"column-width: 10em; column-count: auto; column-height: auto; "
       u"column-wrap: auto;"},
      {u"columns: 2 10em",
       u"column-width: 10em; column-count: 2; column-height: auto; "
       u"column-wrap: auto;"},
      {u"columns: auto 3",
       u"column-width: auto; column-count: 3; column-height: auto; "
       u"column-wrap: auto;"},
      {u"columns: auto auto",
       u"column-width: auto; column-count: auto; column-height: auto; "
       u"column-wrap: auto;"},
      {u"columns: 10em / 5em",
       u"column-width: 10em; column-count: auto; column-height: 5em; "
       u"column-wrap: auto;"},
      {u"columns: 2 10em / auto",
       u"column-width: 10em; column-count: 2; column-height: auto; "
       u"column-wrap: auto;"},
      {u"column-count: auto;"},
      {u"column-count: 3;"},
      {u"column-count: calc(1 + 1)", u"column-count: calc(2);"},
      {u"column-width: 10px;"},
      {u"column-width: 0", u"column-width: 0px;"},
      {u"column-height: 10px;"},
      {u"column-height: auto;"},
      {u"columns: 0",
       u"column-width: 0px; column-count: auto; column-height: auto; "
       u"column-wrap: auto;"},
  });
  ExpectRefused(
      {u"gap: -1px", u"gap: auto", u"gap: 1px 2px 3px", u"gap: 1px / 2px",
       u"row-gap: none", u"columns: 2 3", u"columns: 1em 2em",
       u"columns: auto auto auto", u"columns: 2 / ", u"columns: 10%",
       u"column-count: 0", u"column-count: -1", u"column-count: 1.5",
       u"column-width: -1px", u"column-width: 10%", u"column-height: 10%"});
}

TEST(CssLayoutPropertiesTest, GapRules) {
  ExpectDeclarations({
      {u"column-rule: 1px solid red",
       u"column-rule-width: 1px; column-rule-style: solid; column-rule-color: "
       u"red;"},
      {u"column-rule: solid",
       u"column-rule-width: medium; column-rule-style: solid; "
       u"column-rule-color: currentcolor;"},
      {u"column-rule: red",
       u"column-rule-width: medium; column-rule-style: none; "
       u"column-rule-color: red;"},
      {u"column-rule: medium none currentcolor",
       u"column-rule-width: medium; column-rule-style: none; "
       u"column-rule-color: currentcolor;"},
      {u"column-rule: 1px solid red, dashed blue",
       u"column-rule-width: 1px, medium; column-rule-style: solid, dashed; "
       u"column-rule-color: red, blue;"},
      {u"column-rule: repeat(2, 1px solid red)",
       u"column-rule-width: repeat(2, 1px); column-rule-style: repeat(2, "
       u"solid); column-rule-color: repeat(2, red);"},
      {u"column-rule: repeat(auto, 1px solid red, blue), thick",
       u"column-rule-width: repeat(auto, 1px, medium), thick; "
       u"column-rule-style: repeat(auto, solid, none), none; "
       u"column-rule-color: repeat(auto, red, blue), currentcolor;"},
      {u"column-rule: 1px, repeat(auto, red), 2px",
       u"column-rule-width: 1px, repeat(auto, medium), 2px; column-rule-style: "
       u"none, repeat(auto, none), none; column-rule-color: currentcolor, "
       u"repeat(auto, red), currentcolor;"},
      {u"-webkit-column-rule: 1px solid",
       u"column-rule-width: 1px; column-rule-style: solid; column-rule-color: "
       u"currentcolor;"},
      {u"row-rule: 1px dotted",
       u"row-rule-width: 1px; row-rule-style: dotted; row-rule-color: "
       u"currentcolor;"},
      {u"row-rule: repeat(calc(1 + 1), red)",
       u"row-rule-width: repeat(calc(2), medium); row-rule-style: "
       u"repeat(calc(2), none); row-rule-color: repeat(calc(2), red);"},
      {u"rule: 1px solid red",
       u"column-rule-width: 1px; column-rule-style: solid; column-rule-color: "
       u"red; row-rule-width: 1px; row-rule-style: solid; row-rule-color: "
       u"red;"},
      {u"rule: repeat(auto, 1px), 2px",
       u"column-rule-width: repeat(auto, 1px), 2px; column-rule-style: "
       u"repeat(auto, none), none; column-rule-color: repeat(auto, "
       u"currentcolor), currentcolor; row-rule-width: repeat(auto, 1px), 2px; "
       u"row-rule-style: repeat(auto, none), none; row-rule-color: "
       u"repeat(auto, currentcolor), currentcolor;"},
      {u"column-rule-width: thin;"},
      {u"column-rule-width: 1px, 2px;"},
      {u"column-rule-width: repeat(2, 1px, thick), 3px;"},
      {u"column-rule-width: repeat(auto, 1px);"},
      {u"row-rule-width: medium;"},
      {u"rule-width: 1px, thin",
       u"column-rule-width: 1px, thin; row-rule-width: 1px, thin;"},
      {u"column-rule-style: solid, dashed;"},
      {u"column-rule-style: repeat(3, solid);"},
      {u"row-rule-style: none;"},
      {u"rule-style: ridge",
       u"column-rule-style: ridge; row-rule-style: ridge;"},
      {u"column-rule-color: red, blue;"},
      {u"column-rule-color: repeat(auto, red, blue);"},
      {u"-webkit-column-rule-color: red", u"column-rule-color: red;"},
      {u"row-rule-color: currentcolor;"},
      {u"rule-color: light-dark(red, blue)",
       u"column-rule-color: light-dark(red, blue); row-rule-color: "
       u"light-dark(red, blue);"},
      {u"column-rule-color: red,", u"column-rule-color: red;"},
      {u"column-rule: red,",
       u"column-rule-width: medium; column-rule-style: none; "
       u"column-rule-color: red;"},
      {u"column-rule-inset-cap-start: 1px;"},
      {u"column-rule-inset-cap-end: 10%;"},
      {u"column-rule-inset-junction-start: overlap-join;"},
      {u"row-rule-inset-junction-end: -1px;"},
      {u"column-rule-inset-cap: 1px",
       u"column-rule-inset-cap-start: 1px; column-rule-inset-cap-end: 1px;"},
      {u"column-rule-inset-cap: 1px 1px",
       u"column-rule-inset-cap-start: 1px; column-rule-inset-cap-end: 1px;"},
      {u"column-rule-inset-cap: 1em 1em",
       u"column-rule-inset-cap-start: 1em; column-rule-inset-cap-end: 1em;"},
      {u"column-rule-inset-cap: 1px overlap-join",
       u"column-rule-inset-cap-start: 1px; column-rule-inset-cap-end: "
       u"overlap-join;"},
      {u"row-rule-inset-junction: overlap-join",
       u"row-rule-inset-junction-start: overlap-join; "
       u"row-rule-inset-junction-end: overlap-join;"},
      {u"column-rule-inset-start: 1px",
       u"column-rule-inset-cap-start: 1px; column-rule-inset-junction-start: "
       u"1px;"},
      {u"row-rule-inset-end: 1em",
       u"row-rule-inset-cap-end: 1em; row-rule-inset-junction-end: 1em;"},
      {u"column-rule-inset: 1px",
       u"column-rule-inset-cap-start: 1px; column-rule-inset-cap-end: 1px; "
       u"column-rule-inset-junction-start: 1px; "
       u"column-rule-inset-junction-end: 1px;"},
      {u"column-rule-inset: 1px 2px / 3px 4px",
       u"column-rule-inset-cap-start: 1px; column-rule-inset-cap-end: 2px; "
       u"column-rule-inset-junction-start: 3px; "
       u"column-rule-inset-junction-end: 4px;"},
      {u"column-rule-inset: 1px / 2px",
       u"column-rule-inset-cap-start: 1px; column-rule-inset-cap-end: 1px; "
       u"column-rule-inset-junction-start: 2px; "
       u"column-rule-inset-junction-end: 2px;"},
      {u"row-rule-inset: 1px 2px",
       u"row-rule-inset-cap-start: 1px; row-rule-inset-cap-end: 2px; "
       u"row-rule-inset-junction-start: 1px; row-rule-inset-junction-end: "
       u"2px;"},
      {u"rule-inset: 1px",
       u"column-rule-inset-cap-start: 1px; column-rule-inset-cap-end: 1px; "
       u"column-rule-inset-junction-start: 1px; "
       u"column-rule-inset-junction-end: 1px; row-rule-inset-cap-start: 1px; "
       u"row-rule-inset-cap-end: 1px; row-rule-inset-junction-start: 1px; "
       u"row-rule-inset-junction-end: 1px;"},
      {u"rule-inset: 1px / 2px 3px",
       u"column-rule-inset-cap-start: 1px; column-rule-inset-cap-end: 1px; "
       u"column-rule-inset-junction-start: 2px; "
       u"column-rule-inset-junction-end: 3px; row-rule-inset-cap-start: 1px; "
       u"row-rule-inset-cap-end: 1px; row-rule-inset-junction-start: 2px; "
       u"row-rule-inset-junction-end: 3px;"},
      {u"rule-inset-cap: 1px 2px",
       u"row-rule-inset-cap-start: 1px; row-rule-inset-cap-end: 2px; "
       u"column-rule-inset-cap-start: 1px; column-rule-inset-cap-end: 2px;"},
      {u"rule-inset-junction: 0",
       u"row-rule-inset-junction-start: 0px; row-rule-inset-junction-end: 0px; "
       u"column-rule-inset-junction-start: 0px; "
       u"column-rule-inset-junction-end: 0px;"},
      {u"rule-inset-start: overlap-join",
       u"column-rule-inset-cap-start: overlap-join; "
       u"column-rule-inset-junction-start: overlap-join; "
       u"row-rule-inset-cap-start: overlap-join; "
       u"row-rule-inset-junction-start: overlap-join;"},
      {u"rule-inset-end: 5%",
       u"column-rule-inset-cap-end: 5%; column-rule-inset-junction-end: 5%; "
       u"row-rule-inset-cap-end: 5%; row-rule-inset-junction-end: 5%;"},
      {u"rule-break: none", u"column-rule-break: none; row-rule-break: none;"},
      {u"rule-break: intersection",
       u"column-rule-break: intersection; row-rule-break: intersection;"},
      {u"rule-visibility-items: around",
       u"column-rule-visibility-items: around; row-rule-visibility-items: "
       u"around;"},
      {u"column-rule-visibility-items: between;"},
  });
  ExpectRefused({u"column-rule: 1px 2px",
                 u"column-rule: solid solid",
                 u"column-rule: 1px / red",
                 u"column-rule: repeat(0, red)",
                 u"column-rule: repeat(auto, red), repeat(auto, blue)",
                 u"column-rule: repeat(2, repeat(2, red))",
                 u"column-rule: repeat(red)",
                 u"column-rule: repeat(auto)",
                 u"column-rule: auto",
                 u"column-rule-width: -1px",
                 u"column-rule-width: 10%",
                 u"column-rule-width: auto",
                 u"column-rule-width: repeat(auto, 1px), repeat(auto, 2px)",
                 u"column-rule-width: repeat(-1, 1px)",
                 u"column-rule-style: auto",
                 u"column-rule-color: red blue",
                 u"column-rule-color: repeat(auto, red,)",
                 u"column-rule-inset-cap-start: auto",
                 u"column-rule-inset-cap: 1px 2px 3px",
                 u"column-rule-inset: 1px 2px 3px",
                 u"column-rule-inset: 1px / ",
                 u"column-rule-inset-start: 1px 2px",
                 u"rule-inset: / 1px",
                 u"rule-break: auto",
                 u"rule-visibility-items: none"});
}

TEST(CssLayoutPropertiesTest, FlexAndContainers) {
  ExpectDeclarations({
      {u"flex: none", u"flex-grow: 0; flex-shrink: 0; flex-basis: auto;"},
      {u"flex: auto", u"flex-grow: 1; flex-shrink: 1; flex-basis: auto;"},
      {u"flex: initial",
       u"flex-grow: initial; flex-shrink: initial; flex-basis: initial;"},
      {u"flex: 1", u"flex-grow: 1; flex-shrink: 1; flex-basis: 0%;"},
      {u"flex: 0", u"flex-grow: 0; flex-shrink: 1; flex-basis: 0%;"},
      {u"flex: 1 2", u"flex-grow: 1; flex-shrink: 2; flex-basis: 0%;"},
      {u"flex: 1 2 3px", u"flex-grow: 1; flex-shrink: 2; flex-basis: 3px;"},
      {u"flex: 1 2 0", u"flex-grow: 1; flex-shrink: 2; flex-basis: 0px;"},
      {u"flex: 1px", u"flex-grow: 1; flex-shrink: 1; flex-basis: 1px;"},
      {u"flex: 1px 2 3", u"flex-grow: 2; flex-shrink: 3; flex-basis: 1px;"},
      {u"flex: auto 1", u"flex-grow: 1; flex-shrink: 1; flex-basis: auto;"},
      {u"flex: content", u"flex-grow: 1; flex-shrink: 1; flex-basis: content;"},
      {u"flex: 1 min-content",
       u"flex-grow: 1; flex-shrink: 1; flex-basis: min-content;"},
      {u"flex: 0 0 auto", u"flex-grow: 0; flex-shrink: 0; flex-basis: auto;"},
      {u"flex: 1 1 0%", u"flex-grow: 1; flex-shrink: 1; flex-basis: 0%;"},
      {u"flex-basis: content;"},
      {u"flex-basis: auto;"},
      {u"flex-basis: 10%;"},
      {u"flex-basis: fit-content;"},
      {u"flex-grow: 1.5;"},
      {u"flex-shrink: 0;"},
      {u"flex-shrink: calc(1 + 1)", u"flex-shrink: calc(2);"},
      {u"flex-flow: row", u"flex-direction: row; flex-wrap: nowrap;"},
      {u"flex-flow: wrap", u"flex-direction: row; flex-wrap: wrap;"},
      {u"flex-flow: column wrap-reverse",
       u"flex-direction: column; flex-wrap: wrap-reverse;"},
      {u"flex-flow: nowrap row", u"flex-direction: row; flex-wrap: nowrap;"},
      {u"flex-flow: nowrap", u"flex-direction: row; flex-wrap: nowrap;"},
      {u"flex-wrap: wrap;"},
      {u"flex-wrap: nowrap;"},
      {u"-webkit-flex: 1 2", u"flex-grow: 1; flex-shrink: 2; flex-basis: 0%;"},
      {u"-webkit-box-flex: 2;"},
      {u"container: none", u"container-name: none; container-type: normal;"},
      {u"container: a", u"container-name: a; container-type: normal;"},
      {u"container: a / size", u"container-name: a; container-type: size;"},
      {u"container: a b / inline-size",
       u"container-name: a b; container-type: inline-size;"},
      {u"container: a / normal", u"container-name: a; container-type: normal;"},
      {u"container: none / size",
       u"container-name: none; container-type: size;"},
      {u"container: a / inline-size scroll-state",
       u"container-name: a; container-type: inline-size scroll-state;"},
      {u"container-name: none;"},
      {u"container-name: a B;"},
      {u"container-type: normal;"},
      {u"container-type: size;"},
      {u"container-type: scroll-state;"},
      {u"container-type: scroll-state inline-size",
       u"container-type: inline-size scroll-state;"},
      {u"container-type: anchored;"},
      {u"contain: none;"},
      {u"contain: strict;"},
      {u"contain: content;"},
      {u"contain: size layout;"},
      {u"contain: paint style layout size",
       u"contain: size layout style paint;"},
      {u"contain: inline-size;"},
  });
  ExpectRefused({u"flex: -1",
                 u"flex: 1 2 3",
                 u"flex: 1px 2px",
                 u"flex: none 1",
                 u"flex: 1 1px 2",
                 u"flex: 1 2 3px 4",
                 u"flex: 1%a",
                 u"flex-basis: none",
                 u"flex-basis: -1px",
                 u"flex-grow: -1",
                 u"flex-grow: auto",
                 u"flex-grow: 1px",
                 u"flex-flow: row column",
                 u"flex-flow: none",
                 u"flex-flow: wrap wrap",
                 u"flex-wrap: none",
                 u"container: / size",
                 u"container: a / ",
                 u"container: a / size inline-size",
                 u"container: size / a / b",
                 u"container: none a",
                 u"container-name: none a",
                 u"container-name: and",
                 u"container-name: a, b",
                 u"container-name: not",
                 u"container-type: none",
                 u"container-type: size inline-size",
                 u"container-type: size size",
                 u"container-type: normal scroll-state",
                 u"contain: none size",
                 u"contain: size size",
                 u"contain: strict layout",
                 u"contain: size inline-size",
                 u"contain: all"});
}

TEST(CssLayoutPropertiesTest, ScrollTouchAndPages) {
  ExpectDeclarations({
      {u"scroll-snap-align: none;"},
      {u"scroll-snap-align: start;"},
      {u"scroll-snap-align: start end;"},
      {u"scroll-snap-align: center center", u"scroll-snap-align: center;"},
      {u"scroll-snap-type: none;"},
      {u"scroll-snap-type: x;"},
      {u"scroll-snap-type: y proximity", u"scroll-snap-type: y;"},
      {u"scroll-snap-type: both mandatory;"},
      {u"scroll-snap-type: inline;"},
      {u"scrollbar-gutter: auto;"},
      {u"scrollbar-gutter: stable;"},
      {u"scrollbar-gutter: stable both-edges;"},
      {u"scrollbar-gutter: both-edges stable",
       u"scrollbar-gutter: stable both-edges;"},
      {u"scroll-marker-group: none;"},
      {u"scroll-marker-group: before;"},
      {u"scroll-marker-group: after tabs;"},
      {u"touch-action: auto;"},
      {u"touch-action: none;"},
      {u"touch-action: manipulation;"},
      {u"touch-action: pan-x pan-y;"},
      {u"touch-action: pan-y pan-x pinch-zoom",
       u"touch-action: pan-x pan-y pinch-zoom;"},
      {u"touch-action: pinch-zoom pan-left",
       u"touch-action: pan-left pinch-zoom;"},
      {u"touch-action: pan-up;"},
      {u"will-change: auto;"},
      {u"will-change: transform, opacity;"},
      {u"will-change: scroll-position, contents;"},
      {u"will-change: foo, --x;"},
      {u"will-change: Transform;"},
      {u"will-change: -webkit-transform;"},
      {u"page-break-after: always", u"break-after: page;"},
      {u"page-break-before: avoid", u"break-before: avoid;"},
      {u"page-break-inside: avoid", u"break-inside: avoid;"},
      {u"page-break-after: left", u"break-after: left;"},
      {u"page-break-inside: auto", u"break-inside: auto;"},
      {u"-webkit-column-break-after: always", u"break-after: column;"},
      {u"-webkit-column-break-before: avoid", u"break-before: avoid;"},
      {u"-webkit-column-break-inside: avoid", u"break-inside: avoid;"},
      {u"page: auto;"},
      {u"page: a;"},
      {u"page: Foo;"},
      {u"size: auto;"},
      {u"size: a4;"},
      {u"size: A5 landscape", u"size: a5 landscape;"},
      {u"size: portrait;"},
      {u"size: landscape letter", u"size: letter landscape;"},
      {u"size: 10px;"},
      {u"size: 10px 10px;"},
      {u"size: 1in 2in;"},
      {u"interest-delay: normal",
       u"interest-delay-start: normal; interest-delay-end: normal;"},
      {u"interest-delay: 1s",
       u"interest-delay-start: 1s; interest-delay-end: 1s;"},
      {u"interest-delay: 1s 2s",
       u"interest-delay-start: 1s; interest-delay-end: 2s;"},
      {u"interest-delay: 1s normal",
       u"interest-delay-start: 1s; interest-delay-end: normal;"},
      {u"interest-delay-start: 0s;"},
      {u"interest-delay-end: calc(1s + 1ms)",
       u"interest-delay-end: calc(1.001s);"},
      {u"view-transition-name: none;"},
      {u"view-transition-name: a;"},
      {u"view-transition-name: match-element;"},
      {u"view-transition-class: none;"},
      {u"view-transition-class: a b;"},
      {u"view-transition-group: normal;"},
      {u"view-transition-group: contain;"},
      {u"view-transition-group: nearest;"},
      {u"view-transition-group: a;"},
  });
  ExpectRefused({u"scroll-marker-group: links before",
                 u"scroll-snap-align: auto",
                 u"scroll-snap-align: start end center",
                 u"scroll-snap-align: none,none",
                 u"scroll-snap-type: mandatory",
                 u"scroll-snap-type: none mandatory",
                 u"scroll-snap-type: x y",
                 u"scrollbar-gutter: both-edges",
                 u"scrollbar-gutter: auto both-edges",
                 u"scrollbar-gutter: stable stable",
                 u"scroll-marker-group: links",
                 u"scroll-marker-group: none tabs",
                 u"scroll-marker-group: before after",
                 u"touch-action: pan-x pan-x",
                 u"touch-action: pan-x pan-left",
                 u"touch-action: none pan-x",
                 u"touch-action: auto none",
                 u"touch-action: pan-x,pan-y",
                 u"will-change: auto, transform",
                 u"will-change: none",
                 u"will-change: all",
                 u"will-change: will-change",
                 u"will-change: default",
                 u"will-change: transform opacity",
                 u"will-change: a,",
                 u"page-break-after: page",
                 u"page-break-inside: always",
                 u"page-break-after: avoid left",
                 u"-webkit-column-break-after: left",
                 u"-webkit-column-break-inside: always",
                 u"page: a b",
                 u"page: 'a'",
                 u"page: default",
                 u"size: -1px",
                 u"size: 10%",
                 u"size: a4 a5",
                 u"size: portrait landscape",
                 u"size: 1px 2px 3px",
                 u"size: a6",
                 u"interest-delay: -1s",
                 u"interest-delay: 1",
                 u"interest-delay: 1s 2s 3s",
                 u"interest-delay-start: auto",
                 u"view-transition-name: auto",
                 u"view-transition-name: a b",
                 u"view-transition-name: default",
                 u"view-transition-class: none a",
                 u"view-transition-class: a none",
                 u"view-transition-group: a b"});
}

}  // namespace

}  // namespace mitto
