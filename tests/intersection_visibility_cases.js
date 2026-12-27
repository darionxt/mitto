// Whether nothing covers what an IntersectionObserver with trackVisibility observes, and what one hears in a frame of
// another site, in a Page that a Session opened at an empty page, which tests/test_page_intersection_visibility.py runs
// and compares with what Chrome 157 gave for the same script on the same page, in
// tests/data/intersection_visibility_cases.json. Its value is a promise of the results as JSON, by the cases' names.
//
// The page's server gives tests/intersection_visibility_frame.html at /frame, which is another site by another host.
// With a global `onlyByScale` it runs those cases alone whose results go by the scale of the display.

(async () => {
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const wait = (time) => new Promise((resolve) => setTimeout(resolve, time));
  // Until an observer has heard of what was done just before, however long the frames take: the first one may hold its
  // look back by `delay`, and one after that has it. The time starts once that first frame has ended, as its look comes
  // after what it calls.
  const settled = async (time) => {
    await frame();
    await wait(0);
    await wait(time);
    await frame();
    await frame();
    await wait(20);
  };
  const add = (html, parent = document.body) => {
    const template = document.createElement("template");
    template.innerHTML = html;
    const e = template.content.firstElementChild;
    parent.append(e);
    return e;
  };
  const round = (value) => Math.round(value * 1000) / 1000 + 0;
  const rect = (r) => r && [r.x, r.y, r.width, r.height].map(round);
  const track = { trackVisibility: true, delay: 100 };
  const box = (left, top, width, height, style = "", content = "", id = "") =>
    `<div id="${id}" style="position: absolute; left: ${left}px; top: ${top}px; width: ${width}px; height: ${height}px;
      ${style}">${content}</div>`;
  // The target is 50 by 50 at (20, 20).
  const target = (style = "", content = "") => box(20, 20, 50, 50, style, content, "t");
  // A box that covers a part of it, one 20 pixels to the right of it, and a box around both.
  const over = (style = "", content = "") => box(40, 40, 50, 50, style, content, "o");
  const beside = (style = "", content = "") => box(90, 20, 50, 50, style, content, "o");
  const all = (content, style = "") => `<div style="${style}">${content}</div>`;
  const svg = (content, style = "") => `<svg style="position: absolute; left: 0; top: 0; width: 200px; height: 150px;
    ${style}">${content}</svg>`;
  const shape = (attributes = "id=t x=20 y=20") => `<rect width=50 height=50 ${attributes} />`;
  const filters = (content, attributes = "") => `<svg width=0 height=0 style="position: absolute"><filter id=f
    ${attributes}>${content}</filter></svg>`;
  const above = "position: relative; z-index: 1";
  const tall = `<div style="${above}; height: 100px; overflow: clip"></div>`;
  const cut = (overflow) => `<div style="height: 100px; overflow: ${overflow}"><div style="height: 50px"></div>
    <div style="${above}; height: 50px"></div></div>`;
  const columns = (content) =>
    `<div style="width: 120px; height: 50px; columns: 2; column-gap: 0; column-fill: auto">${content}</div>`;
  const foreign = "<foreignObject id=t width=50 height=50></foreignObject>";
  const gif = "data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7";
  const wide = "x=-1 y=-1 width=3 height=3";
  const corner = "transform-origin: 0 0";
  const mask = "mask-image: linear-gradient(black, black)";

  const first = {
    plain: target(),
    no_part_shows: box(20, 3000, 50, 50, "", "", "t"),
    empty: box(20, 20, 0, 50, "", "", "t"),
    empty_covered: all(box(50, 50, 0, 10, "", "", "t") + over()),
    hidden: target("visibility: hidden"),
    without_pointer_events: target("pointer-events: none"),
    inert: `<div inert>${target()}</div>`,

    // Effects of the target and of what is around it.
    opacity: target("opacity: 0.99"),
    opacity_1: target("opacity: 1; will-change: opacity"),
    opacity_0: target("opacity: 0"),
    opacity_around: all(target(), "opacity: 0.5"),
    blend: target("mix-blend-mode: multiply"),
    blend_around: all(target(), "mix-blend-mode: multiply"),
    blend_below: all(target() + beside("mix-blend-mode: multiply"), "isolation: isolate"),
    isolated: target("isolation: isolate"),
    filter: target("filter: grayscale(1)"),
    filter_of_nothing: target("filter: opacity(1)"),
    filter_around: all(target(), "filter: blur(0px)"),
    filter_missing: target("filter: url(#nothing)"),
    filter_to_come: target("will-change: filter"),
    backdrop: target("backdrop-filter: blur(1px)"),
    backdrop_around: all(target(), "backdrop-filter: blur(1px)"),
    masked: target(mask),
    masked_around: all(target(), `${mask}; width: 200px; height: 150px`),
    masked_around_of_no_height: all(target(), mask),
    clipped: target("clip-path: inset(0 0 20px)"),
    clipped_away: target("clip-path: inset(25px)"),
    clipped_by_mask: all(target("clip-path: url(#c)") + "<svg width=0 height=0><clipPath id=c><text y=30>x</text>"),
    translated: target("transform: translate(3.3px, 2px)"),
    translated_z_0: target("transform: translateZ(0)"),
    translated_z: target("transform: translateZ(1px)"),
    enlarged: target("transform: scale(1.5)"),
    enlarged_around: all(target(), `${corner}; transform: scale(1.25)`),
    zoomed: target("zoom: 1.5"),
    zoomed_out: target("zoom: 0.5"),
    reduced: target("transform: scale(0.99)"),
    reduced_and_enlarged: all(target("transform: scale(2)"), `${corner}; transform: scale(0.5)`),
    enlarged_and_reduced: all(target("transform: scale(0.5)"), `${corner}; transform: scale(2)`),
    stretched: target("transform: scale(2, 1)"),
    mirrored: target("transform: scaleX(-1)"),
    turned: target("transform: rotate(90deg)"),
    turned_around: target("transform: rotate(360deg)"),
    skewed: target("transform: skewX(1deg)"),
    turned_y: target("transform: rotateY(1deg)"),
    turned_y_0: target("transform: rotateY(0deg)"),
    in_perspective: all(target(), "perspective: 100px; width: 200px; height: 200px"),
    to_be_transformed: target("will-change: transform"),
    // An effect of an element without a layer.
    svg_shape: svg(shape()),
    svg_opacity: svg(shape("id=t x=20 y=20 opacity=0.5")),
    svg_opacity_around: svg(`<g opacity=0.5>${shape()}</g>`),
    svg_filter: filters("<feOffset />") + svg(shape('id=t x=20 y=20 filter="url(#f)"')),
    svg_turned: svg(shape('id=t x=20 y=20 transform="rotate(10 45 45)"')),
    svg_root_opacity: svg(shape(), "opacity: 0.5"),
    svg_root: svg(shape("x=20 y=20")).replace("<svg", "<svg id=t"),
    svg_root_empty: svg("").replace("<svg", "<svg id=t"),

    // What covers it.
    covered: all(target() + over()),
    covered_wholly: all(target() + box(0, 0, 200, 150)),
    beside: all(target() + beside()),
    touching: all(target() + box(70, 20, 50, 50)),
    nearly_touching: all(target() + box(69.9, 20, 50, 50)),
    below: all(over() + target()),
    below_by_index: all(target() + over("z-index: -1")),
    above_by_index: all(over("z-index: 1") + target()),
    static_after: all(target() + `<div style="width: 100px; height: 100px"></div>`),
    static_over_static: all(`<div id=t style="width: 50px; height: 50px"></div>
      <div style="width: 50px; height: 50px; margin-top: -20px"></div>`),
    float_over_static: all(`<div style="width: 50px; height: 50px; float: left"></div>
      <div id=t style="width: 80px; height: 50px"></div>`),
    around_static: all(`<div id=t style="width: 50px; height: 50px"></div>`, "width: 100px; height: 100px"),
    by_text: all(`<div id=t style="width: 50px; height: 50px"></div>
      <div style="width: 0; height: 0; margin-top: -40px; font-size: 20px">x</div>`),
    by_a_child: target("", `<div style="width: 50px; height: 20px"></div>`),
    by_a_positioned_child: target("", box(5, 5, 10, 10)),
    by_a_positioned_child_of_a_context: target("z-index: 0", box(5, 5, 10, 10)),
    by_a_child_of_a_static: all(`<div id=t style="width: 50px; height: 50px">${box(5, 5, 10, 10)}</div>`),
    by_text_in_it: target("", "text"),
    by_hidden: all(target() + over("visibility: hidden")),
    by_a_child_of_hidden: all(target() + over("visibility: hidden", box(0, 0, 9, 9, "visibility: visible"))),
    by_no_box: all(target() + over("display: none")),
    by_opacity_0: all(target() + over("opacity: 0")),
    by_opacity: all(target() + over("opacity: 0.01")),
    by_a_child_of_opacity_0: all(target() + over("opacity: 0", box(0, 0, 9, 9))),
    by_opacity_0_around: all(target() + all(over(), "opacity: 0")),
    by_filter_opacity_0: all(target() + over("filter: opacity(0)")),
    by_no_pointer_events: all(target() + over("pointer-events: none")),
    by_inert: all(target() + `<div inert>${over()}</div>`),
    by_a_round_corner: all(target() + box(60, 60, 100, 100, "border-radius: 50%")),
    by_what_is_clipped: all(target() + over("clip-path: inset(25px 0 0 25px)")),
    by_what_is_masked: all(target() + over("mask-image: linear-gradient(transparent, transparent)")),
    by_overflow: all(target() + beside("", box(-40, 0, 40, 40))),
    by_static_overflow: all(target() + beside("", `<div style="width: 50px; height: 20px; margin-left: -40px"></div>`)),
    by_clipped_overflow: all(target() + beside("overflow: hidden", box(-40, 0, 40, 40))),
    by_clipped_static_overflow: all(
      target() + beside("overflow: clip", `<div style="width: 50px; height: 20px; margin-left: -40px"></div>`),
    ),
    by_clipped_overflow_of_a_transformed: all(
      target() + beside("overflow: hidden; transform: translate(0)", box(-40, 0, 40, 40)),
    ),
    by_clipped_overflow_in_a_transformed: all(
      target() + beside("transform: translate(0)", box(0, 0, 50, 50, "overflow: hidden", box(-40, 0, 40, 40))),
    ),
    by_a_child_of_a_positioned_child: target("", box(5, 5, 10, 10, "", `<div style="height: 10px"></div>`)),
    by_what_is_clipped_away_from_it: all(target() + over("clip-path: inset(0 0 0 35px)")),
    by_a_transformed_that_is_clipped_away: all(
      target() + over("transform: translate(0); clip-path: inset(0 0 0 35px)"),
    ),
    by_a_corner_that_is_clipped: all(target() + over("clip-path: polygon(100% 0, 100% 100%, 0 100%)")),
    by_static_clip: all(
      target() +
        beside("", `<div style="overflow: hidden; width: 50px; height: 50px">
          <div style="position: relative; width: 50px; height: 20px; margin-left: -40px"></div></div>`),
    ),
    by_static_clip_of_static: all(
      target() +
        beside("", `<div style="overflow: hidden; width: 50px; height: 50px">
          <div style="width: 50px; height: 20px; margin-left: -40px"></div></div>`),
    ),
    where_it_is_clipped: all(
      `<div style="position: absolute; left: 0; top: 0; width: 200px; height: 40px;
        overflow: hidden">${target()}</div>` +
        box(20, 50, 50, 50),
    ),
    where_it_is_scrolled_out: all(
      `<div style="position: absolute; left: 0; top: 0; width: 200px; height: 40px; overflow: scroll;
        scrollbar-width: none">${target()}</div>` + box(20, 50, 50, 50),
    ),
    where_the_window_ends: all(box(-25, 20, 50, 50, "", "", "t") + box(-25, 20, 20, 50)),
    by_an_image: all(target() + `<img src="${gif}" style="position: absolute; left: 40px; top: 40px">`),
    by_a_row: all(
      target() + `<table style="position: absolute; left: 60px; top: 20px; border-spacing: 20px"><tr><td></table>`,
    ),
    by_a_cell_only: all(
      target() +
        `<table style="position: absolute; left: 90px; top: 20px; border-spacing: 0"><tr><td style="width: 20px;
          height: 20px; box-shadow: -30px 0 red"></table>`,
    ),

    // What a box paints outside of itself, 20 pixels from the target.
    shadow: all(target() + beside("box-shadow: -25px 0 red")),
    shadow_short: all(target() + beside("box-shadow: -15px 0 red")),
    shadow_blurred: all(target() + beside("box-shadow: 0 0 25px red")),
    shadow_blurred_short: all(target() + beside("box-shadow: 0 0 15px red")),
    shadow_spread: all(target() + beside("box-shadow: 0 0 0 25px red")),
    shadow_inside: all(target() + beside("box-shadow: inset -25px 0 red")),
    shadow_transparent: all(target() + beside("box-shadow: -25px 0 transparent")),
    outline: all(target() + beside("outline: 25px solid red")),
    outline_short: all(target() + beside("outline: 15px solid red")),
    outline_offset: all(target() + beside("outline: 15px solid red; outline-offset: 10px")),
    outline_inside: all(target() + beside("outline: 25px solid red; outline-offset: -10px")),
    outline_none: all(target() + beside("outline: 25px none red")),
    outline_transparent: all(target() + beside("outline: 25px solid transparent")),
    border_image: all(
      target() + beside("border: 1px solid; border-image: linear-gradient(red, blue) 1 / 1px / 25px stretch"),
    ),
    // Of less than a pixel for each of the border's.
    border_image_far_from_a_thick_border: all(
      target() +
        box(71, 20, 0, 0, "border: 200px solid; border-image: linear-gradient(red, red) 1 / 1 / 0.01 stretch"),
    ),
    border_image_none: all(target() + beside("border: 1px solid; border-image: none 1 / 1px / 25px stretch")),
    text_shadow: all(target() + beside("font-size: 20px; text-shadow: -40px 0 red", "x")),
    text_shadow_short: all(target() + beside("font-size: 20px; text-shadow: -10px 0 red", "x")),
    text_stroke: all(target() + beside("font-size: 20px; -webkit-text-stroke: 60px red", "x")),
    reflection: all(target() + beside("-webkit-box-reflect: left 10px")),
    shadow_around_clip: all(target() + beside("box-shadow: -25px 0 red; overflow: hidden")),
    shadow_of_a_child: all(target() + beside("", box(0, 0, 10, 10, "box-shadow: -25px 0 red"))),
    shadow_of_an_inline: all(target() + beside("", `<span style="box-shadow: -25px 0 red">x</span>`)),
    shadow_of_its_own: target("box-shadow: 10px 0 red"),
    drop_shadow: all(target() + beside("filter: drop-shadow(-25px 0 red)")),
    drop_shadow_short: all(target() + beside("filter: drop-shadow(-15px 0 red)")),
    drop_shadow_blurred: all(target() + beside("filter: drop-shadow(0 0 10px red)")),
    drop_shadow_around: all(target() + all(beside(), "filter: drop-shadow(-25px 0 red)")),
    blur: all(target() + beside("filter: blur(10px)")),
    blur_short: all(target() + beside("filter: blur(5px)")),
    blur_twice: all(target() + beside("filter: blur(5px) blur(5px)")),
    grayscale: all(target() + beside("filter: grayscale(1)")),
    filter_offset: all(filters(`<feOffset dx=-25 />`, wide) + target() + beside("filter: url(#f)")),
    filter_offset_in_its_region: all(filters(`<feOffset dx=-25 />`) + target() + beside("filter: url(#f)")),
    filter_offset_away: all(filters(`<feOffset dx=60 />`, wide) + target() + over("filter: url(#f)")),
    filter_blur: all(filters(`<feGaussianBlur stdDeviation=10 />`, wide) + target() + beside("filter: url(#f)")),
    filter_flood: all(filters(`<feFlood />`, wide) + target() + beside("filter: url(#f)")),
    filter_flood_in_its_region: all(filters(`<feFlood />`) + target() + beside("filter: url(#f)")),
    filter_morphology: all(
      filters(`<feMorphology operator=dilate radius=25 />`, wide) + target() + beside("filter: url(#f)"),
    ),
    filter_drop_shadow: all(
      filters(`<feDropShadow dx=-25 dy=0 stdDeviation=0 />`, wide) + target() + beside("filter: url(#f)"),
    ),
    filter_merge: all(
      filters(
        `<feOffset dx=-25 result=a /><feMerge><feMergeNode in=a /><feMergeNode in=SourceGraphic /></feMerge>`,
        wide,
      ) +
        target() +
        beside("filter: url(#f)"),
    ),
    filter_color: all(filters(`<feColorMatrix />`, wide) + target() + beside("filter: url(#f)")),
    filter_tile: all(filters(`<feTile />`, wide) + target() + beside("filter: url(#f)")),
    filter_turbulence: all(filters(`<feTurbulence />`, wide) + target() + beside("filter: url(#f)")),
    filter_empty: all(filters("", wide) + target() + beside("filter: url(#f)")),
    // A filter that nothing comes of is none, but one that has no effects hides what is in an svg.
    filter_without_effect: all(filters("") + target("filter: url(#f)")),
    filter_without_effect_and_one: all(filters("") + target("filter: url(#f) grayscale(1)")),
    filter_of_no_width: all(filters("<feOffset />", "width=0") + target("filter: url(#f)")),
    filter_of_a_calculated_width: all(
      filters("<feOffset />", 'filterUnits=userSpaceOnUse width="calc(100% - 10px)" height=50') +
        target("filter: url(#f)"),
    ),
    filter_named_as_its_source: all(filters("<feOffset result=SourceGraphic />") + target("filter: url(#f)")),
    svg_filter_without_effect: filters("") + svg(shape('id=t x=20 y=20 filter="url(#f)"')),
    svg_filter_missing: svg(shape('id=t x=20 y=20 filter="url(#nothing)"')),
    // A <foreignObject> covers what is in it.
    svg_foreign_object_target: svg(foreign),
    svg_in_foreign_object: svg(`<foreignObject width=100 height=100>${target()}</foreignObject>`),
    svg_filter_around_without_effect: filters("") + svg(`<g filter="url(#f)">${foreign}</g>`),
    svg_filter_around_missing: svg(`<g filter="url(#nothing)">${foreign}</g>`),

    // SVG over an HTML target and over a shape.
    svg_over: all(target() + svg("", "")),
    svg_over_with_a_background: all(target() + svg("", "background: red; border: 5px solid; box-shadow: 0 0 9px red")),
    svg_over_with_a_shape: all(target() + svg(shape("x=40 y=40"))),
    svg_over_with_a_shape_beside: all(target() + svg(shape("x=90 y=20"))),
    svg_around: all(svg("", "") + target()),
    svg_shape_over: svg(shape() + shape("x=40 y=40")),
    svg_shape_beside: svg(shape() + shape("x=90 y=20")),
    svg_shape_without_paint: svg(shape() + shape("x=40 y=40 fill=none")),
    svg_shape_hidden: svg(shape() + shape("x=40 y=40 visibility=hidden")),
    svg_shape_without_events: svg(shape() + shape("x=40 y=40 pointer-events=none")),
    svg_shape_opacity_0: svg(shape() + shape("x=40 y=40 opacity=0")),
    svg_circle: svg(shape() + `<circle cx=100 cy=100 r=40 />`),
    svg_stroke: svg(shape() + shape("x=90 y=20 stroke=red stroke-width=50")),
    svg_stroke_none: svg(shape() + shape("x=90 y=20 stroke-width=50")),
    svg_group: svg(shape() + `<g><rect x=0 y=0 width=10 height=10 /><rect x=100 y=100 width=10 height=10 /></g>`),
    svg_group_around: svg(`<g>${shape()}<rect x=100 y=100 width=10 height=10 /></g>`),
    svg_clipped: svg(
      `<clipPath id=c><rect x=80 y=80 width=9 height=9 /></clipPath>` +
        shape() +
        shape('x=40 y=40 clip-path="url(#c)"'),
    ),
    svg_shape_shadow: svg(shape() + shape('x=90 y=20 style="filter: drop-shadow(-25px 0 red)"')),
    svg_shape_morphology_negative: all(
      filters(`<feMorphology operator=dilate radius="-25" />`, wide) +
        svg(shape() + shape('x=40 y=40 filter="url(#f)"')),
    ),
    svg_text: svg(shape() + `<text x=40 y=60 font-size=20>x</text>`),
    svg_text_shadow: svg(shape() + `<text x=90 y=40 font-size=20 style="text-shadow: -40px 0 red">x</text>`),
    svg_image: svg(shape() + `<image x=40 y=40 width=50 height=50 href="${gif}" />`),
    svg_foreign_object: svg(shape() + `<foreignObject x=40 y=40 width=50 height=50></foreignObject>`),
    svg_foreign_object_with_shadow: svg(
      shape() +
        `<foreignObject x=90 y=20 width=50 height=50 style="overflow: visible"><div style="height: 50px;
          filter: drop-shadow(-25px 0 red)"></div></foreignObject>`,
    ),
    svg_inner: svg(shape() + `<svg x=40 y=40 width=50 height=50>${shape("")}</svg>`),
    svg_inner_beside: svg(shape() + `<svg x=90 y=20 width=50 height=50>${shape("")}</svg>`),
    svg_inner_cuts_off: svg(shape() + `<svg x=90 y=20 width=50 height=50>${shape("x=-60")}</svg>`),
    svg_inner_shadow: svg(
      shape() + `<svg x=90 y=20 width=50 height=50 style="filter: drop-shadow(-25px 0 red)">${shape("")}</svg>`,
    ),

    // What covers the bounds of a turned box only, in its space or in the page's.
    turned_beside: all(target() + beside("transform: rotate(45deg)")),
    turned_over: all(target() + box(75, 20, 50, 50, "transform: rotate(45deg)")),
    svg_shape_turned_beside: svg(shape() + shape('x=90 y=20 transform="rotate(45 115 45)"')),

    // Two columns of 60 by 50 pixels below the target, and above it a box in both, one in a box that is in both, and
    // one in the second alone.
    column_covers: all(columns(tall) + box(65, 5, 20, 20, "", "", "t")),
    column_covers_below: all(columns(tall) + box(5, 55, 20, 20, "", "", "t")),
    column_beside: all(columns(tall) + box(125, 5, 20, 20, "", "", "t")),
    column_covers_in_box: all(columns(cut("clip")) + box(65, 5, 20, 20, "", "", "t")),
    column_in_unbroken_box: all(columns(cut("hidden")) + box(65, 5, 20, 20, "", "", "t")),
    column_covers_clipped: all(
      columns(`<div style="height: 50px"></div><div style="${above}; height: 50px; clip-path: inset(20px)"></div>`) +
        box(75, 15, 10, 10, "", "", "t"),
    ),
    column_clipped: all(
      columns(`<div style="height: 50px"></div><div style="${above}; height: 50px; clip-path: inset(20px)"></div>`) +
        box(62, 2, 10, 10, "", "", "t"),
    ),

    // An inline target, whose descendants count as its own.
    inline: all(`<span id=t>text</span>`),
    inline_with_child: all(`<span id=t>text<b>child</b></span>`),
    inline_with_box: all(`<span id=t>text<img src="${gif}" width=20 height=20></span>`),
    inline_covered: all(`<span id=t>text</span>` + box(0, 0, 9, 9)),
    inline_before_text: all(`<span id=t>text</span><span>next</span>`),
    inline_in_lines: all(`first <span id=t>one<br>two</span> last`),
    inline_whole_lines: all(`<span id=t>one<br>two</span>`),
    block_with_inline: `<div id=t><span>text</span></div>`,

    // Depth.
    in_front: all(target() + over("transform: translateZ(10px)"), "transform-style: preserve-3d"),
    behind: all(target() + over("transform: translateZ(-10px)"), "transform-style: preserve-3d"),
    before_and_in_front: all(over("transform: translateZ(10px)") + target(), "transform-style: preserve-3d"),
    partly_in_front: all(
      target() + over("transform: translateZ(-10px) rotateY(45deg)"),
      "transform-style: preserve-3d",
    ),
    behind_and_turned: all(
      target() + over("transform: translateZ(-30px) rotateY(45deg)"),
      "transform-style: preserve-3d",
    ),
    flat: all(target() + over("transform: translateZ(-10px)")),
    seen_from_behind: all(target() + over("transform: rotateY(180deg); backface-visibility: hidden")),
    turned_off_it: all(target() + box(50, 50, 100, 20, "transform: rotate(-45deg)")),
    turned_over_it: all(target() + box(45, 45, 100, 20, "transform: rotate(-45deg)")),
  };

  // The first entry of an observer of the element with the id t in `root`.
  const firstOf = async (root, options = track) => {
    const window = root.ownerDocument.defaultView;
    const heard = [];
    const observer = new window.IntersectionObserver((entries) => heard.push(...entries), options);
    observer.observe(root.id === "t" ? root : root.querySelector("#t"));
    for (let i = 0; i < 3; ++i) await frame();
    observer.disconnect();
    return heard.map((entry) => [entry.isIntersecting, entry.isVisible]).flat();
  };
  const isWhole = !globalThis.onlyByScale;
  const results = isWhole
    ? { first: {}, options: {}, changes: {}, inner: {}, frames: {}, places: {} }
    : { inner: {}, places: {} };
  for (const [name, html] of Object.entries(isWhole ? first : {})) {
    const e = add(name.startsWith("svg_filter") ? all(html) : html);
    if (e.querySelector("img")) await e.querySelector("img").decode();
    results.first[name] = await firstOf(e);
    e.remove();
  }

  // The options.
  const options = [
    ["not_tracked", { delay: 100 }, target()],
    ["root", { ...track, root: document }, target()],
    ["threshold", { ...track, threshold: 1 }, target()],
    ["not_enough_shows", { ...track, threshold: 1 }, box(-25, 20, 50, 50, "", "", "t")],
    ["enough_shows", { ...track, threshold: 0.5 }, box(-25, 20, 50, 50, "", "", "t")],
    ["margin", { ...track, rootMargin: "4000px" }, box(20, 3000, 50, 50, "", "", "t")],
  ];
  for (const [name, init, html] of isWhole ? options : []) {
    const e = add(html);
    results.options[name] = await firstOf(e, init);
    e.remove();
  }

  // What an observer hears as the page changes, with no frame asked for by the page. Each step gives the entries that
  // came before the next one.
  const steps = async (html, list) => {
    const e = add(html);
    const byId = (id) => e.querySelector(`#${id}`);
    const heard = [];
    const observer = new IntersectionObserver((entries) => heard.push(...entries), track);
    observer.observe(byId("t"));
    await settled(110);
    const told = [heard.splice(0).map((entry) => entry.isVisible)];
    for (const step of list) {
      step(byId("o"), byId("t"), e);
      await settled(110);
      told.push(heard.splice(0).map((entry) => entry.isVisible));
    }
    observer.disconnect();
    e.remove();
    return told;
  };
  const style = (name, ...values) => values.map((value) => (o) => (o.style[name] = value));
  const both = all(target() + beside());
  const spacer = `<div style="height: 5000px"></div>`;
  const changes = {
    moves: () => steps(both, style("left", "40px", "30px", "90px")),
    shadow: () => steps(both, style("boxShadow", "-25px 0 red", "-25px 0 blue", "-15px 0 red", "0 0 0 25px red", "")),
    outline: () => steps(both, style("outline", "25px solid red", "15px solid red", "15px dotted red")),
    filter: () => steps(both, style("filter", "drop-shadow(-25px 0 red)", "blur(1px)", "blur(10px)", "")),
    opacity: () => steps(all(target() + over()), style("opacity", "0", "0.5", "0.4", "0")),
    visibility: () => steps(all(target() + over()), style("visibility", "hidden", "", "collapse")),
    transform: () => steps(both, style("transform", "translateX(-25px)", "translateX(-5px)", "scale(2)", "")),
    index: () => steps(all(target() + over()), style("zIndex", "-1", "1")),
    clip: () => steps(all(target() + over()), style("clipPath", "inset(25px)", "")),
    of_its_own: () =>
      steps(both, [
        (o, t) => (t.style.opacity = "0.5"),
        (o, t) => (t.style.opacity = ""),
        (o, t) => (t.style.transform = "scale(0.5)"),
        (o, t) => (t.style.transform = "scale(2)"),
        (o, t) => (t.style.filter = "blur(1px)"),
        (o, t) => (t.style.cssText = "display: none"),
      ]),
    around: () =>
      steps(both, [
        (o, t, e) => (e.style.opacity = "0.5"),
        (o, t, e) => (e.style.opacity = "0.6"),
        (o, t, e) => (e.style.opacity = "1"),
        (o, t, e) => (e.style.filter = "blur(1px)"),
        (o, t, e) => (e.style.filter = "none"),
      ]),
    comes_and_goes: () =>
      steps(both, [
        (o, t, e) => e.append(add(over())),
        (o, t, e) => e.lastChild.remove(),
        (o, t, e) => (e.lastChild.innerHTML = box(-40, 0, 40, 40)),
        (o, t, e) => (e.lastChild.textContent = ""),
      ]),
    scrolls: () =>
      steps(all(spacer + target("top: 60px") + `<div id=o style="position: fixed; left: 20px; top: 0; width: 50px;
        height: 20px"></div>`), [
        () => scrollTo(0, 50),
        () => scrollTo(0, 60),
        () => scrollTo(0, 200),
        () => scrollTo(0, 0),
      ]),
    scrolls_inside: () =>
      steps(all(`<div id=o style="position: absolute; left: 0; top: 0; width: 200px; height: 120px; overflow: scroll;
        scrollbar-width: none"><div style="height: 500px"></div>${target("top: 60px")}</div>` + box(20, 0, 50, 20)), [
        (o) => (o.scrollTop = 30),
        (o) => (o.scrollTop = 45),
        (o) => (o.scrollTop = 200),
        (o) => (o.scrollTop = 0),
      ]),
    animation: () =>
      steps(both, [
        (o) => o.animate({ transform: ["none", "translateX(-40px)"] }, { duration: 60, fill: "forwards" }),
        (o) => o.getAnimations()[0].cancel(),
        (o) => o.animate({ opacity: [1, 0] }, { duration: 60, fill: "forwards" }),
        (o) => o.getAnimations()[0].cancel(),
        // One that no compositor runs.
        (o) => o.animate({ left: ["90px", "40px"] }, { duration: 60, fill: "forwards" }),
        (o) => o.getAnimations()[0].cancel(),
      ]),
    colors: () => steps(both, style("background", "red", "")),
  };
  for (const [name, run] of Object.entries(isWhole ? changes : {})) results.changes[name] = await run();
  document.scrollingElement.scrollTop = 0;

  // How soon an observer hears of a change with its delay: within it, a change that is undone is never told.
  const delays = async () => {
    const e = add(both);
    const o = e.querySelector("#o");
    const heard = [];
    const observer = new IntersectionObserver((entries) => heard.push(...entries), { ...track, delay: 1000 });
    observer.observe(e.querySelector("#t"));
    while (!heard.length) await wait(5);
    o.style.left = "40px";
    await wait(60);
    o.style.left = "90px";
    await settled(1000);
    const undone = heard.length;
    o.style.left = "40px";
    while (heard.length === undone) await wait(5);
    o.style.left = "90px";
    await settled(1000);
    observer.disconnect();
    e.remove();
    const areApart = heard.slice(1).every((entry, i) => entry.time - heard[i].time >= 999);
    return [undone, heard.map((entry) => entry.isVisible), areApart];
  };
  if (isWhole) results.delays = await delays();

  // A target in a frame of this origin.
  const inFrame = async (content, frameStyle = "", around = "", after = "") => {
    const e = add(all(`<iframe id=f style="position: absolute; left: 10px; top: 10px; width: 150px; height: 100px;
      border: 0; ${frameStyle}"></iframe>` + after, around));
    const iframe = e.querySelector("iframe");
    const loaded = new Promise((resolve) => (iframe.onload = resolve));
    iframe.srcdoc = `<!doctype html><style>html { overflow: hidden }</style><body style="margin: 0">${content}`;
    await loaded;
    const told = await firstOf(iframe.contentDocument.body);
    e.remove();
    return told;
  };
  for (const [name, args] of Object.entries({
    plain: [target()],
    between_pixels: [target(), "left: 10.4px; top: 10.6px"],
    covered_inside: [all(target() + over())],
    touching_inside: [all(target() + box(70, 20, 50, 50))],
    nearly_touching_inside: [all(target() + box(70, 20, 50, 50)), "left: 10.4px"],
    covered: [target(), "", "", box(60, 60, 50, 50)],
    covered_elsewhere: [target(), "", "", box(120, 80, 50, 50)],
    touching: [target(), "", "", box(80, 30, 50, 50)],
    touching_between_pixels: [target(), "left: 10.4px", "", box(80, 30, 50, 50)],
    opacity: [target(), "opacity: 0.5"],
    opacity_around: [target(), "", "opacity: 0.5"],
    enlarged: [target(), "transform: scale(1.25)"],
    reduced: [target(), "transform: scale(0.5)"],
    clipped: [target(), "", "position: absolute; width: 60px; height: 150px; overflow: hidden"],
    round: [target(), "border-radius: 50px"],
    hidden: [target(), "visibility: hidden"],
    shadow_from_outside: [target(), "", "", box(100, 30, 50, 50, "box-shadow: -25px 0 red")],
  })) {
    results.inner[name] = await inFrame(...args);
  }

  // A target in a frame of another site. It gets what to show and to observe, and tells each entry as it comes.
  const FRAME = `http://localhost:${location.port}/frame`;
  const other = async (content, options, frameStyle = "", around = "", after = "", list = [], nested = false) => {
    const e = add(all(`<iframe id=f src="${FRAME}${nested ? "?nested" : ""}" style="position: absolute; left: 10px;
      top: 10px; width: 150px; height: 100px; border: 0; ${frameStyle}"></iframe>` + after, around));
    const iframe = e.querySelector("iframe");
    let heard = [];
    let ready;
    const isReady = new Promise((resolve) => (ready = resolve));
    const listener = ({ data }) => (data === "ready" ? ready() : heard.push(data));
    addEventListener("message", listener);
    await isReady;
    // Until the frame has heard which part of it shows, an observer in it hears that nothing does.
    await wait(100);
    iframe.contentWindow.postMessage({ content, options }, "*");
    await settled(250);
    const told = [heard];
    for (const step of list) {
      heard = [];
      step(iframe, e);
      await settled(250);
      told.push(heard);
    }
    removeEventListener("message", listener);
    e.remove();
    return told;
  };
  const seen = (told) => told.map((heard) => heard.map(({ visible }) => visible));
  const act = (name, ...values) => values.map((value) => (iframe) => (iframe.style[name] = value));
  const frames = {
    plain: [target()],
    covered_inside: [all(target() + over())],
    covered: [target(), "", "", box(60, 60, 50, 50)],
    covered_elsewhere: [target(), "", "", box(120, 80, 50, 50)],
    beside: [target(), "", "", box(160, 10, 50, 50)],
    beside_between_pixels: [target(), "left: 10.4px", "", box(160, 10, 50, 50)],
    covered_where_rounded: [target(), "width: 100.6px", "", box(110.8, 10, 20, 20)],
    border: [target(), "border: 20px solid", "", box(180, 10, 50, 50)],
    border_covered: [target(), "border: 20px solid", "", box(190, 10, 50, 50)],
    padding_covered: [target(), "padding: 20px", "", box(190, 10, 50, 50)],
    opacity: [target(), "opacity: 0.5"],
    enlarged: [target(), "transform: scale(1.25)"],
    reduced: [target(), "transform: scale(0.5)"],
    clipped: [target(), "", "position: absolute; width: 60px; height: 150px; overflow: hidden"],
    covered_where_clipped: [
      target(), "", "position: absolute; width: 60px; height: 150px; overflow: hidden", box(100, 10, 20, 20),
    ],
    partly_out: [target(), "left: -100px"],
    target_out: [target(), "left: -100px", "", "", act("left", "10px", "-200px", "10px")],
    comes_and_goes: [
      target(), "", "", "",
      [
        ...act("opacity", "0.5", ""),
        (iframe, e) => e.append(add(box(60, 60, 50, 50))),
        (iframe, e) => e.lastChild.remove(),
      ],
    ],
    nested: [target(), "", "", "", act("opacity", "0.5", ""), true],
    with_a_root: [
      box(0, 0, 100, 90, "overflow: hidden", target(), "r"), "", "", "",
      [(iframe, e) => e.append(add(box(60, 60, 50, 50))), (iframe, e) => e.lastChild.remove()],
      false, { ...track, root: "r" },
    ],
  };
  for (const [name, args] of Object.entries(isWhole ? frames : {})) {
    const [content, frameStyle, around, after, list, nested, options = track] = args;
    results.frames[name] = seen(await other(content, options, frameStyle, around, after, list, nested));
  }

  // What shows of a frame of another site, without trackVisibility: the target fills the frame's viewport.
  const steps10 = [...Array(11).keys()].map((i) => i / 10);
  const whole = box(0, 0, 150, 100, "", "", "t");
  for (const [name, args] of Object.entries({
    plain: [""],
    between_pixels: ["left: 10.4px; top: 10.6px"],
    out_on_the_left: ["left: -30.3px"],
    out_at_the_top: ["top: -30.7px"],
    moves: ["", "", act("left", "-30.3px", "-30.4px", "-40px", "-150px", "-149.7px")],
    clipped: ["", "position: absolute; width: 60.5px; height: 50.3px; overflow: hidden"],
    border: ["border: 5px solid", "position: absolute; width: 60.5px; height: 50.3px; overflow: hidden"],
    padding: ["padding: 5.5px", "position: absolute; width: 60.5px; height: 50.3px; overflow: hidden"],
    enlarged: ["transform-origin: 0 0; transform: scale(1.3); left: -30.3px"],
    reduced: ["transform-origin: 0 0; transform: scale(0.7); left: -30.3px"],
    turned: ["transform: rotate(30deg); left: -30px"],
    turned_y: ["transform: rotateY(60deg); left: -60.3px"],
    turned_away: ["transform: rotateY(90deg)"],
    empty: ["width: 0"],
    below: ["top: 3000px"],
    no_box: ["", "", act("display", "none", "")],
    scrolls: ["", "position: absolute; width: 200px; height: 80px; overflow: scroll; scrollbar-width: none", [
      (iframe) => (iframe.parentNode.scrollTop = 20.5),
    ]],
  })) {
    const [frameStyle, around, list] = args;
    results.places[name] = (await other(whole, { threshold: steps10 }, frameStyle, around, "", list)).map((heard) =>
      heard.map(({ shown, ratio, is, bounds, size }) => [shown, ratio, is, bounds, size]),
    );
  }

  // A scroll margin counts where the frame may ask for the root's bounds. In one of the page's site within the other,
  // Chrome takes what shows in the last scroller for a place in the page, less its scroll offset once more.
  const scroller = (content, style, id = "") => `<div id="${id}" style="position: absolute; left: 20px; top: 10px;
    width: 100px; height: 60px; overflow: scroll; scrollbar-width: none; ${style}">${content}
    <div style="height: 300px"></div></div>`;
  const low = scroller(box(10, 100, 50, 20, "", "", "t"), "", "s");
  const two = scroller(
    scroller(box(10, 20, 50, 20, "", "", "t")), "left: 5px; top: 5px; width: 140px; height: 80px", "s",
  );
  for (const [name, [content, scrollMargin, nested, ...offsets]] of Object.entries({
    margin: [low, "50px", false, 20, 80, 100, 160, 0],
    margin_nested: [low, "50px", true, 20, 80, 100, 160, 0],
    margin_nested_of_0: [low, "0px", true, 20, 80, 100, 160, 0],
    margin_nested_of_two: [two, "50px", true, 45, 60, 0],
  })) {
    const list = offsets.map((scrollTop) => (iframe) => iframe.contentWindow.postMessage({ scrollTop }, "*"));
    const options = { threshold: steps10, scrollMargin };
    results.places[name] = (await other(content, options, "", "", "", list, nested)).map((heard) =>
      heard.map(({ shown, ratio, is }) => [shown, ratio, is]),
    );
  }

  // One observer of a frame of the page's site within the other, with a target there and one in the page: the window
  // of each is its root.
  const [both_windows] = await other(whole, { also: "p" }, "", "", box(200, 0, 10, 10, "", "", "p"), [], true);
  results.places.both_windows = both_windows.map(({ id, is, isWindow }) => [id, is, isWindow]).sort();
  return JSON.stringify(results);
})()
