// The values of the CSS Typed OM that a page makes itself, which tests/test_page_typed_om_values.py runs in the Page
// program and compares with what Chrome 157 gave for the same script, in tests/data/typed_om_value_cases.json. Its
// value is the record as JSON: what each case gave, by name.

(() => {
  const cases = {};
  const describe = (value) => {
    if (value === undefined) {
      return "<undefined>";
    }
    if (typeof value === "symbol" || typeof value === "function") {
      return `<${typeof value}>`;
    }
    if (typeof value === "number" && !Number.isFinite(value) || Object.is(value, -0)) {
      return `<number ${Object.is(value, -0) ? "-0" : value}>`;
    }
    if (value === null || typeof value !== "object") {
      return value;
    }
    if (Array.isArray(value)) {
      return value.map(describe);
    }
    if (Object.getPrototypeOf(value) === Object.prototype) {
      return Object.fromEntries(Object.entries(value).map(([name, member]) => [name, describe(member)]));
    }
    const name = Object.prototype.toString.call(value).slice(8, -1);
    return name === "CSSNumericArray" ? `${name}(${value.length})` : `${name} ${value}`;
  };
  const attempt = (f) => {
    try {
      return f();
    } catch (e) {
      return `threw ${e.name}: ${e.message}`;
    }
  };
  const run = (name, f) => {
    cases[name] = describe(attempt(f));
  };
  // What each of the functions gives.
  const each = (...functions) => functions.map((f) => describe(attempt(f)));

  const { px, em, percent, number, deg, s, Hz, dppx, fr } = CSS;
  const sum = (...values) => new CSSMathSum(...values);
  const product = (...values) => new CSSMathProduct(...values);
  const min = (...values) => new CSSMathMin(...values);
  const max = (...values) => new CSSMathMax(...values);
  const clamp = (...values) => new CSSMathClamp(...values);
  const negate = (value) => new CSSMathNegate(value);
  const invert = (value) => new CSSMathInvert(value);
  const unparsed = (...members) => new CSSUnparsedValue(members);
  const variable = (...values) => new CSSVariableReferenceValue(...values);

  const INTERFACES = [
    CSSStyleValue, CSSKeywordValue, CSSNumericValue, CSSNumericArray, CSSUnitValue, CSSMathValue, CSSMathSum,
    CSSMathProduct, CSSMathNegate, CSSMathInvert, CSSMathMin, CSSMathMax, CSSMathClamp, CSSUnparsedValue,
    CSSVariableReferenceValue, CSSPositionValue, CSSTransformValue, CSSTransformComponent, CSSTranslate, CSSRotate,
    CSSScale, CSSSkew, CSSSkewX, CSSSkewY, CSSPerspective, CSSMatrixComponent,
  ];
  run("the interfaces", () => INTERFACES.map((type) => [
    type.name, type.length, Object.getPrototypeOf(type).name ?? "", Object.getOwnPropertyNames(type.prototype).sort(),
    attempt(() => type()), attempt(() => new type()),
  ]));

  // Units.
  const FACTORIES = Object.getOwnPropertyNames(CSS).filter((name) => {
    const value = attempt(() => CSS[name](1));
    return value instanceof CSSUnitValue;
  }).sort();
  run("the factories", () => FACTORIES.map((name) => {
    const value = CSS[name](2.5);
    return [name, CSS[name].length, value.value, value.unit, value.toString(), value.type()];
  }));
  run("arguments of a factory", () => each(
    () => px(), () => px("1"), () => px("a"), () => px(null), () => px(NaN), () => px(Infinity), () => px(-0),
    () => px(1, 2), () => px({ valueOf: () => 4 }), () => px(1e21), () => px(1 / 3), () => px(1e-7).toString(),
    () => percent(123456789).toString(), () => number(1.0000001).toString(), () => px(-0).toString(),
    () => px(-0).value,
  ));
  run("new CSSUnitValue()", () => each(
    ...["px", "PX", "pX", "percent", "PERCENT", "%", "number", "Number", "", "hz", "Hz", "khz", "q", "Q", "x", "X", "fr",
      "foo", "px ", "cqw", "dvmax", "integer", "deg", "rex", "1", "unknown"].map((unit) => () => {
      const value = new CSSUnitValue(1, unit);
      return [value.unit, value.toString(), value.type()];
    }),
    () => new CSSUnitValue(1), () => new CSSUnitValue("a", "px"), () => new CSSUnitValue("3", "px"),
  ));
  run("a unit value changes", () => {
    const value = px(1);
    const values = [value.value];
    value.value = 2.5;
    values.push(value.toString());
    value.unit = "em";
    values.push(value.unit, attempt(() => { value.value = "a"; }), value.value);
    value.value = "7";
    values.push(value.toString());
    return values;
  });
  run("numbers as text", () => {
    const texts = (value) => [value.toString(), sum(value).toString(), new CSSScale(value.to("number"), 1).toString()];
    return [0, -0, 1, -1, 0.1, 1.5, 1e6, 1e7, 1234567, 123456.7, 1e20, 1e21, 1e-5, 1e-6, 1e-7, 0.30000000000000004, 3.4e38, 1e300,
    ].map((value) => [px(value).toString(), percent(value).toString(), ...texts(number(value))]).concat([
      texts(number(1e300).mul(1e300)), texts(number(-1e300).mul(1e300)), texts(number(1e300).mul(1e300, 0)),
      [px(1e300).mul(1e300).toString(), px(1e300).mul(1e300, 0).toString(), percent(1e300).mul(-1e300).toString()],
    ]);
  });

  // Calculations.
  run("sums", () => each(
    () => sum(px(1)), () => sum(1), () => sum(px(1), em(2)), () => sum(px(1), percent(2)), () => sum(1, 2, 3),
    () => sum(px(1), 1), () => sum(px(1), s(1)), () => sum(), () => sum("1"), () => sum({}), () => sum(null),
    () => sum(sum(px(1), px(2)), px(3)), () => sum(negate(px(1)), px(2)), () => sum(px(1), negate(px(2))),
    () => sum(px(1), negate(sum(px(2), em(1)))), () => sum(px(1), product(2, px(3))), () => sum(fr(1), fr(2)),
    () => sum(percent(1), px(1), em(1)).type(), () => sum(percent(1), percent(2)).type(), () => sum(1, percent(1)),
    () => sum(percent(1), deg(1)).type(), () => sum(sum(percent(1), px(1)), s(1)),
    () => sum(sum(percent(1), px(1)), sum(percent(1), deg(1))),
  ));
  run("products", () => each(
    () => product(px(1)), () => product(2, px(1)), () => product(px(1), px(2)), () => product(px(1), invert(px(2))),
    () => product(px(1), invert(2)), () => product(), () => product(px(1), s(1)).type(),
    () => product(px(1), invert(s(2))).type(), () => product(px(1), invert(px(1))).type(),
    () => product(sum(percent(1), px(1)), s(1)).type(), () => product(sum(px(1), em(1)), 2),
    () => product(sum(percent(1), px(1)), sum(percent(1), deg(1))), () => product(percent(1), percent(1)).type(),
    () => product(percent(1), sum(px(1), percent(1))).type(), () => product(invert(px(2)), px(1)),
  ));
  run("negations and inversions", () => each(
    () => negate(px(1)), () => negate(1), () => negate(negate(px(1))), () => negate(sum(px(1), em(2))), () => negate(),
    () => negate("1"), () => negate(px(1)).type(), () => negate(px(1)).value, () => invert(px(1)), () => invert(2),
    () => invert(0), () => invert(invert(px(1))), () => invert(px(1)).type(), () => invert(sum(px(1), percent(2))).type(),
    () => invert(product(px(1), s(1))).type(), () => invert(), () => invert(px(2)).value,
  ));
  run("min(), max() and clamp()", () => each(
    () => min(px(1)), () => min(px(1), em(2), percent(3)), () => min(px(1), s(1)), () => min(), () => min(1, 2),
    () => min(sum(px(1), em(1)), negate(px(1))), () => max(px(1), px(2)), () => max(), () => max(px(1), deg(1)),
    () => max(min(px(1), px(2)), px(3)), () => clamp(px(1), em(2), percent(3)), () => clamp(1, 2, 3),
    () => clamp(px(1), px(2)), () => clamp(px(1), 2, px(3)), () => clamp(px(1), px(2), s(3)),
    () => clamp(sum(px(1), px(2)), product(2, px(1)), negate(px(3))), () => clamp(percent(1), px(1), px(2)).type(),
  ));
  run("the members of calculations", () => {
    const [a, b] = [px(1), em(2)];
    const value = sum(a, b);
    const { values } = value;
    return [
      value.operator, values === value.values, values.length, values[0] === a, values[1] === b, values[2], values[-1],
      [...values], Object.prototype.toString.call(values), attempt(() => { "use strict"; values[0] = b; }), values[0] === a,
      values.foo, 0 in values, 2 in values, Object.keys(values), attempt(() => new CSSNumericArray()),
      product(a, b).operator, negate(a).operator, negate(a).value === a, invert(a).operator, invert(a).value === a,
      min(a, b).operator, max(a, b).operator, clamp(a, b, a).operator, clamp(a, b, a).lower === a,
      clamp(a, b, a).value === b, clamp(a, b, a).upper === a, values.entries === Array.prototype.entries,
      [...values.entries()].length,
    ];
  });

  // Arithmetic.
  run("add() and sub()", () => each(
    () => px(1).add(px(2)), () => px(1).add(em(2)), () => px(1).add(), () => px(1).add(1), () => px(1).add(s(1)),
    () => number(1).add(2, 3), () => sum(px(1), em(1)).add(px(2)), () => sum(px(1), em(1)).add(sum(px(2), em(2))),
    () => px(1).add(sum(px(2), em(1))), () => px(1).sub(px(3)), () => px(1).sub(em(3)), () => px(1).sub(negate(em(3))),
    () => px(1).sub(sum(px(1), em(1))), () => px(1).sub(1), () => percent(1).add(px(1)), () => fr(1).add(fr(2)),
    () => px(1).add("a"), () => px(0.1).add(px(0.2)), () => negate(px(1)).add(px(1)),
  ));
  run("mul() and div()", () => each(
    () => px(1).mul(2), () => px(2).mul(px(3)), () => px(2).mul(3, 4), () => number(2).mul(px(3)), () => px(2).mul(),
    () => number(2).mul(3, px(4), 5), () => product(px(1), em(1)).mul(2), () => sum(px(1), em(1)).mul(2),
    () => px(6).div(2), () => px(6).div(2, 3), () => px(6).div(px(2)), () => px(6).div(0), () => px(6).div(invert(2)),
    () => px(6).div(invert(px(2))), () => px(1).div(em(2), 2), () => px(6).div(number(-0)), () => px(1).div(sum(1, 2)),
    () => sum(percent(1), px(1)).mul(sum(percent(1), deg(1))), () => px(0).div(0),
  ));
  run("min() and max() of values", () => each(
    () => px(1).min(px(2)), () => px(1).min(px(2), px(0.5)), () => px(1).min(em(1)), () => px(1).min(s(1)),
    () => px(1).min(), () => min(px(1), em(1)).min(px(2)), () => px(1).max(px(2)), () => px(1).max(em(1), percent(1)),
    () => max(px(1), em(1)).max(max(px(2), em(2))), () => px(1).max(1), () => px(NaN).max(px(1)), () => px(1).max(px(NaN)),
    () => px(NaN).min(px(1)), () => px(0).min(px(-0)), () => max(px(1), em(1)).min(px(2)),
  ));
  run("equals()", () => {
    const value = px(1);
    return each(
      () => value.equals(value), () => value.equals(px(1)), () => value.equals(px(2)), () => value.equals(em(1)),
      () => value.equals(), () => value.equals(px(1), px(1)), () => value.equals(px(1), px(2)),
      () => number(1).equals(1), () => px(1).equals(1), () => px(NaN).equals(px(NaN)), () => px(0).equals(px(-0)),
      () => sum(px(1), em(1)).equals(sum(px(1), em(1))), () => sum(px(1), em(1)).equals(sum(em(1), px(1))),
      () => sum(px(1)).equals(px(1)), () => sum(px(1)).equals(product(px(1))),
      () => sum(px(1)).equals(sum(px(1), px(1))), () => negate(px(1)).equals(negate(px(1))),
      () => negate(px(1)).equals(negate(px(2))), () => negate(px(1)).equals(px(-1)),
      () => invert(px(1)).equals(invert(px(1))), () => invert(px(1)).equals(negate(px(1))),
      () => negate(px(1)).equals(invert(px(1))), () => min(px(1), px(2)).equals(min(px(1), px(2))),
      () => min(px(1)).equals(max(px(1))), () => clamp(1, 2, 3).equals(clamp(1, 2, 3)),
      () => clamp(1, 2, 3).equals(clamp(1, 2, 4)), () => clamp(1, 2, 3).equals(sum(1, 2, 3)),
      () => new CSSUnitValue(1, "x").equals(dppx(1)), () => value.equals("a"),
    );
  });
  run("to()", () => each(
    () => px(96).to("in"), () => px(96).to("cm"), () => CSS.in(1).to("px"), () => CSS.cm(1).to("mm"),
    () => CSS.pt(72).to("in"), () => CSS.pc(1).to("px"), () => CSS.Q(40).to("cm"), () => deg(180).to("rad"),
    () => CSS.turn(1).to("grad"), () => CSS.ms(1500).to("s"), () => Hz(1000).to("kHz"), () => dppx(1).to("dpi"),
    () => dppx(1).to("dpcm"), () => dppx(2).to("x"), () => px(1).to("em"), () => em(1).to("em"), () => em(1).to("px"),
    () => percent(1).to("percent"), () => percent(1).to("number"), () => number(1).to("number"), () => px(1).to("s"),
    () => px(1).to("foo"), () => px(1).to("%"), () => px(1).to(""), () => px(1).to(), () => fr(1).to("fr"),
    () => px(1).to("PX"), () => sum(px(1), CSS.in(1)).to("px"), () => sum(px(1), em(1)).to("px"),
    () => product(px(2), 3).to("cm"), () => product(px(2), px(3)).to("px"),
    () => product(sum(px(1), em(1)), 2).to("px"), () => product(sum(px(1), em(1)), sum(px(1), em(1))).to("px"),
    () => product(sum(px(1), em(1)), sum(invert(px(1)), invert(em(1)))).to("number"),
    () => sum(product(sum(px(1), em(1)), sum(invert(px(1)), invert(em(1)))), 1).to("number"), () => negate(px(2)).to("px"),
    () => invert(2).to("number"), () => invert(px(2)).to("px"), () => product(px(6), invert(px(2))).to("number"),
    () => min(px(1), CSS.in(1)).to("px"), () => max(px(1), CSS.in(1)).to("in"), () => min(px(1), em(1)).to("px"),
    () => clamp(px(1), CSS.in(1), px(10)).to("px"), () => clamp(1, 5, 3).to("number"), () => clamp(px(3), px(2), px(1)).to("px"),
    () => sum(1, 2).to("number"), () => sum(px(1), negate(px(1))).to("px"),
    () => CSS.vw(1).to("vw"), () => CSS.vw(1).to("vh"), () => min(sum(px(1), em(1)), px(1)).to("px"),
  ));
  run("toSum()", () => each(
    () => px(1).toSum(), () => px(1).toSum("px"), () => px(96).toSum("in"), () => px(1).toSum("em"),
    () => sum(px(96), em(1), percent(2)).toSum("in", "em", "percent"), () => sum(px(96), em(1)).toSum("em", "cm"),
    () => sum(px(96), em(1)).toSum("in"), () => sum(px(96), em(1)).toSum("px", "em", "s"),
    () => sum(percent(1), em(2), px(3), CSS.in(1)).toSum(), () => px(1).toSum("foo"), () => px(1).toSum("px", "px"),
    () => px(96).toSum("px", "in"), () => product(px(2), px(3)).toSum(), () => product(sum(px(1), em(1)), 2).toSum(),
    () => product(sum(px(1), em(1)), 2).toSum("px", "em"), () => min(px(1), px(2)).toSum("px"), () => invert(px(1)).toSum(),
    () => product(sum(px(1), em(1)), sum(px(1), em(1))).toSum(),
    () => product(sum(px(1), em(1)), sum(invert(px(1)), invert(em(1)))).toSum(),
    () => product(sum(px(1), em(1)), sum(invert(px(1)), invert(em(1)))).toSum("number"),
    () => product(sum(px(1), em(1)), invert(px(1)), sum(px(1), em(1)), invert(em(1))).toSum("px", "em"),
    () => sum(product(sum(px(1), em(1)), sum(invert(px(1)), invert(em(1)))), 1).toSum("number"),
    () => product(...Array(16).fill(sum(px(1), em(1)))).toSum("px"),
    () => sum(CSS.vw(1), CSS.ch(1), CSS.rem(1)).toSum(), () => fr(1).toSum("fr"), () => sum(1, 2).toSum("number"),
  ));
  run("CSSNumericValue.parse()", () => each(
    ...["1px", " 1px ", "1PX", "1", "+1", "-1.5e3", "50%", "1foo", "", " ", "px", "1px 2px", "1px;", "1px !important",
      "calc(1px + 2em)", "calc(1px + 2px)", "calc(1px - 2em)", "calc(1px * 2)", "calc(2 * (1px + 1em))", "calc(1px / 2)",
      "calc(1px + 1)", "calc(1px + 1s)", "calc(1)", "calc(1px)", "calc(1px) + 2px", "calc(1px + 2px) 3", "calc()",
      "min(1px, 2em)", "MIN(1px, 2em, 3%)", "max(1px)", "clamp(1px, 2em, 3%)", "clamp(none, 2em, 3%)",
      "clamp(none, 1px, none)", "clamp(1px, 2em, none)", "calc(min(1px, 2em) + 3px)", "calc(1px + (2em + 3%))",
      "calc(1px + (2em * 3))", "calc(1px - (2em - 3%))", "calc(-1 * (1px + 1em))", "calc(1px * 1px)", "calc(1px / 1em)",
      "calc(1 / 1px)", "calc(1em / 1em)", "calc(1px * 1em / 1px)", "sin(1)", "sqrt(4)", "sqrt(1em / 1px)", "pow(2, 3)",
      "hypot(3px, 4px)", "hypot(1em, 1px)", "abs(-1px)", "abs(-1em)", "sign(1em)", "round(1px, 2px)", "round(1em, 2px)",
      "mod(5px, 3px)", "var(--a)", "calc(var(--a))", "calc(pi)", "calc(infinity)", "calc(infinity * 1px)", "calc(NaN)",
      "env(a)", "attr(a)", "1fr", "calc(1fr)", "calc(1fr + 1fr)", "red", "url(a)", "#1", "1px/**/", "/**/1px", "calc(1px",
      "calc(1px + 2em", "(1px)", "-webkit-calc(1px + 2em)", "calc(1deg + 1turn)", "1x", "calc(1dppx + 1dpi)", "calc(1ms + 1s)",
      "sibling-index()", "calc(sibling-index() * 1px)", "random(1px, 2px)", "anchor(top)", "calc-size(auto, size)",
      "progress(1px, 2px, 3px)", "progress(1em, 2px, 3px)", "calc(e * 1em)", "calc(1px+2px)", "1e400px", "+.5em", "1.em"]
      .map((text) => () => {
        const value = CSSNumericValue.parse(text);
        return [value, value.type()];
      }),
    () => CSSNumericValue.parse(), () => CSSNumericValue.parse(null), () => CSSUnitValue.parse("1px"),
    () => CSSMathSum.parse("calc(1px + 1em)"),
  ));
  run("the parts of a parsed value", () => {
    const tree = (value) => value instanceof CSSUnitValue ? value.toString() : [
      value.operator, ...value instanceof CSSMathClamp ? [value.lower, value.value, value.upper].map(tree)
        : value.values ? [...value.values].map(tree) : [tree(value.value)],
    ];
    return ["calc(1px + 2em)", "calc(1px + 2em + 3%)", "calc(1px - 2em)", "calc(1px - 2em - 3%)", "calc(1px - (2em + 3%))",
      "calc(2 * 1em)", "calc(1em / 2)", "calc((1px + 2em) * 3)", "calc((1px + 2em) / 3)", "min(1px, 2em + 3%)",
      "calc(1px * 2em / 3px)", "calc(1 / 2em)", "calc(1px + min(2em, 3%))", "clamp(1px, 2em, 3%)", "calc(1)", "calc(1px + 2px)",
      "calc(1px + (2em + (3% + 4vw)))", "calc((1px + 2em) + (3% + 4vw))", "calc(1px * (2em + 3%) / 4em)", "calc(1em * 1em * 1em)",
    ].map((text) => [text, attempt(() => tree(CSSNumericValue.parse(text)))]);
  });

  // Keywords.
  run("keywords", () => each(
    ...["auto", "AUTO", "initial", "INHERIT", "unset", "revert", "revert-layer", "revert-rule", "foo", "Foo Bar", "1px", "a;b",
      "--a", "-", "é", " ", "red", "none", "\0"].map((text) => () => {
      const value = new CSSKeywordValue(text);
      return [value.value, value.toString()];
    }),
    () => new CSSKeywordValue(""), () => new CSSKeywordValue(null), () => new CSSKeywordValue(),
    () => {
      const value = new CSSKeywordValue("a");
      const thrown = attempt(() => { value.value = ""; });
      const before = value.value;
      value.value = "b";
      return [thrown, before, value.value, value.toString()];
    },
  ));

  // Unparsed values.
  run("unparsed values", () => each(
    () => unparsed(), () => unparsed("a"), () => unparsed("a", "b"), () => unparsed("a ", "b"), () => unparsed("a", " ", "b"),
    () => unparsed("1", "px"), () => unparsed("1", "2"), () => unparsed("a", "("), () => unparsed("a", "(b)"),
    () => unparsed("#", "a"), () => unparsed("-", "a"), () => unparsed("-", "1"), () => unparsed("@", "a"),
    () => unparsed("+", "1"), () => unparsed(".", "5"), () => unparsed("/", "*"), () => unparsed("1", "%"),
    () => unparsed("1", "-"), () => unparsed("a", "-"), () => unparsed("1px", "a"), () => unparsed("1%", "a"),
    () => unparsed("a", "url(b)"), () => unparsed("a", "'b'"), () => unparsed("a", "-->"), () => unparsed("a", "1"),
    () => unparsed("#1", "a"), () => unparsed("@a", "b"), () => unparsed("a", "b("), () => unparsed(")", "a"),
    () => unparsed(""), () => unparsed("", "a", ""), () => unparsed(" a  b "), () => unparsed("a/*b*/c"),
    () => unparsed("a /*b*/ c"), () => unparsed("2.0"), () => unparsed("2.50px"), () => unparsed("1e3"), () => unparsed("1e3px"),
    () => unparsed("1e2%"), () => unparsed("0.123456789%"), () => unparsed("0.123456789"), () => unparsed("1234567%"),
    () => unparsed("+1"), () => unparsed("'a\\'b'"), () => unparsed("\"a\""), () => unparsed("url(  a )"), () => unparsed("url('a')"),
    () => unparsed("url(a b)"), () => unparsed("'a\nb"), () => unparsed("\\"), () => unparsed("\\a b"), () => unparsed("\\31 a"),
    () => unparsed("~= |= ^= $= *= || <!-- -->"), () => unparsed(": ; , ( ) [ ] { }"), () => unparsed("!important"),
    () => unparsed("U+26, u+0-7f"), () => unparsed("é一\u{1f600}"), () => unparsed("a\0b"), () => unparsed("< > = ~ | ^ $ * &"),
    () => unparsed("#1a #a #-"), () => unparsed("a(b(c)d)e"), () => unparsed("99999999999"), () => unparsed("1E3 1e-7 1e21"),
    () => new CSSUnparsedValue(), () => new CSSUnparsedValue("ab"), () => new CSSUnparsedValue(new Set(["a", "b"])),
    () => new CSSUnparsedValue([1, null, undefined]), () => new CSSUnparsedValue({}), () => new CSSUnparsedValue(null),
  ));
  run("references to variables", () => each(
    () => unparsed(variable("--a")), () => unparsed("a", variable("--a"), "b"), () => unparsed(variable("--a", unparsed("b", "c"))),
    () => unparsed(variable("--a", unparsed())), () => unparsed(variable("--a", unparsed(variable("--b", unparsed(" c "))))),
    () => unparsed(variable("--a", null)), () => unparsed(variable("--a", undefined)), () => unparsed(variable("--a b")),
    () => unparsed(variable("--1")), () => unparsed(variable("--")), () => variable("a"), () => variable(""), () => variable("-a"),
    () => variable(), () => variable("--a", "b"), () => variable("--a", px(1)), () => variable("--A").variable,
    () => variable("--a").fallback, () => variable("--a", unparsed("b")).fallback, () => String(variable("--a")),
    () => unparsed(variable("--a"), variable("--b")), () => unparsed("1", variable("--a")),
    () => {
      const value = variable("--a");
      const thrown = attempt(() => { value.variable = "b"; });
      value.variable = "--c";
      value.fallback = unparsed("d");
      return [thrown, value.variable, value.fallback];
    },
  ));
  run("the members of an unparsed value", () => {
    const reference = variable("--a");
    const value = unparsed("a", reference);
    const values = [value.length, value[0], value[1] === reference, value[2], value[-1], Object.keys(value), 0 in value, 2 in value];
    value[0] = "b";
    value[2] = "c";
    values.push(value.length, value.toString());
    value[1] = "d";
    value[3] = reference;
    values.push(value.toString(), attempt(() => { value[5] = "e"; }), attempt(() => { "use strict"; value[6] = "e"; }), value.length);
    value.length = 0;
    values.push(value.length, [...value].map(String), attempt(() => { "use strict"; return delete value[0]; }), value.length);
    value[4] = px(1);
    values.push(value.toString(), attempt(() => value.forEach((segment, i) => values.push([String(segment), i]))));
    return values;
  });
  run("unparsed values in themselves", () => {
    const value = unparsed("a");
    const reference = variable("--a", value);
    value[1] = reference;
    const outer = unparsed(variable("--b", value));
    const twice = unparsed("b");
    const both = unparsed(variable("--c", twice), variable("--d", twice));
    return [value.toString(), outer.toString(), both.toString(), String(reference.fallback === value)];
  });

  // Positions and transforms.
  run("positions", () => each(
    () => new CSSPositionValue(px(1), percent(2)), () => new CSSPositionValue(sum(px(1), percent(2)), em(1)),
    () => new CSSPositionValue(px(1), deg(2)), () => new CSSPositionValue(s(1), px(2)), () => new CSSPositionValue(px(1), 2),
    () => new CSSPositionValue(number(0), px(2)), () => new CSSPositionValue(px(1)), () => new CSSPositionValue(px(1), px(1)),
    () => new CSSPositionValue(product(px(1), px(1)), px(1)), () => new CSSPositionValue(product(px(1), em(1), invert(px(1))), px(1)),
    () => new CSSPositionValue(new CSSKeywordValue("left"), px(1)),
    () => {
      const value = new CSSPositionValue(px(1), px(2));
      const x = em(1);
      value.x = x;
      return [value.x === x, attempt(() => { value.y = deg(1); }), attempt(() => { value.x = 1; }), attempt(() => { value.x = s(1); }),
        value.toString()];
    },
  ));
  run("translations", () => each(
    () => new CSSTranslate(px(1), percent(2)), () => new CSSTranslate(px(1), percent(2), em(3)),
    () => new CSSTranslate(px(1), percent(2), percent(3)), () => new CSSTranslate(px(1), 2), () => new CSSTranslate(px(1), deg(2)),
    () => new CSSTranslate(px(1)), () => new CSSTranslate(px(1), px(1), undefined), () => new CSSTranslate(px(1), px(1), null),
    () => new CSSTranslate(sum(px(1), em(1)), min(px(1), em(1))), () => new CSSTranslate(px(1), px(1)).z,
    () => {
      const value = new CSSTranslate(px(1), px(2));
      const values = [value.is2D, value.z.toString()];
      value.z = px(3);
      values.push(value.toString());
      value.is2D = false;
      values.push(value.toString(), value.is2D, attempt(() => { value.x = deg(1); }), attempt(() => { value.y = deg(1); }),
        attempt(() => { value.z = percent(1); }));
      value.x = percent(5);
      value.y = em(6);
      value.is2D = "true";
      return [...values, value.toString(), value.is2D];
    },
  ));
  run("rotations", () => each(
    () => new CSSRotate(deg(1)), () => new CSSRotate(1, 2, 3, deg(4)), () => new CSSRotate(px(1)), () => new CSSRotate(1),
    () => new CSSRotate(1, 2, 3), () => new CSSRotate(), () => new CSSRotate(1, 2, 3, px(4)), () => new CSSRotate(1, 2, px(3), deg(4)),
    () => new CSSRotate(sum(deg(1), CSS.turn(1))), () => new CSSRotate(number(1), sum(1, 2), 3, deg(4)), () => new CSSRotate(deg(1), 2),
    () => new CSSRotate(invert(0), 1, 1, deg(1)), () => new CSSRotate(product(px(1), invert(px(1))), 1, 1, deg(1)),
    () => {
      const value = new CSSRotate(deg(1));
      const values = [value.is2D, value.x, value.y, value.z, value.angle.toString()];
      value.x = 5;
      value.z = number(6);
      value.is2D = false;
      values.push(value.toString(), attempt(() => { value.x = px(1); }), attempt(() => { value.y = "a"; }),
        attempt(() => { value.z = deg(1); }), attempt(() => { value.angle = px(1); }), attempt(() => { value.angle = 1; }));
      value.angle = CSS.rad(1);
      value.y = sum(1, 2);
      return [...values, value.toString(), value.y];
    },
  ));
  run("scales", () => each(
    () => new CSSScale(1, 2), () => new CSSScale(1, 2, 3), () => new CSSScale(1), () => new CSSScale(px(1), 1),
    () => new CSSScale(1, 2, px(1)), () => new CSSScale(sum(1, 2), product(2, 3)), () => new CSSScale(sum(px(1)), 1),
    () => new CSSScale(negate(1), invert(2)), () => new CSSScale(invert(0), 1), () => new CSSScale(min(1, 2), max(1, 2), clamp(1, 2, 3)),
    () => new CSSScale(1, 2, undefined), () => new CSSScale(1, 2, null), () => new CSSScale(percent(1), 1),
    () => new CSSScale(product(px(1), invert(px(1))), 1), () => new CSSScale(product(invert(px(1)), px(1)), 1),
    () => new CSSScale(sum(number(1), negate(sum(2, 3))), 1), () => new CSSScale(product(CSS.in(1), invert(px(1))), 1),
    () => new CSSScale(negate(sum(1, 2)), 1), () => new CSSScale(negate(negate(1)), 1), () => new CSSScale(min(1), max(1, 2)),
    () => new CSSScale(product(em(1), invert(em(1))), 1), () => new CSSScale(product(1, 2, 3), sum(1, 2, 3)),
    () => {
      const value = new CSSScale(1, 2);
      const values = [value.is2D, value.x, value.y, value.z];
      value.z = 6;
      value.is2D = false;
      values.push(value.toString(), attempt(() => { value.x = px(1); }), attempt(() => { value.y = "a"; }),
        attempt(() => { value.z = percent(1); }));
      value.x = number(8);
      value.y = -0.5;
      return [...values, value.toString()];
    },
  ));
  run("skews", () => each(
    () => new CSSSkew(deg(1), deg(2)), () => new CSSSkew(deg(1), deg(0)), () => new CSSSkew(deg(0), CSS.rad(-0)),
    () => new CSSSkew(deg(1), sum(deg(0))), () => new CSSSkew(deg(1)), () => new CSSSkew(deg(1), px(1)), () => new CSSSkew(1, 2),
    () => new CSSSkewX(deg(1)), () => new CSSSkewX(px(1)), () => new CSSSkewX(), () => new CSSSkewX(sum(deg(1), CSS.rad(1))),
    () => new CSSSkewY(deg(0)), () => new CSSSkewY(number(0)), () => new CSSSkewY(),
    () => {
      const [value, x, y] = [new CSSSkew(deg(1), deg(2)), new CSSSkewX(deg(3)), new CSSSkewY(deg(4))];
      value.ax = x.ax = y.ay = CSS.turn(1);
      const values = [value.toString(), x.toString(), y.toString(), attempt(() => { value.ay = px(1); }),
        attempt(() => { value.ax = 1; }), attempt(() => { x.ax = px(1); }), attempt(() => { y.ay = px(1); })];
      value.is2D = x.is2D = y.is2D = false;
      return [...values, value.is2D, x.is2D, y.is2D, value.toString(), x.ay, y.ax];
    },
  ));
  run("perspectives", () => each(
    () => new CSSPerspective(px(1)), () => new CSSPerspective(px(-1)), () => new CSSPerspective(sum(px(1), em(1))),
    () => new CSSPerspective(sum(px(-1))), () => new CSSPerspective(percent(1)), () => new CSSPerspective(1),
    () => new CSSPerspective("none"), () => new CSSPerspective("NONE"), () => new CSSPerspective("auto"), () => new CSSPerspective(""),
    () => new CSSPerspective(new CSSKeywordValue("none")), () => new CSSPerspective(new CSSKeywordValue("a")),
    () => new CSSPerspective(null), () => new CSSPerspective(), () => new CSSPerspective(px(-0)), () => new CSSPerspective(min(px(-1), em(1))),
    () => {
      const length = px(1);
      const value = new CSSPerspective(length);
      const values = [value.is2D, value.length === length];
      value.is2D = true;
      value.length = "none";
      values.push(value.is2D, value.length, value.toString(), attempt(() => { value.length = deg(1); }),
        attempt(() => { value.length = "x"; }));
      value.length = em(2);
      return [...values, value.toString()];
    },
  ));
  run("transforms", () => {
    const [x, y] = [new CSSSkewX(deg(1)), new CSSTranslate(px(1), px(2), px(3))];
    const value = new CSSTransformValue([x, y]);
    const values = [value.length, value[0] === x, value[1] === y, value[2], value.is2D, value.toString(), Object.keys(value)];
    value[1] = x;
    values.push(value.is2D, value.toString());
    value[2] = y;
    values.push(value.length, attempt(() => { value[4] = x; }), attempt(() => { value[0] = px(1); }),
      attempt(() => { value[0] = null; }), [...value].length, attempt(() => { value.is2D = false; }), value.is2D);
    return values.concat(each(() => new CSSTransformValue([]), () => new CSSTransformValue(), () => new CSSTransformValue([px(1)]),
      () => new CSSTransformValue(x), () => new CSSTransformValue(new Set([x])), () => new CSSTransformValue([null]),
      () => new CSSTransformValue([x, 1])));
  });

  // Matrices.
  // A matrix's numbers go to 9 places, since trigonometry may differ in its last bits from one C library to another. A
  // large one stays as it is: 1e9 times the largest number is infinite.
  const place = (value) => (Math.abs(value) < 1e6 ? Math.round(value * 1e9) / 1e9 + 0 : value);
  const entries = (matrix) => [
    Object.prototype.toString.call(matrix).slice(8, -1), matrix.is2D, ...Array.from(matrix.toFloat64Array(), place),
  ];
  // What toMatrix() of what each of the functions makes gives.
  const matrices = (...functions) => each(...functions.map((f) => () => entries(f().toMatrix())));
  // `value` after `change`.
  const changed = (value, change) => {
    change(value);
    return value;
  };
  const flat = (value) => changed(value, () => { value.is2D = true; });
  const solid = (value) => changed(value, () => { value.is2D = false; });
  // A number and an angle that no unit gives, as the length of an em is not known.
  const unknown = product(px(1), invert(em(1)));
  run("matrices of translations", () => matrices(
    () => new CSSTranslate(px(1), px(2)), () => new CSSTranslate(px(1), px(2), px(3)), () => new CSSTranslate(px(1), px(2), px(0)),
    () => new CSSTranslate(CSS.in(1), CSS.pc(-2)), () => new CSSTranslate(sum(px(1), CSS.in(1)), max(px(1), CSS.in(1))),
    () => new CSSTranslate(px(1), em(1)), () => new CSSTranslate(percent(1), px(1)), () => new CSSTranslate(px(1), px(1), em(1)),
    () => new CSSTranslate(sum(px(1), em(1)), px(1)), () => new CSSTranslate(product(px(1), invert(0)), px(1)),
    () => flat(new CSSTranslate(px(1), px(2), px(3))), () => flat(new CSSTranslate(px(1), px(2), em(3))),
    () => solid(new CSSTranslate(px(1), px(2))), () => changed(new CSSTranslate(px(1), px(2)), (value) => { value.x = px(5); }),
  ));
  run("matrices of rotations", () => matrices(
    () => new CSSRotate(deg(30)), () => new CSSRotate(CSS.turn(0.25)), () => new CSSRotate(CSS.rad(1)), () => new CSSRotate(CSS.grad(-50)),
    () => new CSSRotate(sum(deg(30), CSS.turn(1))), () => new CSSRotate(1, 2, 3, deg(90)), () => new CSSRotate(0, 0, 1, deg(30)),
    () => new CSSRotate(0, 0, 0, deg(30)), () => new CSSRotate(1, 0, 0, deg(0)), () => new CSSRotate(unknown, 0, 1, deg(1)),
    () => new CSSRotate(0, unknown, 1, deg(1)), () => new CSSRotate(0, 0, unknown, deg(1)),
    () => flat(new CSSRotate(1, 2, 3, deg(30))), () => flat(new CSSRotate(unknown, 2, 3, deg(30))), () => solid(new CSSRotate(deg(30))),
  ));
  run("matrices of scales", () => matrices(
    () => new CSSScale(2, 3), () => new CSSScale(2, 3, 4), () => new CSSScale(2, 3, 1), () => new CSSScale(1, 1), () => new CSSScale(1, 1, 1),
    () => new CSSScale(0, -1), () => new CSSScale(sum(1, 2), product(2, 3)), () => new CSSScale(invert(0), 1),
    () => new CSSScale(product(CSS.in(1), invert(px(1))), 1), () => new CSSScale(unknown, 1), () => new CSSScale(1, unknown),
    () => new CSSScale(1, 1, unknown), () => flat(new CSSScale(2, 3, 4)), () => flat(new CSSScale(2, 3, unknown)),
    () => solid(new CSSScale(2, 3)),
  ));
  run("matrices of skews", () => matrices(
    () => new CSSSkew(deg(10), deg(20)), () => new CSSSkew(CSS.rad(1), CSS.grad(50)), () => new CSSSkew(deg(0), deg(0)),
    () => new CSSSkew(sum(deg(10), CSS.turn(1)), negate(deg(20))), () => new CSSSkewX(deg(10)), () => new CSSSkewX(CSS.rad(1)),
    () => new CSSSkewX(sum(deg(10), deg(20))), () => new CSSSkewY(deg(10)), () => new CSSSkewY(CSS.turn(0.1)),
    () => solid(new CSSSkewY(deg(10))),
  ));
  run("matrices of perspectives", () => matrices(
    () => new CSSPerspective(px(10)), () => new CSSPerspective(CSS.in(1)), () => new CSSPerspective(px(1)), () => new CSSPerspective(px(0.5)),
    () => new CSSPerspective(px(0)), () => new CSSPerspective(px(-10)), () => new CSSPerspective("none"), () => new CSSPerspective(em(1)),
    () => new CSSPerspective(sum(px(1), em(1))), () => flat(new CSSPerspective(px(10))),
  ));
  run("matrices of transforms", () => {
    const translate = new CSSTranslate(px(1), px(2));
    const scale = new CSSScale(2, 3);
    const far = new CSSTranslate(em(1), px(1));
    const transform = new CSSTransformValue([translate, scale]);
    const [first, second] = [transform.toMatrix(), transform.toMatrix()];
    first.a = 9;
    return [first === second, entries(second), entries(transform.toMatrix())].concat(matrices(
      () => new CSSTransformValue([scale, translate]), () => new CSSTransformValue([translate]),
      () => new CSSTransformValue([translate, new CSSRotate(1, 2, 3, deg(30)), scale]),
      () => new CSSTransformValue([new CSSPerspective(px(10)), new CSSTranslate(px(1), px(2), px(3))]),
      () => new CSSTransformValue([new CSSPerspective(px(10)), translate]), () => new CSSTransformValue([new CSSPerspective("none"), scale]),
      () => new CSSTransformValue([scale, new CSSMatrixComponent(new DOMMatrix([1, 2, 3, 4, 5, 6])), translate]),
      () => new CSSTransformValue([far, scale]), () => new CSSTransformValue([scale, far]),
      () => new CSSTransformValue([far, new CSSScale(unknown, 1)]), () => new CSSTransformValue([new CSSScale(unknown, 1), far]),
    ));
  });
  const ROW = [1, 2, 3, 4, 5, 6];
  const BLOCK = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16];
  run("new CSSMatrixComponent()", () => {
    const [plane, space] = [new DOMMatrix(ROW), new DOMMatrixReadOnly(BLOCK)];
    const seen = (value) => [value, value.is2D, entries(value.matrix), entries(value.toMatrix())];
    return each(
      () => new CSSMatrixComponent(), () => new CSSMatrixComponent(null), () => new CSSMatrixComponent({}), () => new CSSMatrixComponent(ROW),
      () => CSSMatrixComponent(plane), () => new CSSMatrixComponent(plane, 1),
      () => new CSSMatrixComponent(plane, { get is2D() { throw new RangeError("a"); } }),
      () => seen(new CSSMatrixComponent(new DOMMatrix())), () => seen(new CSSMatrixComponent(plane)), () => seen(new CSSMatrixComponent(space)),
      () => seen(new CSSMatrixComponent(plane, { is2D: true })), () => seen(new CSSMatrixComponent(plane, { is2D: false })),
      () => seen(new CSSMatrixComponent(space, { is2D: true })), () => seen(new CSSMatrixComponent(space, { is2D: 0 })),
      () => seen(new CSSMatrixComponent(plane, null)), () => seen(new CSSMatrixComponent(plane, undefined)),
      () => seen(new CSSMatrixComponent(space, { is2D: undefined })),
    );
  });
  run("a matrix component changes", () => {
    const given = new DOMMatrix(ROW);
    const value = new CSSMatrixComponent(given);
    const { matrix } = value;
    const values = [matrix === given, matrix === value.matrix, value.toMatrix() === matrix];
    given.a = 7;
    values.push(value.toString());
    matrix.a = 8;
    values.push(value.toString());
    value.toMatrix().a = 9;
    values.push(value.toString());
    matrix.m33 = 2;
    values.push(matrix.is2D, value.is2D, value.toString(), entries(value.toMatrix()));
    value.is2D = false;
    values.push(value.is2D, value.toString(), entries(value.toMatrix()));
    value.matrix = given;
    values.push(value.matrix === given, value.is2D, value.toString());
    given.b = 10;
    values.push(value.toString());
    value.matrix = new DOMMatrix(BLOCK);
    value.is2D = 1;
    values.push(value.is2D, value.toString(), entries(value.toMatrix()));
    return values.concat(each(
      () => { value.matrix = new DOMMatrixReadOnly(); }, () => { value.matrix = null; }, () => { value.matrix = ROW; }, () => value.toString(),
    ));
  });
  run("matrix components as text", () => each(
    () => new CSSMatrixComponent(new DOMMatrix([1 / 3, -0, 1e21, 1e-7, 123456789, -0.5])),
    () => new CSSMatrixComponent(new DOMMatrix([NaN, Infinity, -Infinity, 1, 0, 0])),
    () => new CSSMatrixComponent(new DOMMatrix(), { is2D: false }),
    () => new CSSMatrixComponent(new CSSPerspective(px(10)).toMatrix()),
    () => new CSSMatrixComponent(new CSSPerspective(px(10)).toMatrix(), { is2D: false }),
    () => {
      const value = new CSSTransformValue([new CSSRotate(deg(1)), new CSSMatrixComponent(new DOMMatrix(ROW))]);
      const values = [value.is2D, value.toString()];
      value[1].is2D = false;
      return [...values, value.is2D, value.toString()];
    },
  ));
  run("matrices of a declaration", () => {
    const element = document.createElement("div");
    const read = (text) => {
      element.style.transform = text;
      const value = element.attributeStyleMap.get("transform");
      return value instanceof CSSTransformValue
        ? [value, ...Array.from(value, (component) => [component, component.is2D]), attempt(() => entries(value.toMatrix()))] : value;
    };
    return each(
      () => read("matrix(1, 2, 3, 4, 5, 6)"), () => read(`matrix3d(${BLOCK})`), () => read("matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)"),
      () => read("matrix(calc(1 + 1), 0, 0, 1, 0, 0)"), () => read("rotate(90deg) matrix(1, 0, 0, 1, 5, 6) translateZ(1px)"),
      () => read("matrix(sibling-index(), 0, 0, 1, 0, 0)"), () => read("matrix(sign(1em - 20px), 0, 0, 1, 0, 0)"),
      () => read("matrix(calc(infinity), calc(NaN), 0, 1, 0, 0)"), () => read("translate(1em, 1px) matrix(1, 0, 0, 1, 0, 0)"),
      () => {
        element.attributeStyleMap.set("transform", new CSSTransformValue([new CSSMatrixComponent(new DOMMatrix(ROW))]));
        const { cssText } = element.style;
        element.attributeStyleMap.set("transform", new CSSTransformValue([new CSSMatrixComponent(new DOMMatrix(BLOCK))]));
        return [cssText, element.style.cssText];
      },
      () => CSSStyleValue.parse("transform", "matrix(1, 0, 0, 1, 0, 0)"), () => CSSStyleValue.parse("transform", "matrix(1, 0, 0, 1, 0)"),
    );
  });
  return JSON.stringify(cases);
})();
