// Sheets with the rules that Chrome 157's CSSOM gave for each, as
// style_sheet_text.h writes them.

#include "mitto/css/style_sheet_rules.h"

#include <memory>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/css/css_parser_mode.h"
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
    {u"@property --a { syntax: \"<image>\"; inherits: true; initial-value: "
     u"url(a.png) }",
     u"@property --a { syntax: \"<image>\"; inherits: true; initial-value: "
     u"url(a.png); }"},
    {u"@property --a { syntax: \"<image>\"; inherits: true; initial-value: red "
     u"}",
     u""},
    {u"@property --a { syntax: \"<image>#\"; inherits: true; initial-value: "
     u"url(a.png), linear-gradient(red, blue) }",
     u"@property --a { syntax: \"<image>#\"; inherits: true; initial-value: "
     u"url(a.png), linear-gradient(red, blue); }"},
    {u"@property --a { syntax: \"<image>\"; inherits: true; initial-value: "
     u"light-dark(red, blue) }",
     u""},
    {u"@property --a { syntax: \"<transform-list>\"; inherits: true; "
     u"initial-value: rotate(1deg) scale(2) }",
     u"@property --a { syntax: \"<transform-list>\"; inherits: true; "
     u"initial-value: rotate(1deg) scale(2); }"},
    {u"@property --a { syntax: \"<transform-list>\"; inherits: true; "
     u"initial-value: none }",
     u"@property --a { syntax: \"<transform-list>\"; inherits: true; "
     u"initial-value: none; }"},
    {u"@property --a { syntax: \"<transform-list> | none\"; inherits: true; "
     u"initial-value: none }",
     u"@property --a { syntax: \"<transform-list> | none\"; inherits: true; "
     u"initial-value: none; }"},
    {u"@property --a { syntax: \"<transform-function>\"; inherits: true; "
     u"initial-value: rotate(1deg) }",
     u"@property --a { syntax: \"<transform-function>\"; inherits: true; "
     u"initial-value: rotate(1deg); }"},
    {u"@property --a { syntax: \"<transform-function>\"; inherits: true; "
     u"initial-value: rotate(1deg) scale(2) }",
     u""},
    {u"@property --a { syntax: \"<transform-function>#\"; inherits: true; "
     u"initial-value: rotate(1deg), scale(2) }",
     u"@property --a { syntax: \"<transform-function>#\"; inherits: true; "
     u"initial-value: rotate(1deg), scale(2); }"},
    {u"@function --f(--a <image>: red) { result: 1 }", u""},
    {u"@function --f(--a type(<transform-list>): none) { result: 1 }",
     u"@function --f(--a <transform-list>: none) { { result: 1; } }"},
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
    {u"@container (width > 1px) { a { } } @container a { } @container a (width "
     u"> 1px), b { } @container none { } @container { } c { }",
     u"@container (width > 1px) { a { } } @container a { } @container a (width "
     u"> 1px), b { } c { }"},
    {u"@container style(--x: y) { } @container not (a: b) { } @container a b { "
     u"} @container a and (b) { } c { }",
     u"@container style(--x: y) { } @container not (a: b) { } c { }"},
    {u"@container (min-width: 1px) and (max-height:2em) { } @container "
     u"((width)) { } @container (width) or (height) and (width) { } @container "
     u"not ((width) or (height)) { }",
     u"@container (min-width: 1px) and (max-height: 2em) { } @container "
     u"((width)) { } @container not ((width) or (height)) { }"},
    {u"@container A\\ b (1px<width<=2px) { } @container (inline-size > 1cqw) { "
     u"} @container (block-size) { } @container (orientation: landscape) { } "
     u"@container (aspect-ratio > 1/2) { } @container (landscape = "
     u"orientation) { }",
     u"@container A\\ b (1px < width <= 2px) { } @container (inline-size > "
     u"1cqw) { } @container (block-size) { } @container (orientation: "
     u"landscape) { } @container (aspect-ratio > 1 / 2) { } @container "
     u"(landscape = orientation) { }"},
    {u"@container (width: calc(1px + 2em)) { } @container (width: 1) { } "
     u"@container (width: nope) { } @container (color) { } @container "
     u"(device-width: 1px) { } @container (hover: hover) { }",
     u"@container (width: calc(2em + 1px)) { } @container (width: 1) { } "
     u"@container (width: nope) { } @container (color) { } @container "
     u"(device-width: 1px) { } @container (hover: hover) { }"},
    {u"@container style(color: red) { } @container style( color : red ) { } "
     u"@container style(color) { } @container style(color:) { } @container "
     u"style(--x) { } @container style(--x:) { } @container style(--x: ) { } "
     u"@container style(nope: x) { } @container style(color: nope) { }",
     u"@container style(color: red) { } @container style( color : red ) { } "
     u"@container style(color) { } @container style(color:) { } @container "
     u"style(--x) { } @container style(--x: ) { } @container style(--x: ) { } "
     u"@container style(nope: x) { } @container style(color: nope) { }"},
    {u"@container style(color: red !important) { } @container style(--x: "
     u"a!important) { } @container style(margin: 1px) { } @container "
     u"style(--x: inherit) { } @container style(color: inherit) { } @container "
     u"style(color: var(--y)) { }",
     u"@container style(color: red !important) { } @container style(--x: a) { "
     u"} @container style(margin: 1px) { } @container style(--x: inherit) { } "
     u"@container style(color: inherit) { } @container style(color: var(--y)) "
     u"{ }"},
    {u"@container style((--a: b) and (--c: d)) { } @container style((--a: b) "
     u"or (--c)) { } @container style(not (--a: b)) { } @container style((--a: "
     u"b) and (--c: d) or (--e: f)) { } @container style(((--a))) { }",
     u"@container style((--a: b) and (--c: d)) { } @container style((--a: b) "
     u"or (--c)) { } @container style(not (--a: b)) { } @container "
     u"style(((--a))) { }"},
    {u"@container style(--a > 1px) { } @container style(1px < --a) { } "
     u"@container style(1px <= --a < 2px) { } @container style(1px < --a > "
     u"2px) { } @container style(1px = --a < 2px) { } @container style(1px <= "
     u"--a > 2px) { } @container style(--a = --b) { } @container style(--a > "
     u"1px + 2px) { }",
     u"@container style(--a > 1px) { } @container style(1px < --a) { } "
     u"@container style(1px <= --a < 2px) { } @container style(1px < --a > "
     u"2px) { } @container style(1px = --a < 2px) { } @container style(1px <= "
     u"--a > 2px) { } @container style(--a = --b) { } @container style(--a > "
     u"1px + 2px) { }"},
    {u"@container style((--a) b) { } @container style() { } @container style( "
     u") { } @container style(--a b) { } @container style(1px) { } c { }",
     u"@container style() { } @container style( ) { } @container style(--a b) "
     u"{ } @container style(1px) { } c { }"},
    {u"@container style(--a = red) { } @container style(1 < 2) { } @container "
     u"style(var(--a) > 1) { } @container style(--a >= calc(1px * 2)) { } "
     u"@container style(--a > inherit) { }",
     u"@container style(--a = red) { } @container style(1 < 2) { } @container "
     u"style(var(--a) > 1) { } @container style(--a >= calc(1px * 2)) { } "
     u"@container style(--a > inherit) { }"},
    {u"@container scroll-state(stuck: top) { } @container scroll-state(stuck) "
     u"{ } @container scroll-state(snapped: x) { } @container "
     u"scroll-state(scrollable: block-end) { } @container "
     u"scroll-state(scrolled: y) { } @container scroll-state(stuck: nope) { } "
     u"@container scroll-state(not (stuck: top)) { } @container "
     u"scroll-state((stuck: top) and (snapped: inline)) { } @container "
     u"scroll-state(width > 1px) { }",
     u"@container scroll-state(stuck: top) { } @container scroll-state(stuck) "
     u"{ } @container scroll-state(snapped: x) { } @container "
     u"scroll-state(scrollable: block-end) { } @container "
     u"scroll-state(scrolled: y) { } @container scroll-state(stuck: nope) { } "
     u"@container scroll-state(not (stuck: top)) { } @container "
     u"scroll-state((stuck: top) and (snapped: inline)) { } @container "
     u"scroll-state(width > 1px) { }"},
    {u"@container anchored(fallback: none) { } @container anchored(fallback: "
     u"--a) { } @container anchored(fallback: flip-block) { } @container "
     u"anchored(fallback: --a flip-inline) { } @container anchored(fallback: "
     u"top left) { } @container anchored(fallback) { } @container "
     u"anchored(fallback: nope) { } @container anchored(not (fallback: none)) "
     u"{ } @container anchored(x: y) { }",
     u"@container anchored(fallback: none) { } @container anchored(fallback: "
     u"--a) { } @container anchored(fallback: flip-block) { } @container "
     u"anchored(fallback: --a flip-inline) { } @container anchored(fallback: "
     u"left top) { } @container anchored(fallback) { } @container "
     u"anchored(fallback: nope) { } @container anchored(not (fallback: none)) "
     u"{ } @container anchored(x: y) { }"},
    {u"@container a style(--x: y) and scroll-state(stuck: top) { } @container "
     u"a not style(--x) { } @container style(--x) or (width > 1px) { }",
     u"@container a style(--x: y) and scroll-state(stuck: top) { } @container "
     u"a not style(--x) { } @container style(--x) or (width > 1px) { }"},
    {u"@container nope(x) { } @container (a b c) { } @container foo(a { b }) { "
     u"} @container (width > 1px) x { } @container (width > 1px)) { } c { }",
     u"@container nope(x) { } @container (a b c) { } @container foo(a { b }) { "
     u"} c { }"},
    {u"@container (width > 1px) and nope(x) { } @container (width > 1px) and "
     u"[x] { } @container a, { } @container ,a { } @container a,, b { } c { }",
     u"@container (width > 1px) and nope(x) { } c { }"},
    {u"@container initial { } @container and { } @container or { } @container "
     u"not { } @container auto { } @container default { } c { }",
     u"@container auto { } c { }"},
    {u"@container a (width > 1px); b { } @container; c { }", u"b { } c { }"},
    {u"@container (width > 1px) { float: left; a { } @container b { c { } } "
     u"@font-face { font-family: a } @layer d; }",
     u"@container (width > 1px) { @container b { c { } } @font-face { "
     u"font-family: a; } @layer d; }"},
    {u"a { @container (width > 1px) { float: left; b { } @scope (c) { d { } } "
     u"} @container none { clear: both } }",
     u"a { @container (width > 1px) { { float: left; } & b { } @scope (& c) { "
     u"d { } } } }"},
    {u"@container (width > 1px) and (height > 1px) or (width) { } @container "
     u"not (width) and (height) { } @container (not (width)) { } c { }",
     u"@container (not (width)) { } c { }"},
    {u"@container ( width  >=  10px ) { } @container (10px  =  width) { } "
     u"@container (width = 10px = height) { } @container (1px > width < 2px) { "
     u"} c { }",
     u"@container (width >= 10px) { } @container (10px = width) { } @container "
     u"(width = 10px = height) { } @container (1px > width < 2px) { } c { }"},
    {u"@container style(--x: {a}) { } @container style(--x: [;]) { } "
     u"@container style(--x: a;) { } @container style(--x: ;) { } c { }",
     u"@container style(--x: {a}) { } @container style(--x: [;]) { } "
     u"@container style(--x: a;) { } @container style(--x: ;) { } c { }"},
    {u"@scope { } @scope (a) { } @scope (a) to (b) { } @scope to (b) { } "
     u"@scope (> a) { } @scope a { } @scope (a) to (> b) { } @scope (&) { }",
     u"@scope { } @scope (a) { } @scope (a) to (b) { } @scope to (b) { } "
     u"@scope (a) to (> b) { } @scope (&) { }"},
    {u"@scope () { } @scope (a) to { } @scope (a) to () { } @scope (a, b:nope) "
     u"{ } @scope (a:nope) { } @scope ( a , b ) to ( c d ) { } @scope (:scope "
     u"> a) { } e { }",
     u"@scope (a, b) to (c d) { } @scope (:scope > a) { } e { }"},
    {u"@scope (a) { float: left; b { } :scope { } & c { } > d { } clear: both "
     u"}",
     u"@scope (a) { { float: left; } b { } :scope { } & c { } > d { } { clear: "
     u"both; } }"},
    {u"@scope (a) { @scope (b) { c { } float: left } @media print { float: "
     u"left; d { } } @font-face { font-family: a } @layer x; @import \"y\"; }",
     u"@scope (a) { @scope (b) { c { } { float: left; } } @media print { } "
     u"@font-face { font-family: a; } @layer x; }"},
    {u"a { @scope { float: left; b { } @font-face { font-family: a } } @scope "
     u"(& > c) to (& d) { e { } } }",
     u"a { @scope { { float: left; } b { } } @scope (& > c) to (& d) { e { } } "
     u"}"},
    {u"@scope (a::before) { } @scope (a) to (b::after) { } @scope (a) x (b) { "
     u"} @scope (a) TO (b) { } @scope(a) { } @scope (a)to(b) { } c { }",
     u"@scope (a) to (b) { } @scope (a) { } c { }"},
    {u"@scope (a); b { } @scope; c { } @scope (a) to (b) to (c) { } d { }",
     u"b { } c { } d { }"},
    {u"@scope (a) { & { } && { } & & { } :scope b { } + c { } }",
     u"@scope (a) { & { } && { } & & { } :scope b { } + c { } }"},
    {u"@function --a() { } @function --a(--b) { } @function --a(--b <length>: "
     u"1px, --c) returns <color> { } @function a() { } @function --a { } "
     u"@function --a(b) { } @function --a(--b, --b) { }",
     u"@function --a() { } @function --a(--b) { } @function --a(--b <length>: "
     u"1px, --c) returns <color> { } @function a() { } @function --a(--b, --b) "
     u"{ }"},
    {u"@function --a ( ) { } @function --a( --b , --c ) { } @function "
     u"--a(--b,) { } @function --a(, --b) { } @function --a() x { } @function "
     u"--a() returns { } @function --a() returns <nope> { } @function --a() "
     u"returns \"a\" { } c { }",
     u"@function --a(--b, --c) { } c { }"},
    {u"@function --a(--b: 1) { } @function --a(--b : a b) { } @function "
     u"--a(--b:) { } @function --a(--b: {a,b}) { } @function --a(--b: {a} c) { "
     u"} @function --a(--b: a, --c: d) { } @function --a(--b: !x) { } "
     u"@function --a(--b: a;) { } c { }",
     u"@function --a(--b: 1) { } @function --a(--b: a b) { } @function "
     u"--a(--b: ) { } @function --a(--b: {a,b}) { } @function --a(--b: {a} c) "
     u"{ } @function --a(--b: a, --c: d) { } c { }"},
    {u"@function --a(--b <length>) { } @function --a(--b <length>+) { } "
     u"@function --a(--b <length>#: 1px, 2px) { } @function --a(--b "
     u"type(<length> | a)) { } @function --a(--b type(*)) { } @function "
     u"--a(--b type(\"<length>\")) { } @function --a(--b a) { } @function "
     u"--a(--b *) { } @function --a(--b type()) { } @function --a(--b type(a)) "
     u"{ } c { }",
     u"@function --a(--b <length>) { } @function --a(--b <length>+) { } "
     u"@function --a(--b type(<length> | a)) { } @function --a(--b) { } "
     u"@function --a(--b a) { } @function --a(--b a) { } c { }"},
    {u"@function --a(--b <length>: red) { } @function --a(--b <length>: "
     u"var(--c)) { } @function --a(--b <length>: 1em) { } @function --a(--b "
     u"<color>: RED) { } @function --a(--b <length>: initial) { } @function "
     u"--a(--b: initial) { }",
     u"@function --a(--b <length>: var(--c)) { } @function --a(--b <length>: "
     u"1em) { } @function --a(--b <color>: RED) { } @function --a(--b: "
     u"initial) { }"},
    {u"@function --a() returns <length> { result: 1px } @function --a() "
     u"returns type(<length> | auto) { result: auto } @function --a() returns "
     u"type(*) { } @function --a() returns <length>+ { } @function --a() "
     u"returns type(<length>+) { } @function --a() returns * { }",
     u"@function --a() returns <length> { { result: 1px; } } @function --a() "
     u"returns type(<length> | auto) { { result: auto; } } @function --a() { } "
     u"@function --a() returns <length>+ { } @function --a() returns <length>+ "
     u"{ }"},
    {u"@function --a() { result: 1px; --b: 2; float: left; RESULT: 3; --c: } ",
     u"@function --a() { { --b: 2; result: 3; --c: ; } }"},
    {u"@function --a() { result: a!important; --b: c !important; result: ; } "
     u"@function --a() { result: {a} b; --b: {a} b; result: [;] } @function "
     u"--a() { result: inherit; --b: initial }",
     u"@function --a() { { result: ; } } @function --a() { { --b: {a} b; "
     u"result: [;]; } } @function --a() { { result: inherit; --b: initial; } "
     u"}"},
    {u"@function --a() { @media print { result: 1 } @supports (float: left) { "
     u"--b: c } @container (width > 1px) { result: 2 } @layer { result: 3 } "
     u"@starting-style { result: 4 } b { } result: 5; @media print { @media "
     u"screen { result: 6 } } }",
     u"@function --a() { @media print { { result: 1; } } @supports (float: "
     u"left) { { --b: c; } } @container (width > 1px) { { result: 2; } } "
     u"@media print { @media screen { { result: 6; } } } }"},
    {u"@function --a() { result: 1; @media print { } --b: 2; @nope { } result: "
     u"3; @scope { result: 4 } @function --d() { } result: 5 }",
     u"@function --a() { { result: 1; } @media print { } { --b: 2; result: 5; "
     u"} }"},
    {u"@function --A\\ b(--C\\,d) { result: x } @function --a() ; c { } "
     u"@function; d { } @function --a(--b; e { }",
     u"@function --A\\ b(--C\\,d) { { result: x; } } c { } d { }"},
    {u"@media print { @function --a() { result: 1 } } @layer x { @function "
     u"--a() { } } a { @function --a() { } float: left } @scope { @function "
     u"--b() { } }",
     u"@media print { @function --a() { { result: 1; } } } @layer x { "
     u"@function --a() { } } a { float: left; } @scope { @function --b() { } "
     u"}"},
    {u"@function foo() { } @function foo () { } @function -a() { } @function "
     u"--() { } @function \"a\"() { } @function --a[] { } c { }",
     u"@function foo() { } @function -a() { } @function --() { } c { }"},
    {u"@counter-style a { } @counter-style none { } @counter-style decimal { } "
     u"@counter-style disc { } @counter-style Circle { } @counter-style a b { "
     u"} @counter-style \"a\" { }",
     u"@counter-style a { }"},
    {u"@counter-style initial { } @counter-style default { } @counter-style -a "
     u"{ } @counter-style --a { } @counter-style square { } @counter-style "
     u"disclosure-open { } @counter-style Disclosure-Closed { } @counter-style "
     u"lower-roman { } @counter-style A\\ b { } @counter-style; b { } "
     u"@counter-style { } c { }",
     u"@counter-style -a { } @counter-style --a { } @counter-style lower-roman "
     u"{ } @counter-style A\\ b { } b { } c { }"},
    {u"@counter-style a { system: cyclic; symbols: a \"b\" c; suffix: \" \" }",
     u"@counter-style a { system: cyclic; symbols: a \"b\" c; suffix: \" \"; "
     u"}"},
    {u"@counter-style a { system: fixed } @counter-style a { system: fixed 3 } "
     u"@counter-style a { system: fixed -3 } @counter-style a { system: fixed "
     u"1.5 } @counter-style a { system: fixed x } @counter-style a { system: "
     u"extends decimal } @counter-style a { system: extends Decimal } "
     u"@counter-style a { system: extends } @counter-style a { system: extends "
     u"none } @counter-style a { system: extends b c }",
     u"@counter-style a { system: fixed 1; } @counter-style a { system: fixed "
     u"3; } @counter-style a { system: fixed -3; } @counter-style a { } "
     u"@counter-style a { } @counter-style a { system: extends decimal; } "
     u"@counter-style a { system: extends decimal; } @counter-style a { } "
     u"@counter-style a { } @counter-style a { }"},
    {u"@counter-style a { system: numeric; system: alphabetic } @counter-style "
     u"a { system: SYMBOLIC } @counter-style a { system: additive; "
     u"additive-symbols: 5 a, 1 \"b\" } @counter-style a { system: "
     u"-internal-hebrew } @counter-style a { system: cyclic numeric } "
     u"@counter-style a { system: initial } @counter-style a { system: "
     u"var(--a) }",
     u"@counter-style a { system: alphabetic; } @counter-style a { system: "
     u"symbolic; } @counter-style a { system: additive; additive-symbols: 5 a, "
     u"1 \"b\"; } @counter-style a { } @counter-style a { } @counter-style a { "
     u"} @counter-style a { }"},
    {u"@counter-style a { negative: \"-\" } @counter-style a { negative: \"(\" "
     u"\")\" } @counter-style a { negative: a b c } @counter-style a { "
     u"negative: - } @counter-style a { negative: url(a) } @counter-style a { "
     u"prefix: a } @counter-style a { prefix: a b } @counter-style a { suffix: "
     u"\"\" } @counter-style a { suffix: inherit }",
     u"@counter-style a { negative: \"-\"; } @counter-style a { negative: "
     u"\"(\" \")\"; } @counter-style a { } @counter-style a { } @counter-style "
     u"a { } @counter-style a { prefix: a; } @counter-style a { } "
     u"@counter-style a { suffix: \"\"; } @counter-style a { }"},
    {u"@counter-style a { range: auto } @counter-style a { range: 1 2 } "
     u"@counter-style a { range: infinite infinite } @counter-style a { range: "
     u"1 infinite, infinite -3 } @counter-style a { range: 2 1 } "
     u"@counter-style a { range: 1 1 } @counter-style a { range: 1 } "
     u"@counter-style a { range: 1 2, } @counter-style a { range: calc(1 + 1) "
     u"3 } @counter-style a { range: calc(5) 3 } @counter-style a { range: 1 "
     u"2, auto }",
     u"@counter-style a { range: auto; } @counter-style a { range: 1 2; } "
     u"@counter-style a { range: infinite infinite; } @counter-style a { "
     u"range: 1 infinite, infinite -3; } @counter-style a { } @counter-style a "
     u"{ range: 1 1; } @counter-style a { } @counter-style a { } "
     u"@counter-style a { range: calc(2) 3; } @counter-style a { } "
     u"@counter-style a { }"},
    {u"@counter-style a { range: 1.0 2 } @counter-style a { range: 99999999999 "
     u"infinite } @counter-style a { range: 99999999999 99999999998 } "
     u"@counter-style a { range: calc(1.5) calc(1.6) } @counter-style a { "
     u"range: calc(1.6) calc(1.5) } @counter-style a { range: calc(2.4) "
     u"calc(1.6) } @counter-style a { range: calc(2.6) calc(2.4) }",
     u"@counter-style a { } @counter-style a { range: 2147483647 infinite; } "
     u"@counter-style a { range: 2147483647 2147483647; } @counter-style a { "
     u"range: calc(1.5) calc(1.6); } @counter-style a { range: calc(1.6) "
     u"calc(1.5); } @counter-style a { range: calc(2.4) calc(1.6); } "
     u"@counter-style a { }"},
    {u"@counter-style a { pad: 3 \"0\" } @counter-style a { pad: \"0\" 3 } "
     u"@counter-style a { pad: 3 } @counter-style a { pad: \"0\" } "
     u"@counter-style a { pad: -1 a } @counter-style a { pad: 1 2 } "
     u"@counter-style a { pad: a 1 b } @counter-style a { pad: calc(-1) a }",
     u"@counter-style a { pad: 3 \"0\"; } @counter-style a { pad: 3 \"0\"; } "
     u"@counter-style a { } @counter-style a { } @counter-style a { } "
     u"@counter-style a { } @counter-style a { } @counter-style a { pad: "
     u"calc(-1) a; }"},
    {u"@counter-style a { fallback: b } @counter-style a { fallback: none } "
     u"@counter-style a { fallback: DECIMAL } @counter-style a { fallback: "
     u"\"a\" } @counter-style a { fallback: a b } @counter-style a { speak-as: "
     u"auto } @counter-style a { speak-as: spell-out } @counter-style a { "
     u"speak-as: WORDS } @counter-style a { speak-as: b } @counter-style a { "
     u"speak-as: none }",
     u"@counter-style a { fallback: b; } @counter-style a { } @counter-style a "
     u"{ fallback: decimal; } @counter-style a { } @counter-style a { } "
     u"@counter-style a { speak-as: auto; } @counter-style a { speak-as: "
     u"spell-out; } @counter-style a { speak-as: words; } @counter-style a { "
     u"speak-as: b; } @counter-style a { }"},
    {u"@counter-style a { symbols: a } @counter-style a { symbols: } "
     u"@counter-style a { symbols: a, b } @counter-style a { symbols: a 1 } "
     u"@counter-style a { symbols: \"a\"b\"c\" } @counter-style a { symbols: "
     u"\\31 b } @counter-style a { symbols: url(a) } @counter-style a { "
     u"symbols: default } @counter-style a { symbols: a inherit }",
     u"@counter-style a { symbols: a; } @counter-style a { } @counter-style a "
     u"{ } @counter-style a { } @counter-style a { symbols: \"a\" b \"c\"; } "
     u"@counter-style a { symbols: \\31 b; } @counter-style a { } "
     u"@counter-style a { } @counter-style a { }"},
    {u"@counter-style a { additive-symbols: 3 a, 2 b, 1 c } @counter-style a { "
     u"additive-symbols: a 3 , \"b\" 2 } @counter-style a { additive-symbols: "
     u"1 a, 2 b } @counter-style a { additive-symbols: 1 a, 1 b } "
     u"@counter-style a { additive-symbols: -1 a } @counter-style a { "
     u"additive-symbols: 3 a 2 b } @counter-style a { additive-symbols: 3 a, } "
     u"@counter-style a { additive-symbols: 0 a } @counter-style a { "
     u"additive-symbols: calc(1.6) a, calc(1.5) b } @counter-style a { "
     u"additive-symbols: calc(2.4) a, calc(1.6) b }",
     u"@counter-style a { additive-symbols: 3 a, 2 b, 1 c; } @counter-style a "
     u"{ additive-symbols: 3 a, 2 \"b\"; } @counter-style a { } @counter-style "
     u"a { } @counter-style a { } @counter-style a { } @counter-style a { } "
     u"@counter-style a { additive-symbols: 0 a; } @counter-style a { } "
     u"@counter-style a { }"},
    {u"@counter-style a { float: left; nope: x; --y: z; symbols: a !important; "
     u"suffix: b; b { } @media print { } prefix: c }",
     u"@counter-style a { suffix: b; }"},
    {u"@counter-style a { speak-as: auto; fallback: b; range: auto; pad: 1 a; "
     u"suffix: s; prefix: p; negative: n; additive-symbols: 1 a; symbols: s; "
     u"system: cyclic }",
     u"@counter-style a { system: cyclic; symbols: s; additive-symbols: 1 a; "
     u"negative: n; prefix: p; suffix: s; pad: 1 a; range: auto; fallback: b; "
     u"speak-as: auto; }"},
    {u"@media print { @counter-style a { symbols: b } } a { @counter-style b { "
     u"symbols: c } float: left } @scope { @counter-style a { } }",
     u"@media print { @counter-style a { symbols: b; } } a { float: left; } "
     u"@scope { @counter-style a { } }"},
    {u"@font-feature-values a { } @font-feature-values a, b c { } "
     u"@font-feature-values serif { } @font-feature-values \"a\" { } "
     u"@font-feature-values { }",
     u"@font-feature-values a { } @font-feature-values a, \"b c\" { } "
     u"@font-feature-values a { }"},
    {u"@font-feature-values a, serif { } @font-feature-values \"serif\" { } "
     u"@font-feature-values a, { } @font-feature-values a \"b\" { } "
     u"@font-feature-values A B, 'c d' { } @font-feature-values inherit { } "
     u"@font-feature-values default { } @font-feature-values a 1 { } "
     u"@font-feature-values a; b { } @font-feature-values system-ui { } c { }",
     u"@font-feature-values \"serif\" { } @font-feature-values \"A B\", \"c "
     u"d\" { } b { } c { }"},
    {u"@font-feature-values a { @styleset { x: 1 } } @font-feature-values a { "
     u"@styleset { x: 1 2 3; y: 4 } @swash { z: 5 } @annotation { w: 6 } "
     u"@ornaments { v: 7 } @stylistic { u: 8 } @character-variant { t: 9 10 } "
     u"}",
     u"@font-feature-values a { @styleset { x: 1; } } @font-feature-values a { "
     u"@annotation { w: 6; } @ornaments { v: 7; } @stylistic { u: 8; } @swash "
     u"{ z: 5; } @character-variant { t: 9 10; } @styleset { x: 1 2 3; y: 4; } "
     u"}"},
    {u"@font-feature-values a { @swash { x: 1 2 } } @font-feature-values a { "
     u"@character-variant { x: 1 2 3 } } @font-feature-values a { @annotation "
     u"{ x: } } @font-feature-values a { @stylistic { x } } "
     u"@font-feature-values a { @ornaments { x: a } } @font-feature-values a { "
     u"@ornaments { x: 1 a } }",
     u"@font-feature-values a { } @font-feature-values a { } "
     u"@font-feature-values a { } @font-feature-values a { } "
     u"@font-feature-values a { } @font-feature-values a { }"},
    {u"@font-feature-values a { @styleset { x: -1 } } @font-feature-values a { "
     u"@styleset { x: 1.5 } } @font-feature-values a { @styleset { x: "
     u"calc(1.5) } } @font-feature-values a { @styleset { x: calc(1 + 1) 3 } } "
     u"@font-feature-values a { @styleset { x: 0 } } @font-feature-values a { "
     u"@styleset { x: 99999999999 } }",
     u"@font-feature-values a { } @font-feature-values a { } "
     u"@font-feature-values a { @styleset { x: 2; } } @font-feature-values a { "
     u"@styleset { x: 2 3; } } @font-feature-values a { @styleset { x: 0; } } "
     u"@font-feature-values a { @styleset { x: 2147483647; } }"},
    {u"@font-feature-values a { @styleset { x: 1;; y: 2 } } "
     u"@font-feature-values a { @styleset { x: 1;;; y: 2 } } "
     u"@font-feature-values a { @styleset { ; x: 1 } } @font-feature-values a "
     u"{ @styleset { x: 1 y: 2; z: 3 } } @font-feature-values a { @styleset { "
     u"x: 1, 2; z: 3 } }",
     u"@font-feature-values a { @styleset { x: 1; y: 2; } } "
     u"@font-feature-values a { } @font-feature-values a { } "
     u"@font-feature-values a { } @font-feature-values a { }"},
    {u"@font-feature-values a { @styleset; @swash { x: 1 } @ornaments { y: 2 } "
     u"} @font-feature-values a { @styleset x { y: 1 } @swash { z: 1 } } "
     u"@font-feature-values a { @nope { x: 1 } @swash { y: 1 } } "
     u"@font-feature-values a { font-display: swap; @swash { x: 1 } } "
     u"@font-feature-values a { b { } @swash { x: 1 } }",
     u"@font-feature-values a { @ornaments { y: 2; } } @font-feature-values a "
     u"{ @swash { z: 1; } } @font-feature-values a { @swash { y: 1; } } "
     u"@font-feature-values a { } @font-feature-values a { @swash { x: 1; } }"},
    {u"@font-feature-values a { @swash { x: 1 } @swash { x: 2 } } "
     u"@font-feature-values a { @swash { x: 1; x: 2 } } @font-feature-values a "
     u"{ @SWASH { X: 1 } } @font-feature-values a { @swash { \"x\": 1; y: 2 } "
     u"} @font-feature-values a { @swash { x\\ y: 1 } } @font-feature-values a "
     u"{ @swash { initial: 1 } }",
     u"@font-feature-values a { @swash { x: 2; } } @font-feature-values a { "
     u"@swash { x: 2; } } @font-feature-values a { @swash { X: 1; } } "
     u"@font-feature-values a { } @font-feature-values a { @swash { x\\ y: 1; "
     u"} } @font-feature-values a { @swash { initial: 1; } }"},
    {u"@font-feature-values a { @swash { x: 1 !important; y: 2 } } "
     u"@font-feature-values a { @swash { @media print { } y: 2 } } "
     u"@font-feature-values a { @swash { x : 1 } } @font-feature-values a { "
     u"@swash { x: 1 } ; @ornaments { y: 1 } } @font-feature-values a { @swash "
     u"{ x: {1}; y: 2 } }",
     u"@font-feature-values a { } @font-feature-values a { } "
     u"@font-feature-values a { @swash { x: 1; } } @font-feature-values a { "
     u"@swash { x: 1; } } @font-feature-values a { }"},
    {u"@media print { @font-feature-values a { @swash { x: 1 } } } a { "
     u"@font-feature-values b { } float: left } @scope { @font-feature-values "
     u"a { } } @swash { x: 1 } b { }",
     u"@media print { @font-feature-values a { @swash { x: 1; } } } a { float: "
     u"left; } @scope { @font-feature-values a { } } b { }"},
    {u"@font-palette-values --a { } @font-palette-values a { } "
     u"@font-palette-values -- { } @font-palette-values --a b { }",
     u"@font-palette-values --a { } @font-palette-values -- { }"},
    {u"@font-palette-values --a { font-family: a b, \"c\" } "
     u"@font-palette-values --a { font-family: serif } @font-palette-values "
     u"--a { font-family: a, serif } @font-palette-values --a { font-family: "
     u"\"serif\" } @font-palette-values --a { font-family: a, } "
     u"@font-palette-values --a { font-family: inherit } @font-palette-values "
     u"--a { font-family: a 1 }",
     u"@font-palette-values --a { font-family: \"a b\", c; } "
     u"@font-palette-values --a { } @font-palette-values --a { } "
     u"@font-palette-values --a { font-family: \"serif\"; } "
     u"@font-palette-values --a { } @font-palette-values --a { } "
     u"@font-palette-values --a { }"},
    {u"@font-palette-values --a { base-palette: light } @font-palette-values "
     u"--a { base-palette: DARK } @font-palette-values --a { base-palette: 3 } "
     u"@font-palette-values --a { base-palette: -3 } @font-palette-values --a "
     u"{ base-palette: 1.5 } @font-palette-values --a { base-palette: calc(1 + "
     u"1) } @font-palette-values --a { base-palette: calc(-1) } "
     u"@font-palette-values --a { base-palette: normal } @font-palette-values "
     u"--a { base-palette: 1 2 }",
     u"@font-palette-values --a { base-palette: light; } @font-palette-values "
     u"--a { base-palette: dark; } @font-palette-values --a { base-palette: 3; "
     u"} @font-palette-values --a { } @font-palette-values --a { } "
     u"@font-palette-values --a { base-palette: calc(2); } "
     u"@font-palette-values --a { base-palette: calc(-1); } "
     u"@font-palette-values --a { } @font-palette-values --a { }"},
    {u"@font-palette-values --a { override-colors: 0 red } "
     u"@font-palette-values --a { override-colors: 0 red, 1 #00f, 2 rgb(1 2 3 "
     u"/ 0.5) } @font-palette-values --a { override-colors: red } "
     u"@font-palette-values --a { override-colors: 0 } @font-palette-values "
     u"--a { override-colors: 0 red, } @font-palette-values --a { "
     u"override-colors: 0 red 1 blue } @font-palette-values --a { "
     u"override-colors: -1 red } @font-palette-values --a { override-colors: 1 "
     u"red, 1 blue }",
     u"@font-palette-values --a { override-colors: 0 red; } "
     u"@font-palette-values --a { override-colors: 0 red, 1 rgb(0, 0, 255), 2 "
     u"rgba(1, 2, 3, 0.5); } @font-palette-values --a { } @font-palette-values "
     u"--a { } @font-palette-values --a { } @font-palette-values --a { } "
     u"@font-palette-values --a { } @font-palette-values --a { "
     u"override-colors: 1 red, 1 blue; }"},
    {u"@font-palette-values --a { override-colors: 0 currentcolor } "
     u"@font-palette-values --a { override-colors: 0 canvas } "
     u"@font-palette-values --a { override-colors: 0 activeborder } "
     u"@font-palette-values --a { override-colors: 0 transparent } "
     u"@font-palette-values --a { override-colors: 0 light-dark(red, blue) } "
     u"@font-palette-values --a { override-colors: 0 -webkit-link } "
     u"@font-palette-values --a { override-colors: 0 accentcolor }",
     u"@font-palette-values --a { } @font-palette-values --a { } "
     u"@font-palette-values --a { } @font-palette-values --a { "
     u"override-colors: 0 transparent; } @font-palette-values --a { } "
     u"@font-palette-values --a { override-colors: 0 -webkit-link; } "
     u"@font-palette-values --a { }"},
    {u"@font-palette-values --a { override-colors: 0 color-mix(in srgb, red, "
     u"blue) } @font-palette-values --a { override-colors: 0 color-mix(in "
     u"srgb, red, currentcolor) } @font-palette-values --a { override-colors: "
     u"0 color-mix(in srgb, canvas, red) } @font-palette-values --a { "
     u"override-colors: 0 rgb(from red r g b) } @font-palette-values --a { "
     u"override-colors: 0 rgb(from currentcolor r g b) } @font-palette-values "
     u"--a { override-colors: 0 color(display-p3 1 0 0) } @font-palette-values "
     u"--a { override-colors: 0 contrast-color(red) } @font-palette-values --a "
     u"{ override-colors: 0 contrast-color(canvas) }",
     u"@font-palette-values --a { override-colors: 0 color-mix(in srgb, red, "
     u"blue); } @font-palette-values --a { } @font-palette-values --a { } "
     u"@font-palette-values --a { override-colors: 0 rgb(from red r g b); } "
     u"@font-palette-values --a { } @font-palette-values --a { "
     u"override-colors: 0 color(display-p3 1 0 0); } @font-palette-values --a "
     u"{ override-colors: 0 contrast-color(red); } @font-palette-values --a { "
     u"}"},
    {u"@font-palette-values --a { override-colors: 0 rgb(calc(1 * sign(1em)) 0 "
     u"0) } @font-palette-values --a { override-colors: 0 rgb(1 2 3 / calc(0.1 "
     u"* sign(1em - 1px))) } @font-palette-values --a { override-colors: 0 "
     u"rgb(calc(1 + 1) 0 0) } @font-palette-values --a { override-colors: "
     u"calc(1 + 1) red } @font-palette-values --a { override-colors: 0 "
     u"hsl(calc(1deg * sign(1vw)) 50% 50%) } @font-palette-values --a { "
     u"override-colors: 0 var(--x) }",
     u"@font-palette-values --a { override-colors: 0 rgb(sign(1em) 0 0); } "
     u"@font-palette-values --a { override-colors: 0 rgb(1 2 3 / calc(0.1 * "
     u"sign(1em - 1px))); } @font-palette-values --a { override-colors: 0 "
     u"rgb(2, 0, 0); } @font-palette-values --a { override-colors: calc(2) "
     u"red; } @font-palette-values --a { override-colors: 0 hsl(calc(1deg * "
     u"sign(1vw)) 50 50); } @font-palette-values --a { }"},
    {u"@font-palette-values --a { override-colors: 0 red; base-palette: 1; "
     u"font-family: b; float: left; --x: y; base-palette: light !important } "
     u"@media print { @font-palette-values --a { base-palette: 1 } } a { "
     u"@font-palette-values --b { } float: left }",
     u"@font-palette-values --a { font-family: b; base-palette: 1; "
     u"override-colors: 0 red; } @media print { @font-palette-values --a { "
     u"base-palette: 1; } } a { float: left; }"},
    {u"@position-try --a { } @position-try a { } @position-try --a b { }",
     u"@position-try --a { }"},
    {u"@position-try --a { margin-left: 1px; width: 2px; float: left; --x: y; "
     u"inset: 3px } @position-try --a { height: 1px !important; min-width: 2px "
     u"} @position-try --a { b { } @media print { } top: 1px } @position-try "
     u"-- { } @position-try -internal-a { } @position-try; c { }",
     u"@position-try --a { margin-left: 1px; width: 2px; top: 3px; right: 3px; "
     u"bottom: 3px; left: 3px; } @position-try --a { min-width: 2px; } "
     u"@position-try --a { } @position-try -- { } c { }"},
    {u"@position-try --a { margin: 1px 2px; left: nope; right: inherit; "
     u"bottom: var(--a) } @media print { @position-try --A\\ b { top: 1px } } "
     u"a { @position-try --b { } float: left } @scope { @position-try --c { } "
     u"}",
     u"@position-try --a { margin-top: 1px; margin-right: 2px; margin-bottom: "
     u"1px; margin-left: 2px; right: inherit; bottom: var(--a); } @media print "
     u"{ @position-try --A\\ b { top: 1px; } } a { float: left; } @scope { "
     u"@position-try --c { } }"},
    {u"@view-transition { } @view-transition a { } @view-transition { "
     u"navigation: auto } @view-transition { navigation: NONE } "
     u"@view-transition { navigation: nope } @view-transition { navigation: "
     u"auto none } @view-transition { navigation: inherit }",
     u"@view-transition { } @view-transition { navigation: auto; } "
     u"@view-transition { navigation: none; } @view-transition { } "
     u"@view-transition { } @view-transition { }"},
    {u"@view-transition { types: a b } @view-transition { types: none } "
     u"@view-transition { types: none a } @view-transition { types: a none } "
     u"@view-transition { types: -ua-x } @view-transition { types: a -UA-x } "
     u"@view-transition { types: } @view-transition { types: a, b } "
     u"@view-transition { types: a a } @view-transition { types: initial } "
     u"@view-transition { types: a default } @view-transition { types: \"a\" } "
     u"@view-transition { types: auto }",
     u"@view-transition { types: a b; } @view-transition { types: none; } "
     u"@view-transition { } @view-transition { } @view-transition { } "
     u"@view-transition { types: a -UA-x; } @view-transition { } "
     u"@view-transition { } @view-transition { types: a a; } @view-transition "
     u"{ } @view-transition { } @view-transition { } @view-transition { types: "
     u"auto; }"},
    {u"@view-transition { types: a; navigation: auto; float: left; --x: y } "
     u"@view-transition { navigation: auto !important } @view-transition { b { "
     u"} types: c } @media print { @view-transition { navigation: auto } } a { "
     u"@view-transition { navigation: auto } float: left } @scope { "
     u"@view-transition { } } @view-transition; b { }",
     u"@view-transition { navigation: auto; types: a; } @view-transition { } "
     u"@view-transition { } @media print { @view-transition { navigation: "
     u"auto; } } a { @view-transition { navigation: auto; } { float: left; } } "
     u"@scope { @view-transition { } } b { }"},
    {u"a { width: if(style(--x): 1px; else: 2px); height: if(media(print): "
     u"1px); margin-left: if(supports(float: left): 1px; else: 3px) }",
     u"a { width: if(style(--x): 1px; else: 2px); height: if(media(print): "
     u"1px); margin-left: if(supports(float: left): 1px; else: 3px); }"},
    {u"a { --x: if(style(--a: b): c); --y: if(else: d); --z: if(); --w: if(a: "
     u"b) } b { width: if(style(--x) and media(print): 1px); height: if(not "
     u"style(--x): 1px;); top: if(style(--x): 1px;;); left: if(style(--x) 1px) "
     u"}",
     u"a { --x: if(style(--a: b): c); --y: if(else: d); } b { width: "
     u"if(style(--x) and media(print): 1px); height: if(not style(--x): 1px;); "
     u"}"},
    // inherit() is off, and the block where it stands is still open when the
    // next declaration is looked for.
    {u"a { width: if(else: [inherit(--x)]; color: red); height: 1px }",
     u"a { color: red; }"},
    {u"a { width: if(else: inherit(--x); color: red); height: 1px }",
     u"a { height: 1px; }"},
    {u"a { width: if(style(--x): var(--y); style(--z: w): 3px; else:); height: "
     u"calc(1px + if(style(--a): 1px; else: 2px)); top: if(style(--a > 1px): "
     u"1px); left: if(nope(x): 1px; else: 2px); right: if((style(--a) or "
     u"style(--b)) and media(width > 1px): 1px) }",
     u"a { width: if(style(--x): var(--y); style(--z: w): 3px; else:); height: "
     u"calc(1px + if(style(--a): 1px; else: 2px)); top: if(style(--a > 1px): "
     u"1px); left: if(nope(x): 1px; else: 2px); right: if((style(--a) or "
     u"style(--b)) and media(width > 1px): 1px); }"},
    {u"@view-transition { } @view-transition a { }", u"@view-transition { }"},
    {u"a { @supports (float: left) { float: left } @container (width > 1px) { "
     u"float: left } @scope (b) { float: left } clear: both }",
     u"a { @supports (float: left) { { float: left; } } @container (width > "
     u"1px) { { float: left; } } @scope (& b) { { float: left; } } { clear: "
     u"both; } }"},
};

TEST(StyleSheetRulesTest, RulesOfChrome) {
  for (const SheetTestCase& test : kCases) {
    SCOPED_TRACE(std::u16string_view(test.sheet));
    EXPECT_EQ(
        std::u16string_view(test.rules),
        StyleSheetText(*ParseStyleSheet(test.sheet, MakeTestParserContext())));
  }
}

// What only Chrome's own style sheets may hold.
TEST(StyleSheetRulesTest, RulesOfUserAgentSheets) {
  constexpr const char16_t* kRules[] = {
      u"@counter-style hebrew { system: -internal-hebrew; }",
      u"@counter-style decimal { system: numeric; }",
      u"@position-try -internal-a { top: 1px; }",
  };
  for (const char16_t* rule : kRules) {
    SCOPED_TRACE(rule);
    EXPECT_EQ(rule,
              StyleSheetText(*ParseStyleSheet(
                  rule, MakeTestParserContext(CssParserMode::kUaSheetMode))));
    EXPECT_NE(rule,
              StyleSheetText(*ParseStyleSheet(rule, MakeTestParserContext())));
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

// CSSStyleSheet::SetText() with CSSImportRules::kIgnoreWithWarning.
TEST(StyleSheetRulesTest, RefusedImports) {
  struct TestCase {
    const char16_t* sheet;
    const char16_t* rules;
    bool had_refused_import;
  };
  static constexpr TestCase kRefusedImportCases[] = {
      {u"a { }", u"a { }", false},
      {u"@import 'a.css'; b { }", u"b { }", true},
      {u"@import 'a.css'; @import 'b.css';", u"", true},
      {u"@layer a; @import 'a.css'; @layer b; c { }",
       u"@layer a; @layer b; c { }", true},
      {u"@import 'a.css'; @namespace a url(b); a|c { }",
       u"@namespace a url(\"b\"); a|c { }", true},
      // Where no @import may stand, it is an error, which drops it anyway.
      {u"a { } @import 'a.css';", u"a { }", false},
  };
  for (const TestCase& test : kRefusedImportCases) {
    SCOPED_TRACE(std::u16string_view(test.sheet));
    const std::unique_ptr<StyleSheetRules> rules =
        ParseConstructedStyleSheet(test.sheet, MakeTestParserContext());
    EXPECT_EQ(std::u16string_view(test.rules), StyleSheetText(*rules));
    EXPECT_EQ(test.had_refused_import, rules->had_refused_import);
    EXPECT_TRUE(rules->import_rules.empty());
  }
}

// StyleSheetContents::ClearRules(), which leaves the namespaces.
TEST(StyleSheetRulesTest, NamespacesOfReplacedRules) {
  std::unique_ptr<StyleSheetRules> rules = ParseConstructedStyleSheet(
      u"@namespace p url(a); @namespace url(b); p|a { }",
      MakeTestParserContext());
  const auto replace = [&rules](std::u16string_view text) {
    rules = ParseConstructedStyleSheet(text, MakeTestParserContext(),
                                       std::move(rules->namespaces));
    return StyleSheetText(*rules);
  };
  EXPECT_EQ(u"p|a { } *|c { }", replace(u"p|a { } q|b { } *|c { }"));
  EXPECT_EQ(u"@namespace q url(\"c\"); q|b { }",
            replace(u"@namespace q url(c); q|b { }"));
  EXPECT_EQ(u"p|a { } q|b { }", replace(u"p|a { } q|b { }"));
}

// The parser recurses once for each rule in a rule. Chrome 157 for macOS loads
// a sheet with 5,000 of them, and loses its renderer at 10,000, where its stack
// of 8 MiB is full. So does the Page program, past 10,000. This test program
// has 1 MiB on Windows, and a sanitizer's frames are larger, so 100 stand here
// for what every build takes.
constexpr int kDepth = 100;

// Expects `open` and `close` around `middle`, kDepth times and in what is
// between `start` and `end`, to be one rule, whose text has `middle_text` in
// the middle instead if it is given.
void ExpectNested(std::u16string_view start,
                  std::u16string_view open,
                  std::u16string_view middle,
                  std::u16string_view close,
                  std::u16string_view end,
                  std::u16string_view middle_text = {}) {
  std::u16string head(start);
  std::u16string tail;
  for (int i = 0; i < kDepth; ++i) {
    head += open;
    tail += close;
  }
  tail += end;
  EXPECT_EQ(
      base::StrCat({head, middle_text.empty() ? middle : middle_text, tail}),
      StyleSheetText(*ParseStyleSheet(base::StrCat({head, middle, tail}),
                                      MakeTestParserContext())));
}

TEST(StyleSheetRulesTest, DeeplyNestedRules) {
  ExpectNested(u"a { ", u"& b { ", u"float: left; ", u"} ", u"}");
  ExpectNested(u"@scope { ", u"@scope { ", u"a { } ", u"} ", u"}");
  ExpectNested(u"@function --a() { ", u"@media print { ", u"result: 1; ", u"} ",
               u"}", u"{ result: 1; } ");
}

TEST(StyleSheetRulesTest, DeeplyNestedConditions) {
  ExpectNested(u"@container ", u"(not ", u"(width)", u")", u" { }");
  ExpectNested(u"@container style(", u"(not ", u"(--a)", u")", u") { }");
  ExpectNested(u"a { --b: ", u"if(style(--a): ", u"1px", u")", u"; }");
  ExpectNested(u"a { --b: ", u"if(style(--a: ", u"1px", u"): c)", u"; }");
}

}  // namespace

}  // namespace mitto
