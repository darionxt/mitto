// What the entries of a paint say, each case in a frame of its own, which has its own first and largest paint. $FONT is
// a font whose A is as wide as the font size and draws nothing outside its box, so that a text's size is known.
(async () => {
  const frames = async (count) => {
    for (let i = 0; i < count; ++i) await new Promise(requestAnimationFrame);
  };
  const pause = (time) => new Promise((resolve) => setTimeout(resolve, time));
  // An image of a size and a number of bytes, which decide whether it can be the largest paint.
  const svgWith = (attributes, bytes = 300) => {
    const [start, end] = [`<svg xmlns='http://www.w3.org/2000/svg' ${attributes}>`, "</svg>"];
    const text = `${start}<!--${"x".repeat(bytes - start.length - end.length - 7)}-->${end}`;
    return `data:image/svg+xml,${encodeURIComponent(text).replaceAll("'", "%27")}`;
  };
  const svg = (width, height, bytes) => svgWith(`width='${width}' height='${height}'`, bytes);
  const rect = ({ x, y, width, height }) => [x, y, width, height].map((value) => Math.round(value * 100) / 100);
  const kinds = {
    first: ["paint", (heard) => heard.map(({ name }) => ({ "first-paint": "FP", "first-contentful-paint": "FCP" })[name]).join(" ")],
    largest: ["largest-contentful-paint", (heard) =>
      heard.map(({ element, size, url }) => [element ? element.id : null, size, ...(url ? ["image"] : [])])],
    element: ["element", (heard) => heard.map((entry) => [
      entry.name.replace("-paint", ""), entry.identifier, entry.element ? entry.element.id : null, rect(entry.intersectionRect),
      ...(entry.url ? [entry.naturalWidth, entry.naturalHeight] : [])])],
  };
  const settled = async (doc) => {
    await frames(2);
    for (let i = 0; i < 100 && [...doc.images].some((image) => !image.complete); ++i) await pause(20);
    await frames(3);
    await pause(100);
    await frames(2);
  };
  const opened = async () => {
    const frame = document.createElement("iframe");
    frame.style.cssText = "position: absolute; top: 0; left: 0; width: 200px; height: 150px; border: 0";
    frame.srcdoc = `<!doctype html><style>@font-face { font-family: T; src: url(data:font/ttf;base64,$FONT) }
      body, p { margin: 0 } body { font: 20px/1 T }</style><body>`;
    document.body.append(frame);
    await new Promise((resolve) => (frame.onload = resolve));
    await frame.contentDocument.fonts.load("20px T", "A");
    return frame;
  };
  const run = async (kind, content, ...acts) => {
    const frame = await opened();
    const { contentWindow: view, contentDocument: doc } = frame;
    const [type, told] = kinds[kind];
    const heard = [];
    new view.PerformanceObserver((list) => heard.push(...list.getEntries())).observe({ type });
    const stages = [];
    for (const act of [() => { doc.body.innerHTML = content; }, ...acts]) {
      await act((id) => doc.getElementById(id), doc, frame);
      await settled(doc);
      stages.push(told(heard.splice(0)));
    }
    frame.remove();
    return acts.length ? stages : stages[0];
  };
  const results = {};
  const cases = async (kind, all) => {
    const names = Object.keys(all);
    const values = await Promise.all(names.map((name) => run(kind, ...[all[name]].flat())));
    results[kind] = Object.fromEntries(names.map((name, i) => [name, values[i]]));
  };
  const box = (style, content = "") => `<div id=d style="${style}">${content}</div>`;
  const small = (style, content = "") => box(`width: 9px; height: 9px; ${style}`, content);
  const text = (style = "", content = "AAAA") => `<p id=t style="${style}">${content}</p>`;
  const [tiny, png] = [10, 100].map((size) => `data:image/png;base64,${{ 10: "$PNG10", 100: "$PNG100" }[size]}`);
  const image = (width = 60, height = 50, src = svg(width, height), more = "") =>
    `<img id=i width=${width} height=${height} src="${src}" ${more}>`;
  const style = (rules) => (byId, doc) => doc.head.insertAdjacentHTML("beforeend", `<style>${rules}</style>`);
  // An image `left` from the start of what a box, itself off its frame's corner unless `at` says so, scrolls sideways.
  const scrolls = (overflow, left = 100, at = "margin-left: 9px") => box(
    `width: 60px; height: 50px; scrollbar-width: none; ${overflow}; ${at}`,
    `<div style="width: 300px; padding-left: ${left}px">${image(60, 50, svg(60, 50), "style='display: block'")}</div>`);
  const scrolled = (...offsets) => offsets.map((offset) => (byId) => { byId("d").scrollLeft = offset; });

  await cases("first", {
    nothing: "", spaces: "<pre>   </pre>", transparent: small("background: transparent"),
    background: small("background: red"), white: small("background: white"), border: small("border: 1px solid"),
    outline: small("outline: 1px solid"), shadow: small("box-shadow: 0 0 9px red"), rule: "<hr>",
    of_the_body: ["", style("body { background: red }")], white_of_the_body: ["", style("body { background: white }")],
    text: text(), transparent_text: text("color: transparent"), hidden_text: text("visibility: hidden"),
    text_at_opacity_0: [text("opacity: 0"), (byId) => { byId("t").style.opacity = 1; }],
    text_below: text("margin-top: 600px"), text_far_below: text("margin-top: 5000px"),
    text_before_the_start: text("position: absolute; left: -300px"),
    text_clipped: box("height: 0; overflow: hidden", text()), text_clipped_by_clip: box("height: 0; overflow: clip", text()),
    text_scaled_to_nothing: text("transform: scale(0)"),
    image: image(), broken_image: image(60, 50, "data:image/png,x"), broken_image_with_text: image(60, 50, "data:image/png,x", "alt=A"),
    background_image: box(`width: 60px; height: 50px; background: url('${svg(60, 50)}')`),
    gradient: small("background: linear-gradient(red, blue)"),
    border_image: small(`border: 5px solid transparent; border-image: url('${svg(60, 50)}') 5`),
    mask_image: small(`background: red; mask-image: url('${svg(60, 50)}')`), mask_alone: small(`mask-image: url('${svg(60, 50)}')`),
    svg_empty: "<svg></svg>", svg_shape: "<svg><rect width=9 height=9 /></svg>", svg_text: "<svg><text y=20>A</text></svg>",
    svg_shape_without_paint: "<svg><rect width=9 height=9 fill=none /></svg>",
    svg_image: `<svg><image width=60 height=50 href="${svg(60, 50)}" /></svg>`,
    input: "<input>", input_with_text: "<input value=A>", input_with_placeholder: "<input placeholder=A>",
    checkbox: "<input type=checkbox>", button: "<button></button>", button_with_text: "<button>A</button>",
    text_area: "<textarea></textarea>", select: "<select><option>A</select>", empty_select: "<select></select>",
    disc: "<ul><li></ul>", decimal: "<ol><li></ol>", video: "<video width=9 height=9></video>",
    before: ["<p id=t></p>", style("p::before { content: 'A' }")], empty_before: ["<p id=t></p>", style("p::before { content: '' }")],
    frame_with_text: "<iframe style='border: 0' srcdoc=A></iframe>",
    small_svg: "<svg width=9 height=9></svg>", small_frame_with_text: "<iframe style='border: 0' width=9 height=9 srcdoc=A></iframe>",
    scrolls_one_way: box("width: 300px; height: 9px"), scrolls_both_ways: box("width: 300px; height: 300px"),
    text_in_opacity_0: box("opacity: 0", text("opacity: 1")), background_at_opacity_0: small("background: red; opacity: 0"),
    text_at_filter_opacity_0: text("filter: opacity(0)"), text_clipped_to_nothing: text("position: absolute; clip: rect(0, 0, 0, 0)"),
    text_with_a_path_of_nothing: text("clip-path: inset(100%)"),
    text_for_readers: text("position: absolute; width: 1px; height: 1px; overflow: hidden; clip: rect(0, 0, 0, 0)"),
    text_in_one_pixel: text("position: absolute; width: 1px; height: 1px; overflow: hidden"),
    text_in_closed_details: `<details><summary style="display: none"></summary>${text()}</details>`,
    root_at_opacity_0: ["", async (byId, doc) => {
      doc.documentElement.style.opacity = 0;
      await frames(2);
      doc.body.innerHTML = text();
    }, (byId, doc) => { doc.documentElement.style.opacity = 1; }],
    column_rule: "<div style='columns: 2; column-rule: 1px solid; width: 60px; height: 9px'><p style='height: 18px'></p></div>",
    resizer: small("resize: both; overflow: auto"), corner: small("overflow: scroll"), one_bar: box("width: 30px; height: 30px; overflow-y: scroll"),
    collapsed_border: "<table style='border-collapse: collapse'><td style='border: 1px solid'></table>",
    empty_table: "<table><td></table>", field_set: "<fieldset></fieldset>", frame: "<iframe width=9 height=9></iframe>",
    progress: "<progress></progress>", range: "<input type=range>", file: "<input type=file>", color: "<input type=color>",
    date: "<input type=date>", hidden_input: "<input type=hidden value=A>", no_break_space: text("", "&nbsp;"),
    zero_width_space: text("", "&#8203;"), broken_background: small("background: url(data:image/png,x)"),
    background_without_size: box("background: red"), text_indented_away: text("text-indent: -9999px"),
    text_a_little_away: text("text-indent: -300px"), text_moved_away: text("transform: translateX(-300px)"),
    text_away_in_a_layer: text("position: absolute; left: -300px; will-change: transform"),
    text_in_a_scroller: box("width: 120px; height: 20px; overflow: auto", box("height: 100px") + text()),
    text_far_down_a_scroller: box("width: 120px; height: 20px; overflow: auto", box("height: 5000px") + text()),
    image_beside_in_a_scroller: scrolls("overflow-x: auto"), image_beside_in_a_box_that_hides: scrolls("overflow: hidden"),
    image_beside_in_a_box_that_hides_one_axis: scrolls("overflow-x: hidden"),
    background_image_of_a_span: `<span style="background: url('${svg(60, 50)}')"><b style="display: inline-block; width: 30px"></b></span>`,
    background_then_text: [small("background: red"), (byId, doc) => doc.body.insertAdjacentHTML("beforeend", text())],
    text_then_text: [text(), (byId, doc) => doc.body.insertAdjacentHTML("beforeend", text())],
    background_then_shape: [small("background: red"),
      (byId, doc) => doc.body.insertAdjacentHTML("beforeend", "<svg><rect width=9 height=9 /></svg>")],
    image_of_the_body: ["", style(`body { background: url('${svg(60, 50)}') }`)],
    image_of_the_body_without_size: ["", style(`body { background: url('${svg(60, 50)}') 0 0 / 0 0 }`)],
    image_that_fills_an_empty_body: ["", style(`body { background: url('${svg(60, 50)}') 0 0 / 100% 100% }`)],
    image_outside_the_window: ["", style(`body { background: url('${svg(60, 50)}') -100px 0 no-repeat }`)],
  });

  const adds = (content) => (byId, doc) => doc.body.insertAdjacentHTML("beforeend", content);
  const scroller = (image, more = "") => box(
    `width: 60px; height: 50px; overflow: auto; scrollbar-width: none; background: url('${image} local; ${more}`,
    "<div style='height: 200px'></div>");
  await cases("largest", {
    text: text(), two: "<p id=a>AA</p><p id=b>AAAA</p>", equal: "<p id=a>AA</p><p id=b>AA</p>",
    larger_later: [text("", "AA"), adds("<p id=u>AAAA</p>")], smaller_later: [text(), adds("<p id=u>AA</p>")],
    in_a_span: "<p id=t>AA<span id=s>AAA</span></p>",
    in_a_relative_span: "<p id=t>AA<span id=s style='position: relative'>AAA</span></p>",
    in_an_inline_block: "<p id=t>AA<span id=s style='display: inline-block'>AAA</span></p>",
    around_a_block: "<div id=t>AA<p id=p>A</p>AA</div>", two_lines: text("", "AA<br>AAAA"),
    at_the_edge: text("margin-left: 180px"), clipped: box("width: 30px; overflow: hidden", text()),
    scaled: text("transform: scale(2); transform-origin: 0 0"),
    rotated: text("position: absolute; left: 20px; top: 50px; transform: rotate(90deg)"), at_half_a_pixel: text("margin-left: 0.5px"),
    half_opacity: text("opacity: 0.5"), transparent: text("color: transparent"),
    transparent_with_shadow: text("color: transparent; text-shadow: 0 0 red"),
    transparent_fill: text("-webkit-text-fill-color: transparent"),
    transparent_with_a_fill: text("color: transparent; -webkit-text-fill-color: red"),
    below: [box("height: 300px") + text(), (byId, doc) => doc.defaultView.scrollTo(0, 300)],
    gone_and_back: [text(), (byId) => { byId("t").style.display = "none"; }, (byId) => { byId("t").style.display = "block"; }],
    changed: [text("", "AA"), (byId) => { byId("t").textContent = "AAAA"; }],
    larger_after_a_scroll: [text("", "AA") + box("height: 500px"), (byId, doc) => {
      doc.defaultView.scrollTo(0, 10);
      doc.body.insertAdjacentHTML("afterbegin", "<p id=u>AA<br>AAAA</p>");
    }],
    larger_in_view_after_a_scroll: [text("", "AA") + box("height: 500px"), (byId, doc) => {
      doc.defaultView.scrollTo(0, 10);
      doc.body.insertAdjacentHTML("beforeend", "<p id=u style='position: absolute; top: 40px'>AA<br>AAAA</p>");
    }],
    own_overflow: text("width: 30px; overflow: hidden; white-space: nowrap"),
    own_overflow_scrolled: ["", (byId, doc) => {
      doc.body.innerHTML = text("width: 30px; overflow: hidden; white-space: nowrap");
      byId("t").scrollLeft = 20;
    }],
    in_the_body: "AAAA", without_a_box: "<div id=t style='display: contents'>AAAA</div>", hidden_first: [text("visibility: hidden"),
      (byId) => { byId("t").style.visibility = "visible"; }],
    outside_marker: "<ul style=\"margin: 0; padding: 0 0 0 60px; list-style: 'AA'\"><li id=t>A</ul>",
    inside_marker: "<ul style=\"margin: 0; padding: 0; list-style: 'AA' inside\"><li id=t>A</ul>",
    button: "<button id=t style='font: inherit'>AAAA</button>", input: "<input id=t value=AAAA style='font: inherit'>",
    svg_text: "<svg width=100 height=50><text id=t y=20>AAAA</text></svg>", with_a_shadow: box("width: 100px; overflow: hidden", text("text-shadow: 40px 0 red")),
    in_a_low_line: text("line-height: 0.5; margin-top: 20px"), table_cell: "<table><td id=t>AAAA</table>",
    in_columns: text("columns: 2; column-gap: 0; width: 160px; height: 20px", "AA<br>AAA"),
    block_in_columns: box("columns: 2; column-gap: 0; width: 160px; height: 20px", text("", "AA<br>AAA")),
    root_at_opacity_0: ["", async (byId, doc) => {
      doc.documentElement.style.opacity = 0;
      await frames(2);
      doc.body.innerHTML = text();
    }, (byId, doc) => { doc.documentElement.style.opacity = 1; }],
    body_at_opacity_0: ["", async (byId, doc) => {
      doc.body.style.opacity = 0;
      await frames(2);
      doc.body.innerHTML = text();
    }, (byId, doc) => { doc.body.style.opacity = 1; }],
    in_a_shadow_tree: ["<div id=h></div>", (byId) => { byId("h").attachShadow({ mode: "open" }).innerHTML = text("margin: 0"); }],
    before: ["<div id=d></div>", style("#d::before { content: 'AAAA' }")],
    before_as_a_block: ["<div id=d></div>", style("#d::before { content: 'AAAA'; display: block }")],
    image: image(), image_with_just_enough_bytes: image(150, 140, svg(150, 140, 132)),
    image_with_too_few_bytes: image(150, 140, svg(150, 140, 131)), image_larger_than_it_is: image(100, 100, svg(10, 10)),
    image_smaller_than_it_is: image(50, 50, svg(100, 100)), image_as_large_as_a_text: image(40, 40) + text(),
    image_larger_than_a_text: image(41, 40) + text(), broken_image: image(60, 50, "data:image/png,x"),
    png: image(100, 100, png), png_larger_than_it_is: image(100, 100, tiny), png_smaller_than_it_is: image(50, 50, png),
    image_with_padding: image(60, 50, svg(60, 50), "style='padding: 10px; border: 1px solid'"),
    image_that_fits: image(100, 50, svg(60, 50), "style='object-fit: contain'"),
    image_that_covers: image(50, 50, svg(100, 50), "style='object-fit: cover'"),
    image_at_the_edge: image(60, 50, svg(60, 50), "style='margin-left: 170px'"),
    png_at_the_edge: image(100, 100, tiny, "style='margin-left: 150px'"),
    image_at_opacity_0: [image(60, 50, svg(60, 50), "style='opacity: 0'"), (byId) => { byId("i").style.opacity = 1; }],
    text_after_a_larger_image: [image(), (byId) => { byId("i").outerHTML = text(); }],
    image_scrolled_to: [box("height: 300px") + image(), (byId, doc) => doc.defaultView.scrollTo(0, 300)],
    image_scrolled_to_in_a_box: [
      box("width: 60px; height: 50px; overflow: auto; scrollbar-width: none", "<div style='height: 100px'></div>" + image()),
      (byId) => { byId("d").scrollTop = 100; }],
    image_beside_in_a_scroller: [scrolls("overflow-x: auto"), ...scrolled(10, 100)],
    image_beside_in_a_box_that_hides: [scrolls("overflow: hidden"), ...scrolled(10, 100)],
    image_beside_in_a_box_that_hides_one_axis: [scrolls("overflow-x: hidden"), ...scrolled(10, 100)],
    image_beside_that_shows_at_once: [scrolls("overflow-x: hidden"), ...scrolled(100)],
    image_that_a_box_scrolls_back_to: ["", (byId, doc) => {
      doc.body.innerHTML = scrolls("overflow-x: hidden", 0);
      byId("d").scrollLeft = 100;
    }, ...scrolled(0)],
    image_that_a_box_at_the_corner_scrolls_back_to: ["", (byId, doc) => {
      doc.body.innerHTML = scrolls("overflow-x: hidden", 0, "");
      byId("d").scrollLeft = 100;
    }, ...scrolled(0)],
    image_that_a_scroller_scrolls_back_to: ["", (byId, doc) => {
      doc.body.innerHTML = scrolls("overflow-x: auto", 0);
      byId("d").scrollLeft = 100;
    }, ...scrolled(0)],
    image_transformed_into_view: [
      image(60, 50, svg(60, 50), "style='transform: translateX(-100px)'"), (byId) => { byId("i").style.transform = "translateX(0)"; }],
    image_moved_into_view: [
      image(60, 50, svg(60, 50), "style='position: absolute; left: -100px'"), (byId) => { byId("i").style.left = 0; }],
    png_as_a_background: box(`width: 60px; height: 50px; background: url('${png}')`), png_tiles: box(`width: 60px; height: 50px; background: url('${tiny}')`),
    background: box(`width: 60px; height: 50px; background: url('${svg(60, 50)}')`),
    background_once: box(`width: 60px; height: 50px; background: url('${svg(30, 20)}') no-repeat`),
    background_partly_there: box(`width: 60px; height: 50px; background: url('${svg(30, 20)}') 40px 40px no-repeat`),
    background_that_covers: box(`width: 60px; height: 50px; background: url('${svg(100, 50)}') 0 0 / cover`),
    background_that_fits: box(`width: 60px; height: 50px; background: url('${svg(100, 50)}') 0 0 / contain no-repeat`),
    background_with_padding: box(`width: 60px; height: 50px; padding: 10px; background: url('${svg(60, 50)}') no-repeat`),
    background_under_a_border: box(`width: 60px; height: 50px; border: 10px solid #0008; background: url('${svg(60, 50)}')`),
    background_in_the_content: box(`width: 60px; height: 50px; padding: 10px; background: url('${svg(90, 90)}') content-box`),
    fixed_background: box(`width: 60px; height: 50px; background: url('${svg(200, 150)}') fixed`),
    two_backgrounds: box(`width: 60px; height: 50px; background: url('${svg(10, 10)}'), url('${svg(20, 20)}')`),
    background_of_a_span: `<span id=d style="padding: 10px 30px; background: url('${svg(60, 20)}') no-repeat"></span>`,
    background_of_a_tight_span: `<span id=d style="background: url('${svg(60, 20)}')"><b style="display: inline-block; width: 30px"></b></span>`,
    background_of_a_cell: `<table cellspacing=0 cellpadding=0><td id=d style="width: 60px; height: 50px; background: url('${svg(60, 50)}')"></table>`,
    local_background_that_covers: scroller(`${svg(100, 50)}') 0 0 / cover`),
    local_background_scrolled_to: [scroller(`${svg(30, 20)}') 0 100px no-repeat`), (byId) => { byId("d").scrollTop = 80; }],
    scaled_image: `<div style="transform: scale(2); transform-origin: 0 0">${image(40, 30)}</div>`,
    border_image: box(`width: 60px; height: 50px; border: 5px solid; border-image: url('${svg(60, 50)}') 5`),
    marker_image: `<ul style="margin: 0; padding: 0 0 0 60px; list-style-image: url('${svg(40, 30)}')"><li id=t>A</ul>`,
    tiles: box(`width: 60px; height: 50px; background: url('${svg(10, 10)}')`),
    of_the_body: ["", style(`body { height: 50px; background: url('${svg(60, 50)}') }`)],
    another_source: [image(), (byId) => { byId("i").width = 80; byId("i").src = svg(80, 50); }],
    source_that_comes_back: [image(40, 30, svg(60, 50)), (byId) => {
      Object.assign(byId("i"), { width: 50, height: 40, src: svg(70, 60) });
    }, (byId) => { Object.assign(byId("i"), { width: 60, height: 50, src: svg(60, 50) }); }],
    background_that_comes_back: [box(`width: 40px; height: 30px; background: url('${svg(60, 50)}')`), (byId) => {
      byId("d").style.cssText = `width: 50px; height: 40px; background: url('${svg(70, 60)}')`;
    }, (byId) => { byId("d").style.cssText = `width: 60px; height: 50px; background: url('${svg(60, 50)}')`; }],
    of_the_whole_window: ["", (byId, doc, frame) => {
      Object.assign(frame.style, { width: `${innerWidth}px`, height: `${innerHeight}px` });
      doc.body.innerHTML = image(innerWidth, innerHeight, svg(innerWidth, innerHeight, 9000), "style='display: block'");
    }],
    svg_image: `<svg width=100 height=100><image id=i width=60 height=50 href="${svg(60, 50)}" /></svg>`,
    input_image: `<input id=i type=image src="${svg(60, 50)}">`,
    before_with_an_image: ["<div id=d></div>", style(`#d::before { content: url('${svg(60, 50)}') }`)],
    poster: `<video id=v width=60 height=50 poster="${svg(60, 50)}"></video>`,
  });

  const timed = (style, content = "AAAA") => `<p id=t elementtiming=e style="${style}">${content}</p>`;
  const background = (...images) => `width: 60px; height: 50px; background: ${images.map((src) => `url('${src}')`).join()}`;
  await cases("element", {
    text: timed("width: 100px"), in_a_child: timed("").replace("p id", "div id").replace("AAAA</p>", "<p>AAAA</p></div>"),
    of_a_span: "<p>AA<span id=s elementtiming=e>A</span></p>", empty: "<p id=t elementtiming>AAAA</p>",
    clipped: box("width: 30px; overflow: hidden", timed("")), scaled: timed("transform: scale(2); transform-origin: 0 0"),
    below: [timed("margin-top: 300px"), (byId, doc) => doc.defaultView.scrollTo(0, 300)],
    at_opacity_0: [timed("opacity: 0"), (byId) => { byId("t").style.opacity = 1; }],
    named_later: [text(), (byId) => { byId("t").setAttribute("elementtiming", "e"); }],
    in_a_shadow_tree: ["<div id=h></div>", (byId) => { byId("h").attachShadow({ mode: "open" }).innerHTML = timed(""); }],
    button: "<button id=t elementtiming=e style='font: inherit'>AAAA</button>",
    input: "<input id=t elementtiming=e value=AAAA style='font: inherit'>",
    image: image(60, 50, svg(60, 50), "elementtiming=e"), png: image(60, 50, tiny, "elementtiming=e"),
    image_that_fits: image(100, 50, svg(60, 50), "elementtiming=e style='object-fit: contain'"),
    image_with_a_width_alone: image(60, 50, svgWith("width='30'"), "elementtiming=e"),
    image_with_a_ratio_alone: image(60, 50, svgWith("viewBox='0 0 6 5'"), "elementtiming=e"),
    image_below: [image(60, 50, svg(60, 50), "elementtiming=e style='display: block; margin-top: 300px'"),
      (byId, doc) => doc.defaultView.scrollTo(0, 300)],
    image_partly_below: image(60, 50, svg(60, 50), "elementtiming=e style='display: block; margin-top: 120px'"),
    broken_image: image(60, 50, "data:image/png,x", "elementtiming=e"),
    image_again: [image(60, 50, svg(60, 50), "elementtiming=e"), (byId, doc) => {
      const i = byId("i");
      i.remove();
      doc.body.offsetWidth;
      doc.body.append(i);
    }],
    another_source: [image(60, 50, svg(60, 50), "elementtiming=e"), (byId) => { byId("i").src = svg(30, 20); }],
    source_that_comes_back: [image(60, 50, svg(60, 50), "elementtiming=e"), (byId) => { byId("i").src = svg(30, 20); },
      (byId) => { byId("i").src = svg(60, 50); }],
    background_that_comes_back: [box(background(svg(60, 50))).replace("id=d", "id=d elementtiming=e"),
      ...[svg(30, 20), svg(60, 50)].map((src) => (byId) => { byId("d").style.cssText = background(src); })],
    same_background_by_another_rule: [box("").replace("id=d", "id=d elementtiming=e"),
      style(`#d { ${background(svg(60, 50))} }`), style(`div#d { ${background(svg(60, 50))}; color: red }`)],
    image_beside_in_a_scroller: [scrolls("overflow-x: auto").replace("<img", "<img elementtiming=e"), ...scrolled(100)],
    image_beside_in_a_box_that_hides: [scrolls("overflow: hidden").replace("<img", "<img elementtiming=e"), ...scrolled(100)],
    image_beside_in_a_box_that_hides_one_axis: [scrolls("overflow-x: hidden").replace("<img", "<img elementtiming=e"), ...scrolled(100)],
    background_of_a_span: `<span id=d elementtiming=e style="background: url('${svg(60, 20)}')">AA</span>`,
    background_of_a_first_letter: [timed(""), style(`#t::first-letter { background: url('${svg(60, 20)}') }`)],
    background: box(background(svg(60, 50))).replace("id=d", "id=d elementtiming=e"),
    two_backgrounds: box(background(svg(10, 10), svg(20, 20))).replace("id=d", "id=d elementtiming=e"),
    background_of_the_body: ["", (byId, doc) => {
      doc.body.setAttribute("elementtiming", "e");
      doc.body.style.cssText = background(svg(60, 50));
    }],
    background_of_the_body_beside_one_of_the_root: ["", (byId, doc) => {
      doc.documentElement.style.background = "white";
      doc.body.setAttribute("elementtiming", "e");
      doc.body.style.cssText = background(svg(60, 50));
    }],
    local_background: scroller(`${svg(30, 20)}') 0 20% no-repeat`).replace("id=d", "id=d elementtiming=e"),
    local_background_below: scroller(`${svg(30, 20)}') 0 100px no-repeat`).replace("id=d", "id=d elementtiming=e"),
    local_background_with_an_inset_shadow:
      scroller(`${svg(30, 20)}') 0 20% no-repeat`, "box-shadow: inset 0 0 1px").replace("id=d", "id=d elementtiming=e"),
    svg_image: `<svg width=100 height=100><image id=i elementtiming=e width=60 height=50 href="${svg(60, 50)}" /></svg>`,
    input_image: `<input id=i elementtiming=e type=image src="${svg(60, 50)}">`,
    before_with_an_image: ["<div id=d elementtiming=e></div>", style(`#d::before { content: url('${svg(60, 50)}') }`)],
    poster: `<video id=v elementtiming=e width=60 height=50 poster="${svg(60, 50)}"></video>`,
  });

  // Its times and members, and where a script finds it later.
  const frame = await opened();
  const { contentWindow: view, contentDocument: doc } = frame;
  const types = ["paint", "largest-contentful-paint", "element"];
  const found = {};
  for (const type of types) new view.PerformanceObserver((list) => (found[type] ??= []).push(...list.getEntries())).observe({ type });
  doc.body.innerHTML = timed("") + image(61, 50, svg(61, 50), "elementtiming=e");
  await settled(doc);
  const entries = types.flatMap((type) => found[type] ?? []);
  results.times = {
    kinds: entries.map((entry) => `${entry.constructor.name} ${entry.entryType} "${entry.name}"`),
    members: Object.fromEntries(entries.map((entry) => [entry.entryType, Object.keys(entry.toJSON())])),
    starts: entries.map((entry) => [
      entry.startTime === (entry.renderTime ?? entry.startTime), entry.startTime === entry.presentationTime,
      entry.paintTime > 0 && entry.paintTime < entry.presentationTime, Math.round(entry.startTime * 1000) % 4000, entry.duration]),
    loads: entries.map(({ loadTime, paintTime }) => (loadTime === undefined ? null : loadTime && loadTime > 0 && loadTime < paintTime)),
    at_once: new Set(entries.map((entry) => entry.startTime)).size,
    urls: entries.map(({ url }) => (url ? [url.length, svg(61, 50).startsWith(url)] : url ?? null)),
    by_type: types.map((type) => view.performance.getEntriesByType(type).length),
    by_name: ["first-paint", "first-contentful-paint", "", "text-paint", "image-paint"].map((name) =>
      view.performance.getEntriesByName(name).length),
  };
  const later = [];
  for (const type of types) {
    later.push(await new Promise((resolve) => {
      new view.PerformanceObserver((list) => resolve(list.getEntries().length)).observe({ type, buffered: true });
      setTimeout(resolve, 500, 0);
    }));
  }
  results.times.buffered = later;
  // The load of an image that has come before its element ends as the element takes it, in one frame or later.
  const known = [];
  for (const waits of [false, true]) {
    const early = new view.Image();
    await new Promise((resolve) => { early.onload = resolve; early.src = svg(62, 50); });
    if (waits) await settled(doc);
    for (const end = view.performance.now() + 3; view.performance.now() < end;);
    const time = view.performance.now();
    early.setAttribute("elementtiming", "e");
    doc.body.append(early);
    await settled(doc);
    known.push(found.element.length, found.element.at(-1).loadTime >= time);
  }
  results.times.known = known;
  frame.remove();

  return JSON.stringify(results);
})()
