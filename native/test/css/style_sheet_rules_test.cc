// Sheets with the rules that Chrome 157's CSSOM gave for each, as
// style_sheet_text.h writes them.

#include "mitto/css/style_sheet_rules.h"

#include <string>
#include <string_view>

#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/css/style_sheet_text.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

struct SheetTestCase {
  const char16_t* sheet;
  const char16_t* rules;
};

constexpr SheetTestCase kCases[] = {
    {u"a { float: left } b { clear: both }",
     u"a { float: left; } b { clear: both; }"},
    {u"a { float: left; b { clear: both } float: right }",
     u"a { float: left; & b { clear: both; } { float: right; } }"},
    {u"a { float: left; b { clear: both } float: right; @media print { float: "
     u"none } clear: left }",
     u"a { float: left; & b { clear: both; } { float: right; } @media print { "
     u"{ float: none; } } { clear: left; } }"},
    {u"a { & { float: left } } ", u"a { & { float: left; } }"},
    {u"a { & b, c & , & { float: left } }",
     u"a { & b, c &, & { float: left; } }"},
    {u"a, b { > c, + d, ~ e { float: left } }",
     u"a, b { & > c, & + d, & ~ e { float: left; } }"},
    {u"a { :is(b, &) c { } d & { } & & { } &&{ } }",
     u"a { :is(b, &) c { } d & { } & & { } && { } }"},
    {u"a { b:hover { float: left } }", u"a { & b:hover { float: left; } }"},
    {u"a { b:hover { float: left }; clear: both }",
     u"a { & b:hover { float: left; } { clear: both; } }"},
    {u"a { b:hover c; clear: both }", u"a { clear: both; }"},
    {u"a { float: left b { clear: both } }", u"a { }"},
    {u"a { float: left { } clear: both }", u"a { clear: both; }"},
    {u"a { float:hover { float: left } clear: both }",
     u"a { & float:hover { float: left; } { clear: both; } }"},
    {u"a { --x: { float: left } clear: both }",
     u"a { --x: { float: left } clear: both; }"},
    {u"a { --x:hover { } clear: both }", u"a { --x: hover { } clear: both; }"},
    {u"a { --x:hover { } !foo; clear: both }", u"a { clear: both; }"},
    {u"a { --x: a b c; --y:; --z: ; --: 1; --w }",
     u"a { --x: a b c; --y: ; --z: ; }"},
    {u"--x:hover { } a { float: left }", u"a { float: left; }"},
    {u"--x:hover { float: left; } b { } c { float: left }",
     u"b { } c { float: left; }"},
    {u"--x :hover { float: left }", u""},
    {u"a { }  b{}/* c */ d { } <!-- e { } --> f { }",
     u"a { } b { } d { } e { } f { }"},
    {u"@media print { <!-- a { } --> b { } }", u"@media print { }"},
    {u"a { <!-- b { } --> float: left }", u"a { }"},
    {u"@media { a { float: left } }", u"@media { a { float: left; } }"},
    {u"@media print, (min-width: 1px) { a { float: left } @media screen { b { "
     u"} } }",
     u"@media print, (min-width: 1px) { a { float: left; } @media screen { b { "
     u"} } }"},
    {u"@media !!! { a { float: left } }",
     u"@media not all { a { float: left; } }"},
    {u"@media (min-width: 1px { a { } } b { }", u""},
    {u"@media print; a { }", u"a { }"},
    {u"@media print a { } b { }", u"@media not all { } b { }"},
    {u"@MEDIA print { a { } }", u"@media print { a { } }"},
    {u"@supports (float: left) { a { } }",
     u"@supports (float: left) { a { } }"},
    {u"@supports  ( float :  left )  and   (clear:both) { a { } }",
     u"@supports ( float : left ) and (clear:both) { a { } }"},
    {u"@supports not (float: left) { a { } }",
     u"@supports not (float: left) { a { } }"},
    {u"@supports (float: left) and (clear: both) or (a: b) { a { } } b { }",
     u"b { }"},
    {u"@supports selector(a > b) { a { } }",
     u"@supports selector(a > b) { a { } }"},
    {u"@supports { a { } } b { }", u"b { }"},
    {u"@supports (float: left); a { }", u"a { }"},
    {u"@supports (float: left) x { a { } } b { }", u"b { }"},
    {u"@supports/**/(float: left)/**/{ a { } }",
     u"@supports (float: left)/**/ { a { } }"},
    {u"@supports (--x: y) { a { } }", u"@supports (--x: y) { a { } }"},
    {u"@supports (float: \"a\t b\") { a { } }",
     u"@supports (float: \"a b\") { a { } }"},
    {u"@layer a; @layer b, c.d; e { }", u"@layer a; @layer b, c.d; e { }"},
    {u"@layer a { b { } } @layer { c { } } @layer a.b { @layer c; }",
     u"@layer a { b { } } @layer { c { } } @layer a.b { @layer c; }"},
    {u"@layer a, b { } c { }", u"c { }"},
    {u"@layer ; a { }", u"a { }"},
    {u"@layer; a { }", u"a { }"},
    {u"@layer a b; c { }", u"c { }"},
    {u"@layer a. b; c { }", u"c { }"},
    {u"@layer a .b; c { }", u"c { }"},
    {u"@layer a.b.; c { }", u"c { }"},
    {u"@layer initial; @layer a.inherit; b { }",
     u"@layer initial; @layer a.inherit; b { }"},
    {u"@layer a { float: left; b { } }", u"@layer a { }"},
    {u"@layer a", u"@layer a;"},
    {u"@layer", u""},
    {u"@layer a,", u""},
    {u"@layer \\61 .b\\ c; d { }", u"@layer a.b\\ c; d { }"},
    {u"a { @layer b; float: left }", u"a { float: left; }"},
    {u"a { @layer b { float: left } clear: both }",
     u"a { @layer b { { float: left; } } { clear: both; } }"},
    {u"a { @layer b { & { float: left } } }",
     u"a { @layer b { & { float: left; } } }"},
    {u"a { @media print { @layer b; float: left } }",
     u"a { @media print { { float: left; } } }"},
    {u"@layer a; @import \"b\"; @layer c; @import \"d\"; e { }",
     u"@layer a; @import url(\"b\"); @layer c; e { }"},
    {u"@import \"a\"; @import url(b); @import url(\"c\"); @import url( \"d\" ) "
     u";",
     u"@import url(\"a\"); @import url(\"b\"); @import url(\"c\"); @import "
     u"url(\"d\");"},
    {u"@import \"a\" layer; @import \"b\" layer(c); @import \"d\" layer(e.f); "
     u"@import \"g\" layer(h i); @import \"j\" layer();",
     u"@import url(\"a\") layer; @import url(\"b\") layer(c); @import "
     u"url(\"d\") layer(e.f); @import url(\"g\") layer(h i); @import "
     u"url(\"j\") layer();"},
    {u"@import \"a\" layer(b) supports(float: left) print; c { }",
     u"@import url(\"a\") layer(b) supports(float: left) print; c { }"},
    {u"@import \"a\" supports(float: left) layer(b); c { }",
     u"@import url(\"a\") supports(float: left) layer(b); c { }"},
    {u"@import \"a\" supports(not (float: left)); c { }",
     u"@import url(\"a\") supports(not (float: left)); c { }"},
    {u"@import \"a\" supports((float: left) and (clear: both)) print, screen; "
     u"c { }",
     u"@import url(\"a\") supports((float: left) and (clear: both)) print, "
     u"screen; c { }"},
    {u"@import \"a\" supports(foo: bar); b { }", u"b { }"},
    {u"@import \"a\" supports(); b { }", u"b { }"},
    {u"@import \"a\" supports( float: left ); b { }",
     u"@import url(\"a\") supports(float: left ); b { }"},
    {u"@import \"a\" supports(float: left !important); b { }",
     u"@import url(\"a\") supports(float: left !important); b { }"},
    {u"@import \"a\" supports(--x: y); b { }",
     u"@import url(\"a\") supports(--x: y); b { }"},
    {u"@import \"a\" supports(float: left) x { } b { }", u"b { }"},
    {u"@import \"a\" { } b { }", u"b { }"},
    {u"@import \"a\" print { } b { }", u"b { }"},
    {u"@import a; b { }", u"b { }"},
    {u"@import; b { }", u"b { }"},
    {u"@import \"a", u"@import url(\"a\");"},
    {u"@import \"a\" print", u"@import url(\"a\") print;"},
    {u"@import url(\"a\" integrity(\"b\")); @import url(\"a\" "
     u"cross-origin(anonymous)); @import url(\"a\" "
     u"referrer-policy(no-referrer));",
     u"@import url(\"a\" integrity(\"b\")); @import url(\"a\" "
     u"cross-origin(anonymous)); @import url(\"a\" "
     u"referrer-policy(no-referrer));"},
    {u"@import url(\"a\" cross-origin(use-credentials) integrity(\"b\") "
     u"referrer-policy(origin)) layer print;",
     u"@import url(\"a\" cross-origin(use-credentials) integrity(\"b\") "
     u"referrer-policy(origin)) layer print;"},
    {u"@import url(\"a\" crossorigin(anonymous)); b { }", u"b { }"},
    {u"@import url(\"a\" integrity(\"b\") integrity(\"c\")); d { }", u"d { }"},
    {u"@import url(\"a\" integrity(b)); d { }", u"d { }"},
    {u"@import url(\"a\" x); b { }", u"b { }"},
    {u"@import url(); @import \"\"; b { }",
     u"@import url(\"\"); @import url(\"\"); b { }"},
    {u"@import url(a b); c { }", u"c { }"},
    {u"a { } @import \"b\"; c { }", u"a { } c { }"},
    {u"@import \"a\"; b { } @import \"c\";", u"@import url(\"a\"); b { }"},
    {u"nonsense!! { } @import \"a\";", u"@import url(\"a\");"},
    {u"@media print { @import \"a\"; b { } }", u"@media print { b { } }"},
    {u"a { @import \"b\"; float: left }", u"a { float: left; }"},
    {u"@charset \"utf-8\"; @import \"a\"; b { }", u"@import url(\"a\"); b { }"},
    {u"@charset x; a { }", u"a { }"},
    {u"@namespace \"a\"; @namespace b url(c); @namespace d \"e\"; @import "
     u"\"f\"; d|g, |h, *|i, j { } k|l { } m { }",
     u"@namespace url(\"a\"); @namespace b url(\"c\"); @namespace d "
     u"url(\"e\"); d|g, |h, *|i, j { } m { }"},
    {u"@namespace a \"b\"; a|*, a|c[a|d], [*|e], [|f], *|*, |* { }",
     u"@namespace a url(\"b\"); a|*, a|c[a|d], [*|e], [f], *, |* { }"},
    {u"@namespace \"a\"; *, b, *|*, |c { }",
     u"@namespace url(\"a\"); *, b, *|*, |c { }"},
    {u"@namespace \"a\"; :is(b), *:hover, :not(*) { }",
     u"@namespace url(\"a\"); :is(b), :hover, :not(*) { }"},
    {u"@namespace a; b { }", u"b { }"},
    {u"@namespace a b \"c\"; d { }", u"d { }"},
    {u"@namespace a \"b\" x; c { }", u"c { }"},
    {u"@namespace url(\"a\" integrity(\"b\")); c { }", u"c { }"},
    {u"@namespace \"a\" { } b { }", u"b { }"},
    {u"@namespace A \"x\"; @namespace a \"y\"; A|b { } a|b { }",
     u"@namespace A url(\"x\"); @namespace a url(\"y\"); A|b { } a|b { }"},
    {u"a { } @namespace b \"c\"; b|d { } e { }", u"a { } e { }"},
    {u"@namespace a \"b\"; @media print { a|c { } d|e { } }",
     u"@namespace a url(\"b\"); @media print { a|c { } }"},
    {u"@font-face { font-family: a; src: url(b) }",
     u"@font-face { font-family: a; src: url(\"b\"); }"},
    {u"@font-face { font-family: \"a b\"; src: url(\"c\") format(\"woff2\"), "
     u"local(d e), local(\"f\") ; unicode-range: U+26, U+0-7F, U+4?? ; "
     u"font-display: swap }",
     u"@font-face { font-family: \"a b\"; src: url(\"c\") format(\"woff2\"), "
     u"local(\"d e\"), local(\"f\"); unicode-range: U+26, U+0-7F, U+400-4FF; "
     u"font-display: swap; }"},
    {u"@font-face { font-family: a b; src: url(c) format(woff2) "
     u"tech(variations, color-COLRv1); float: left; --x: y }",
     u"@font-face { font-family: \"a b\"; src: url(\"c\") format(\"woff2\") "
     u"tech(variations, color-colrv1); }"},
    {u"@font-face { font-family: a, b; src: nonsense; font-display: x; "
     u"unicode-range: U+110000 }",
     u"@font-face { }"},
    {u"@font-face { font-family: serif; src: url(a) format(\"x\") }",
     u"@font-face { }"},
    {u"@font-face { FONT-FAMILY: a; font-family: b !important; src: url(c); "
     u"src: local(d) }",
     u"@font-face { font-family: a; src: local(\"d\"); }"},
    {u"@font-face { a { float: left } font-family: b }", u"@font-face { }"},
    {u"@font-face { @media print { } font-family: b }",
     u"@font-face { font-family: b; }"},
    {u"@font-face { font-family: initial; src: inherit }", u"@font-face { }"},
    {u"@font-face { font-family: var(--a); src: var(--b) }", u"@font-face { }"},
    {u"@font-face { font-weight: 400 700 }",
     u"@font-face { font-weight: 400 700; }"},
    {u"@font-face { font-weight: 700 400 }",
     u"@font-face { font-weight: 700 400; }"},
    {u"@font-face { font-weight: bold }", u"@font-face { font-weight: bold; }"},
    {u"@font-face { font-weight: auto }", u"@font-face { font-weight: auto; }"},
    {u"@font-face { font-weight: lighter }", u"@font-face { }"},
    {u"@font-face { font-weight: 1 2 3 }", u"@font-face { }"},
    {u"@font-face { font-stretch: 50% 200% }",
     u"@font-face { font-stretch: 50% 200%; }"},
    {u"@font-face { font-stretch: condensed }",
     u"@font-face { font-stretch: condensed; }"},
    {u"@font-face { font-stretch: 50px }", u"@font-face { }"},
    {u"@font-face { font-style: oblique 10deg 20deg }",
     u"@font-face { font-style: oblique 10deg 20deg; }"},
    {u"@font-face { font-style: oblique }",
     u"@font-face { font-style: oblique; }"},
    {u"@font-face { font-style: italic }",
     u"@font-face { font-style: italic; }"},
    {u"@font-face { font-style: oblique 20deg 10deg }",
     u"@font-face { font-style: oblique 20deg 10deg; }"},
    {u"@font-face { font-style: oblique 100deg }", u"@font-face { }"},
    {u"@font-face { ascent-override: 50% }",
     u"@font-face { ascent-override: 50%; }"},
    {u"@font-face { ascent-override: normal }",
     u"@font-face { ascent-override: normal; }"},
    {u"@font-face { ascent-override: -1% }", u"@font-face { }"},
    {u"@font-face { descent-override: 1 }", u"@font-face { }"},
    {u"@font-face { line-gap-override: 0% }",
     u"@font-face { line-gap-override: 0%; }"},
    {u"@font-face { size-adjust: 90% }", u"@font-face { size-adjust: 90%; }"},
    {u"@font-face { size-adjust: normal }", u"@font-face { }"},
    {u"@font-face { size-adjust: -1% }", u"@font-face { }"},
    {u"@font-face { font-feature-settings: 'liga' 0 }",
     u"@font-face { font-feature-settings: \"liga\" 0; }"},
    {u"@font-face { font-variation-settings: 'wght' 1 }",
     u"@font-face { font-variation-settings: \"wght\" 1; }"},
    {u"@font-face a { font-family: b } c { }", u"c { }"},
    {u"@font-face; a { }", u"a { }"},
    {u"@font-face", u""},
    {u"@font-face { font-family: a", u"@font-face { font-family: a; }"},
    {u"a { @font-face { font-family: b } float: left }", u"a { float: left; }"},
    {u"@keyframes a { from { float: left } to { float: right } }",
     u"@keyframes a { 0% { float: left; } 100% { float: right; } }"},
    {u"@keyframes a { 0% { } 100%, 50.5% { clear: both } FROM, To { } }",
     u"@keyframes a { 0% { } 100%, 50.5% { clear: both; } 0%, 100% { } }"},
    {u"@keyframes a { -1% { } 101% { } 0 { } 50 { } x { } 10% 20% { } 10%, { } "
     u", 10% { } 30% { float: left } }",
     u"@keyframes a { 30% { float: left; } }"},
    {u"@keyframes a { cover 10% { } entry 0%, exit 120% { } contain -5% { } "
     u"cover { } scroll 10% { } exit-crossing 1% { } }",
     u"@keyframes a { cover 10% { } entry 0%, exit 120% { } contain -5% { } "
     u"scroll 10% { } exit-crossing 1% { } }"},
    {u"@keyframes a { from { float: left !important; clear: both; --x: y; b { "
     u"} } }",
     u"@keyframes a { 0% { clear: both; --x: y; } }"},
    {u"@keyframes a { from { animation-name: x; animation: x 1s } }",
     u"@keyframes a { 0% { } }"},
    {u"@keyframes \"a b\" { } @keyframes none { } @keyframes \"none\" { } "
     u"@keyframes initial { } @keyframes \"\" { } @keyframes \"initial\" { }",
     u"@keyframes a b { } @keyframes none { } @keyframes initial { }"},
    {u"@keyframes { } @keyframes a b { } @keyframes a; b { }", u"b { }"},
    {u"@keyframes a { @media print { from { } } to { } }",
     u"@keyframes a { 100% { } }"},
    {u"@keyframes a { from; to { } }", u"@keyframes a { }"},
    {u"@keyframes a { from { } to", u"@keyframes a { 0% { } }"},
    {u"@-webkit-keyframes a { from { float: left } }",
     u"@keyframes a { 0% { float: left; } }"},
    {u"@-moz-keyframes a { from { float: left } } b { }", u"b { }"},
    {u"a { @keyframes b { from { } } float: left }", u"a { float: left; }"},
    {u"@page { float: left }", u"@page { float: left; }"},
    {u"@page a { } @page :first { } @page a:left { } @page a :left { } @page "
     u":nope { } @page a b { } @page :RIGHT { } @page auto { } @page a, b { }",
     u"@page a { } @page :first { } @page a:left { } @page :right { } @page "
     u"auto { }"},
    {u"@page { @top-left { float: left } @bottom-center { } @nope { } clear: "
     u"both }",
     u"@page { clear: both; @top-left { float: left; } @bottom-center { } }"},
    {u"@page { float: left; @top-left { } clear: both; @left-middle { clear: "
     u"left } }",
     u"@page { float: left; clear: both; @top-left { } @left-middle { clear: "
     u"left; } }"},
    {u"@page { a { float: left } clear: both }", u"@page { }"},
    {u"@page { @top-left x { } @top-right; clear: both }",
     u"@page { clear: both; }"},
    {u"@top-left { float: left } a { }", u"a { }"},
    {u"@page { @media print { } clear: both }", u"@page { clear: both; }"},
    {u"@property --a { syntax: \"*\"; inherits: false }",
     u"@property --a { syntax: \"*\"; inherits: false; }"},
    {u"@property --a { syntax: \"*\"; inherits: true; initial-value: b c }",
     u"@property --a { syntax: \"*\"; inherits: true; initial-value: b c; }"},
    {u"@property --a { syntax: \"<color>\"; inherits: true }", u""},
    {u"@property --a { syntax: \"a | b\"; inherits: true; initial-value: a }",
     u"@property --a { syntax: \"a | b\"; inherits: true; initial-value: a; }"},
    {u"@property --a { syntax: \"<nope>\"; inherits: true; initial-value: a }",
     u""},
    {u"@property --a { syntax: \"*\"; inherits: nope }", u""},
    {u"@property --a { syntax: \"*\" }", u""},
    {u"@property --a { inherits: true }", u""},
    {u"@property --a { syntax: \"*\"; inherits: true; inherits: false; syntax: "
     u"\"a\"; initial-value: a }",
     u"@property --a { syntax: \"a\"; inherits: false; initial-value: a; }"},
    {u"@property --a { syntax: \"*\"; inherits: true; initial-value: var(--b) "
     u"}",
     u""},
    {u"@property --a { syntax: \"*\"; inherits: true; initial-value: }",
     u"@property --a { syntax: \"*\"; inherits: true; }"},
    {u"@property --a { syntax: \"*\"; inherits: true; initial-value: inherit }",
     u""},
    {u"@property --a { syntax: *; inherits: true }", u""},
    {u"@property a { syntax: \"*\"; inherits: true } @property -- { syntax: "
     u"\"*\"; inherits: true } @property --a --b { syntax: \"*\"; inherits: "
     u"true } c { }",
     u"c { }"},
    {u"@property --a { syntax: \"*\"; inherits: true !important; float: left }",
     u""},
    {u"@property --A\\ b { syntax: \"*\"; inherits: true }",
     u"@property --A\\ b { syntax: \"*\"; inherits: true; }"},
    {u"@starting-style { a { float: left } }",
     u"@starting-style { a { float: left; } }"},
    {u"@starting-style x { a { } } b { }", u"b { }"},
    {u"@starting-style; b { }", u"b { }"},
    {u"a { @starting-style { float: left; b { } } }",
     u"a { @starting-style { { float: left; } & b { } } }"},
    {u"@container (width > 1px) { a { } } @container a { } @container a (width "
     u"> 1px), b { } @container none { } @container { } c { }",
     u"@container @container @container c { }"},
    {u"@container style(--x: y) { } @container not (a: b) { } @container a b { "
     u"} @container a and (b) { } c { }",
     u"@container @container c { }"},
    {u"@scope { } @scope (a) { } @scope (a) to (b) { } @scope to (b) { } "
     u"@scope (> a) { } @scope a { } @scope (a) to (> b) { } @scope (&) { }",
     u"@scope @scope @scope @scope @scope @scope"},
    {u"@counter-style a { } @counter-style none { } @counter-style decimal { } "
     u"@counter-style disc { } @counter-style Circle { } @counter-style a b { "
     u"} @counter-style \"a\" { }",
     u"@counter-style"},
    {u"@font-feature-values a { } @font-feature-values a, b c { } "
     u"@font-feature-values serif { } @font-feature-values \"a\" { } "
     u"@font-feature-values { }",
     u"@font-feature-values @font-feature-values @font-feature-values"},
    {u"@font-palette-values --a { } @font-palette-values a { } "
     u"@font-palette-values -- { } @font-palette-values --a b { }",
     u"@font-palette-values @font-palette-values"},
    {u"@position-try --a { } @position-try a { } @position-try --a b { }",
     u"@position-try"},
    {u"@view-transition { } @view-transition a { }", u"@view-transition"},
    {u"@function --a() { } @function --a(--b) { } @function --a(--b <length>: "
     u"1px, --c) returns <color> { } @function a() { } @function --a { } "
     u"@function --a(b) { } @function --a(--b, --b) { }",
     u"@function @function @function @function @function"},
    {u"@custom-media --a (width > 1px); b { }", u"b { }"},
    {u"@apply --a; b { } @mixin --a { } @contents; @result { } c { }",
     u"b { } c { }"},
    {u"@nope { } @nope; a { }", u"a { }"},
    {u"@nope { b { } } a { }", u"a { }"},
    {u"a { @nope { } float: left; @nope; clear: both }",
     u"a { float: left; clear: both; }"},
    {u"a { @nope float: left; clear: both }", u"a { clear: both; }"},
    {u"a { @media print { float: left; b { } clear: both } }",
     u"a { @media print { { float: left; } & b { } { clear: both; } } }"},
    {u"a { @supports (float: left) { float: left } @container (width > 1px) { "
     u"float: left } @scope (b) { float: left } clear: both }",
     u"a { @supports (float: left) { { float: left; } } @container @scope { "
     u"clear: both; } }"},
    {u"a { @page { } @namespace b \"c\"; @property --x { syntax: \"*\"; "
     u"inherits: true } float: left }",
     u"a { float: left; }"},
    {u"a { float: left; ; ; clear: both; }",
     u"a { float: left; clear: both; }"},
    {u"a { ; b { } ; }", u"a { & b { } }"},
    {u"a { : float: left; clear: both }", u"a { clear: both; }"},
    {u"a { float: left }} b { } c { }", u"a { float: left; } c { }"},
    {u"a ] b { } c { }", u"c { }"},
    {u"a ) { } b { }", u"b { }"},
    {u"a { ) float: left; clear: both }", u"a { clear: both; }"},
    {u"a { [float: left; clear: both] visibility: hidden }", u"a { }"},
    {u"a { float: left", u"a { float: left; }"},
    {u"a { b { c { d { float: left",
     u"a { & b { & c { & d { float: left; } } } }"},
    {u"a { } b", u"a { }"},
    {u"a", u""},
    {u"{ } b { }", u"b { }"},
    {u"{ float: left } b { }", u"b { }"},
    {u"a { { float: left } clear: both }", u"a { clear: both; }"},
    {u", a { } b { }", u"b { }"},
    {u"a, { } b { }", u"b { }"},
    {u"a,, b { } c { }", u"c { }"},
    {u"a { , b { } clear: both }", u"a { clear: both; }"},
    {u"a:nope { } b { }", u"b { }"},
    {u"a, b:nope { } c { }", u"c { }"},
    {u":is(a:nope, b) { } c { }", u":is(b) { } c { }"},
    {u"a::before { } a::before:hover { } ::before { & { } } ::slotted(a) { } "
     u"::part(a) { }",
     u"a::before { } ::before { & { } } ::slotted(a) { } ::part(a) { }"},
    {u"a { ::before { } &::before { } & ::before { } :hover { } &:hover { } }",
     u"a { & ::before { } &::before { } & ::before { } & :hover { } &:hover { "
     u"} }"},
    {u"#a, .b, [c], [d=e], [f=\"g\" i], [h=i s], [j~=k], [l|=m], [n^=\"o\"], "
     u"[p$=q], [r*=s] { }",
     u""},
    {u"A.B#C[D=E]:HOVER::BEFORE { }", u"a.B#C[d=\"E\"]:hover::before { }"},
    {u"a:nth-child(2n+1), a:nth-child(odd), a:nth-child(even of .b), "
     u"a:nth-last-child(-n + 3), a:nth-of-type(0n+5), a:nth-child(+n) { }",
     u"a:nth-child(2n+1), a:nth-child(2n+1), a:nth-child(2n of .b), "
     u"a:nth-last-child(-n+3), a:nth-of-type(5), a:nth-child(n) { }"},
    {u"a:not(b, c), a:has(> b, + c), a:where(d), :host(a), :host, :root, "
     u":lang(en, \"fr\"), :dir(ltr) { }",
     u""},
    {u"\\31 a, .\\31 b, #\\#c, .a\\.b, [a\\ b=\"c\\\"d\"] { }",
     u"\\31 a, .\\31 b, #\\#c, .a\\.b, [a\\ b=\"c\\\"d\"] { }"},
    {u"a>b+c~d e{ }", u"a > b + c ~ d e { }"},
    {u"a/**/b, a /**/ c, a/**/>/**/d { }", u""},
    {u"a|b { } *|b { } |b { } c { }", u"b { } |b { } c { }"},
    {u"a { float: left !important; clear: both!important; visibility: hidden ! "
     u"important; float: none }",
     u"a { float: left !important; clear: both !important; visibility: hidden "
     u"!important; }"},
    {u"a { float: left; float: right; float: nope; FLOAT: none }",
     u"a { float: none; }"},
    {u"a { float: var(--x); clear: var(--x, left); visibility: var() }",
     u"a { float: var(--x); clear: var(--x, left); }"},
    {u"a { float: initial; clear: inherit; visibility: unset; float: "
     u"revert-layer }",
     u"a { clear: inherit; visibility: unset; float: revert-layer; }"},
    {u"a { float : left; clear: both ; nope: x; float left; }",
     u"a { float: left; clear: both; }"},
    {u"a { float: left; /* b { } */ clear: both }",
     u"a { float: left; clear: both; }"},
    {u"a { float: \"b; clear: both }", u"a { }"},
    {u"a { float: \"b\n c; clear: both }", u"a { clear: both; }"},
    {u"a { float: url(b c); clear: both }", u"a { clear: both; }"},
    {u"a { float: (; clear: both); visibility: hidden }",
     u"a { visibility: hidden; }"},
    {u"a { float: {; clear: both}; visibility: hidden }",
     u"a { visibility: hidden; }"},
    {u"a { --x: ); clear: both }", u"a { clear: both; }"},
    {u"a { --x: ]; clear: both } b { }", u"a { clear: both; } b { }"},
    {u"a { --x: \"b\n c; clear: both }", u"a { clear: both; }"},
    {u"a { --x: url(b c); clear: both }", u"a { clear: both; }"},
    {u"a { --x: {a:b}; --y: {a:b} c; --z: a {b} }",
     u"a { --x: {a:b}; --y: {a:b} c; --z: a {b}; }"},
    {u"a { --x: [;]; --y: a!important; --z: !important; --w: a ! b }",
     u"a { --x: [;]; --y: a !important; --z:  !important; }"},
    {u"a { --x: <!-- b --> }", u"a { --x: <!-- b -->; }"},
};

TEST(StyleSheetRulesTest, RulesOfChrome) {
  for (const SheetTestCase& test : kCases) {
    SCOPED_TRACE(std::u16string_view(test.sheet));
    EXPECT_EQ(
        std::u16string_view(test.rules),
        StyleSheetText(*ParseStyleSheet(test.sheet, MakeTestParserContext())));
  }
}

// StyleSheetContents::HasSyntacticallyValidCSSHeader().
TEST(StyleSheetRulesTest, StartsWithRule) {
  const auto starts_with_rule = [](std::u16string_view sheet) {
    return ParseStyleSheet(sheet, MakeTestParserContext())->starts_with_rule;
  };
  EXPECT_TRUE(starts_with_rule(u"a { } @unknown;"));
  EXPECT_TRUE(starts_with_rule(u" /* */ <!-- a { }"));
  EXPECT_TRUE(starts_with_rule(u"@import 'a.css';"));
  EXPECT_FALSE(starts_with_rule(u""));
  EXPECT_FALSE(starts_with_rule(u"/* */"));
  EXPECT_FALSE(starts_with_rule(u"@unknown; a { }"));
  // Blink's ConsumeCharsetRule() takes every one for an error.
  EXPECT_FALSE(starts_with_rule(u"@charset \"utf-8\"; a { }"));
  EXPECT_FALSE(starts_with_rule(u"a, { } a { }"));
}

// The parser recurses once for each rule in a rule. Chrome 157 for macOS loads
// a sheet with 5,000 of them, and loses its renderer at 10,000, where its stack
// of 8 MiB is full. So does the Page program, past 10,000. This test program
// has 1 MiB on Windows, and a sanitizer's frames are larger, so 100 stand here
// for what every build takes.
TEST(StyleSheetRulesTest, DeeplyNestedRules) {
  constexpr int kDepth = 100;
  std::u16string sheet = u"a { ";
  std::u16string rules = u"a { ";
  for (int i = 1; i < kDepth; ++i) {
    sheet += u"b { ";
    rules += u"& b { ";
  }
  sheet += u"float: left; ";
  rules += u"float: left; ";
  for (int i = 1; i < kDepth; ++i) {
    sheet += u"} ";
    rules += u"} ";
  }
  sheet += u"}";
  rules += u"}";
  EXPECT_EQ(rules,
            StyleSheetText(*ParseStyleSheet(sheet, MakeTestParserContext())));
}

}  // namespace

}  // namespace mitto
