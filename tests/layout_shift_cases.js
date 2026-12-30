// What the entries of a layout shift say, each case in a frame of its own, 200 by 150 px, which has its own score. $FONT is
// a font whose A is as wide as the font size. A value is told as the area that changed times the distance, in CSS px.
(async () => {
  const frames = async (count) => {
    for (let i = 0; i < count; ++i) await new Promise(requestAnimationFrame);
  };
  const pause = (time) => new Promise((resolve) => setTimeout(resolve, time));
  const rect = ({ x, y, width, height }) => [x, y, width, height].map((value) => Math.round(value * 100) / 100);
  const name = (node) => (node ? node.id || node.nodeName : null);
  const told = (heard) => heard.map(({ value, sources }) => [
    Math.round(value * 200 * 150 * 200), sources.map((source) => [name(source.node), rect(source.previousRect), rect(source.currentRect)])]);
  const settled = async () => {
    await frames(3);
    await pause(30);
    await frames(1);
  };
  const opened = async () => {
    const frame = document.createElement("iframe");
    frame.style.cssText = "position: absolute; top: 0; left: 0; width: 200px; height: 150px; border: 0";
    frame.srcdoc = `<!doctype html><style>@font-face { font-family: T; src: url(data:font/ttf;base64,$FONT) }
      html { overflow: hidden } body { margin: 0; display: flow-root; font: 20px/1 T }</style><body>`;
    document.body.append(frame);
    await new Promise((resolve) => (frame.onload = resolve));
    await frame.contentDocument.fonts.load("20px T", "A");
    return frame;
  };
  // An act is a function, or the new styles of the elements whose ids it names.
  const done = (act, doc) => {
    const byId = (id) => doc.getElementById(id);
    if (typeof act === "function") return act(byId, doc);
    for (const [id, styles] of Object.entries(act)) byId(id).style.cssText += `; ${styles}`;
  };
  const run = async (content, ...acts) => {
    const frame = await opened();
    const { contentWindow: view, contentDocument: doc } = frame;
    const heard = [];
    new view.PerformanceObserver((list) => heard.push(...list.getEntries())).observe({ type: "layout-shift" });
    const stages = [];
    for (const act of [() => { doc.body.innerHTML = content; }, ...acts]) {
      await done(act, doc);
      await settled();
      stages.push(told(heard.splice(0)));
    }
    frame.remove();
    return stages[0].length ? stages : stages.slice(1);
  };
  const box = (id, style = "", content = "") => `<div id=${id} style="${style}">${content}</div>`;
  const red = (id, style = "", content = "") => box(id, `width: 60px; height: 50px; background: red; ${style}`, content);
  const at = (id, top, style = "", content = "") => red(id, `position: absolute; top: ${top}px; ${style}`, content);
  // One beside the box that it is in.
  const corner = (style = "") => at("c", 60, `left: 70px; width: 20px; height: 20px; ${style}`);
  const fixed = (style) => red("b", "position: fixed; top: 0", corner(style));
  // A strip whose height a case changes, with what it pushes.
  const strip = (content) => box("a", "height: 20px") + content;
  const pushed = { a: "height: 40px" };
  const two = box("p", "height: 60px", red("b", "", box("c", "height: 20px; background: blue"))) + box("q", "height: 60px");
  const move = (byId) => byId("q").moveBefore(byId("b"), null);
  // Leaves and comes back before the next frame.
  const putBack = (node, doc) => {
    node.remove();
    doc.body.append(node);
  };
  const inShadow = (then) => [box("o"), (byId) => { byId("o").attachShadow({ mode: "open" }).innerHTML = two; }, (byId, doc) => {
    move((id) => byId("o").shadowRoot.getElementById(id));
    then(byId("o"), doc);
  }];
  // An animation keeps the ::before of the box that moves.
  const animated = (then) => [`<style>#b::before { content: ""; position: absolute; width: 60px; height: 20px; background: blue }</style>${two}`,
    (byId) => { byId("b").animate({ color: ["red", "red"] }, { duration: 1e6, pseudoElement: "::before" }); }, (byId, doc) => {
      move(byId);
      then(byId("b"), doc);
    }];
  const start = "transform-origin: 0 0";

  const all = {
    // How far, and which way.
    moved: [at("b", 0), { b: "top: 20px" }], by_two: [at("b", 0), { b: "top: 2px" }, { b: "top: 4px" }],
    by_three: [at("b", 0), { b: "top: 3px" }], by_a_fraction: [at("b", 10.3), { b: "top: 20.6px" }],
    sideways: [at("b", 0), { b: "left: 20px" }], both_ways: [at("b", 0), { b: "left: 20px; top: 30px" }],
    grown: [at("b", 0), { b: "height: 80px" }], farther_than_the_view: [at("b", -300), { b: "top: 0" }],
    moved_twice: [at("b", 0), { b: "top: 20px" }, { b: "top: 0" }],
    // What pushes it, and whose move counts.
    pushed: [strip(red("b")), pushed], pushed_without_content: [strip(box("b", "height: 50px")), pushed],
    pushed_scroller: [strip(box("b", "width: 60px; height: 50px; overflow: auto")), pushed],
    pushed_with_an_outline: [strip(box("b", "width: 60px; height: 50px; outline: 2px solid")), pushed],
    pushed_text: [strip(box("b", "", "AAAA")), pushed], pushed_text_alone: [strip("AAAA"), pushed],
    pushed_inline_block: [strip(`AAAA<span id=b style="display: inline-block; vertical-align: top; width: 20px; height: 20px; background: red"></span>`), pushed],
    pushed_float: [strip(red("b", "float: left")), pushed], pushed_with_overflow: [strip(box("b", "height: 0", red("c"))), pushed],
    pushed_family: [strip(red("b", "", box("c", "height: 9px; background: blue"))), pushed],
    pushed_svg: [strip(`<svg id=b width=60 height=50 style="display: block"><rect width=9 height=9 /></svg>`), pushed],
    pushed_row: [`<table style="border-spacing: 0"><tr><td id=a style="padding: 0; height: 20px"></td></tr>
      <tr id=b><td id=c style="padding: 0; width: 60px; height: 20px; background: red"></td></tr></table>`, pushed],
    // A row can't skip its contents.
    pushed_auto: [strip(red("b", "content-visibility: auto", box("c", "height: 9px; background: blue"))), pushed],
    pushed_auto_row: [`<table style="border-spacing: 0"><tr><td id=a style="padding: 0; height: 20px"></td></tr>
      <tr id=b style="content-visibility: auto"><td id=c style="padding: 0; width: 60px; height: 20px; background: red"></td></tr></table>`, pushed],
    // One that skipped its contents while it was far away.
    back_from_afar: [strip(red("b", "content-visibility: auto", box("c", "height: 9px; background: blue"))),
      { a: "height: 4000px" }, { a: "height: 40px" }, { a: "height: 60px" }],
    back_and_visible: [strip(red("b", "content-visibility: auto", box("c", "height: 9px; background: blue"))),
      { a: "height: 4000px" }, { a: "height: 40px", b: "content-visibility: visible" }, { a: "height: 60px" }],
    stays_in_a_moved_one: [strip(red("b", "display: flow-root", box("c", "height: 9px; background: blue; margin-top: 20px"))),
      { a: "height: 40px", c: "margin-top: 0" }],
    moves_in_a_moved_one: [at("b", 0, "width: 100px; height: 100px", at("c", 10, "left: 10px; width: 20px; height: 20px")),
      { b: "top: 20px", c: "top: 20px" }],
    shape_in_an_svg: ["<svg width=100 height=100><rect id=b width=20 height=20 /></svg>",
      (byId) => byId("b").setAttribute("y", 40)],
    // The start of a box, and of a text.
    grown_from_the_right: [box("o", "direction: rtl", red("b")), { b: "width: 100px" }],
    grown_from_the_right_but_ltr: [box("o", "direction: rtl", red("b", "direction: ltr")), { b: "width: 100px" }],
    grown_from_the_right_but_vertical: [box("o", "direction: rtl", red("b", "direction: ltr; writing-mode: vertical-rl")),
      { b: "width: 100px" }],
    text: [box("b", "", "<span id=a style='display: inline-block; width: 20px'></span>AAAA"), { a: "width: 60px" }],
    text_from_the_right: [box("b", "direction: rtl", "<span id=a style='display: inline-block; width: 20px'></span>AAAA"),
      { a: "width: 60px" }],
    text_downwards: [box("b", "writing-mode: vertical-rl; width: 60px; height: 140px",
      "<span id=a style='display: inline-block; height: 20px'></span>AAAA"), { a: "height: 60px" }],
    longer_text: [box("b", "", "AA"), (byId) => { byId("b").firstChild.data = "AAAA"; }],
    text_in_a_span: [box("b", "", "<span id=a style='display: inline-block; width: 20px'></span><i id=c style='font: inherit'>AAAA</i>"),
      { a: "width: 60px" }],
    // What of it is in view.
    into_view: [at("b", 200), { b: "top: 100px" }], into_view_from_above: [at("b", -100), { b: "top: 0" }],
    into_view_sideways: [at("b", 0, "left: -100px"), { b: "left: 0" }], out_of_view: [at("b", 50), { b: "top: 200px" }],
    out_of_view_sideways: [at("b", 0), { b: "left: 250px" }], partly_in_view: [at("b", 120), { b: "top: 90px" }],
    below_the_view: [at("b", 200), { b: "top: 300px" }],
    clipped: [box("o", "position: relative; overflow: hidden; width: 40px; height: 40px", at("b", 0)), { b: "top: 30px" }],
    clipped_away: [box("o", "position: relative; overflow: hidden; width: 40px; height: 40px", at("b", 50)), { b: "top: 90px" }],
    // What isn't seen, and isn't looked at.
    hidden: [at("b", 0, "visibility: hidden"), { b: "top: 20px" }, { b: "top: 40px; visibility: visible" }, { b: "top: 60px" }],
    of_a_hidden_one: [strip(red("b", "visibility: hidden", red("c", "visibility: visible; height: 20px"))), pushed],
    at_opacity_0: [at("b", 0, "opacity: 0"), { b: "top: 20px" }, { b: "top: 40px; opacity: 1" }, { b: "top: 60px" }],
    in_opacity_0: [box("o", "opacity: 0", at("b", 0)), { b: "top: 20px" }],
    sticky: [red("b", "position: sticky; top: 0"), { b: "margin-top: 20px" }],
    in_a_sticky_one: [red("o", "position: sticky; top: 0", at("b", 0, "width: 30px; height: 20px")), { b: "top: 20px" }],
    // Without a side to stick to it is no root of its own.
    gets_sticky: [red("o", "position: relative", at("b", 0, "width: 30px; height: 20px")),
      { o: "position: sticky", b: "top: 20px" }, { o: "top: 0", b: "top: 0" }],
    // Each into another box, 60 px farther down.
    moved_before: [two, (byId) => byId("q").moveBefore(byId("b"), null)],
    inserted_before: [two, (byId) => byId("q").insertBefore(byId("b"), null)],
    moved_before_twice: [two, (byId, doc) => {
      byId("p").moveBefore(byId("b"), null);
      doc.body.getBoundingClientRect();
      byId("q").moveBefore(byId("b"), null);
    }],
    moved_and_inserted: [two, (byId) => {
      byId("q").moveBefore(byId("b"), null);
      byId("q").append(byId("b"));
    }],
    moved_without_a_box: [box("p", "height: 60px", box("b", "display: contents", red("c"))) + box("q", "height: 60px"), move],
    moved_with_one_without_a_box: [box("p", "height: 60px", red("b", "", box("d", "display: contents", red("c", "background: blue")))) +
      box("q", "height: 60px"), move],
    moved_and_put_back: [two, (byId, doc) => {
      move(byId);
      putBack(byId("q"), doc);
    }],
    moved_in_a_shadow_tree: inShadow(() => {}),
    moved_in_a_shadow_tree_and_put_back: inShadow(putBack),
    moved_with_an_animated_before: animated(() => {}),
    moved_with_an_animated_before_and_put_back: animated(putBack),
    moved_with_an_animated_before_and_put_back_with_its_parent: animated((node, doc) => putBack(node.parentNode, doc)),
    of_columns: [strip(box("b", "columns: 2; column-gap: 0; height: 60px", red("c"))), pushed],
    in_columns: [box("o", "columns: 2; column-gap: 0; height: 60px", box("a", "height: 5px") + red("b", "height: 20px")),
      { a: "height: 25px" }],
    // Boxes that are new.
    shown: [at("b", 0, "display: none"), { b: "display: block" }, { b: "display: none" }, { b: "display: block; top: 40px" }, { b: "top: 60px" }],
    of_another_display: [strip(red("b", "", box("c", "height: 9px; background: blue"))), { a: "height: 40px", b: "display: flow-root" }],
    of_another_display_with_text: [box("b", "", "<span id=a style='display: inline-block; width: 20px'></span>AAAA"),
      { a: "width: 60px", b: "display: flow-root" }],
    taken_out_and_back: [at("b", 0), (byId, doc) => {
      const b = byId("b");
      b.remove();
      b.style.top = "20px";
      doc.body.append(b);
    }],
    // Transforms.
    translated: [at("b", 0), { b: "transform: translateY(50px)" }, { b: "transform: translateY(20px)" }, { b: "transform: none" }],
    translated_by_translate: [at("b", 0), { b: "translate: 0 50px" }],
    translated_back: [at("b", 0), { b: "top: 20px; transform: translateY(-20px)" }],
    translated_and_moved: [at("b", 0), { b: "top: 20px; transform: translateY(50px)" }],
    in_a_translated_one: [box("o", "", at("b", 0)), { o: "transform: translateY(50px)", b: "top: 20px" }],
    scaled: [at("b", 0, start), { b: "transform: scale(2)" }, { b: "top: 20px" }, { b: "top: 0; transform: none" }],
    // Each property is a transform of its own, also where they come to nothing together.
    scaled_there_and_back: [at("b", 0, start), { b: "scale: 2; transform: scale(.5); top: 20px" }, { b: "top: 40px" }],
    turned_there_and_back: [at("b", 0), { b: "rotate: 90deg; transform: rotate(-90deg); top: 20px" }],
    translated_there_and_back: [at("b", 0), { b: "translate: 0 50px; transform: translateY(-50px); top: 20px" }],
    // Its translation counts each time, as if it was new.
    scaled_beside_a_translation: [at("b", 0, `${start}; translate: 0 10px; scale: .5`), { b: "top: 20px" }],
    in_a_scaled_one: [box("o", `transform: scale(2); ${start}`, at("b", 0)), { b: "top: 10px" }, { b: "top: 12px" }],
    in_a_small_one: [box("o", `transform: scale(.5); ${start}`, at("b", 0)), { b: "top: 4px" }, { b: "top: 14px" }],
    in_a_turned_one: [box("o", "width: 60px; height: 60px; transform: rotate(90deg)", at("b", 0, "height: 10px")), { b: "top: 20px" }],
    will_change: [at("b", 0, "will-change: transform"), { b: "top: 20px" }],
    will_change_later: [at("b", 20), { b: "will-change: transform" }, { b: "will-change: auto" }],
    will_change_and_moves: [at("b", 0), { b: "top: 20px; will-change: transform" }],
    // What stays as it is in a space that moves isn't looked at, but for what is laid out again.
    stays_in_a_space_that_moves: [at("b", 0, "will-change: transform", corner()), { b: "top: 20px" }],
    stays_in_a_space_that_is_pushed: [strip(red("b", "position: relative; will-change: transform", corner())), pushed],
    stays_in_a_translated_one_that_moves: [at("b", 0, "transform: translateX(0)", corner()), { b: "top: 20px" }],
    stays_in_one_that_moves: [at("b", 0, "", corner()), { b: "top: 20px" }],
    laid_out_in_a_space_that_moves: [at("b", 0, "will-change: transform", corner()),
      { b: "top: 20px", c: "height: 15px; padding-top: 5px" }],
    moves_in_a_space_that_moves: [at("b", 0, "will-change: transform", corner()), { b: "top: 20px", c: "top: 70px" }],
    text_in_a_space_that_moves: [at("b", 0, "will-change: transform; height: 10px", box("c", "", "A<br>AAAA")), { b: "top: 20px" }],
    // Clips and isolation, which make another root of a box for what is in it, but not yet for itself.
    gets_a_clip: [at("b", 0, "", red("c", "height: 20px")), { b: "top: 20px; overflow: hidden", c: "margin-top: 5px" }],
    loses_a_clip: [at("b", 0, "overflow: hidden", red("c", "height: 20px")), { b: "top: 20px; overflow: visible", c: "margin-top: 5px" }],
    loses_a_clip_but_no_transform: [at("b", 0, "overflow: hidden; transform: translateX(0)", red("c", "height: 20px")),
      { b: "top: 20px; overflow: visible", c: "margin-top: 5px" }],
    loses_a_clip_but_no_opacity: [at("b", 0, "overflow: hidden; opacity: .5"), { b: "top: 20px; overflow: visible" }],
    gets_containment: [at("b", 0), { b: "top: 20px; contain: paint" }], loses_containment: [at("b", 0, "contain: paint"), { b: "top: 20px; contain: none" }],
    // Scrolling.
    scrolled: [box("o", "height: 100px; overflow: hidden", red("a") + red("b", "height: 300px")), (byId) => { byId("o").scrollTop = 30; }],
    scrolled_and_moved: [box("o", "height: 100px; overflow: hidden; overflow-anchor: none", red("a") + red("b") + box("c", "height: 300px")),
      (byId) => { byId("a").style.height = "80px"; byId("o").scrollTop = 50; }],
    scrolled_against: [box("o", "height: 100px; overflow: hidden; overflow-anchor: none", red("a") + red("b") + box("c", "height: 300px")),
      (byId) => { byId("a").style.height = "80px"; byId("o").scrollTop = 30; }],
    scrolled_back: [box("o", "height: 100px; overflow: hidden; overflow-anchor: none", red("a") + red("b") + box("c", "height: 300px")),
      (byId) => { byId("o").scrollTop = 30; }, (byId) => { byId("a").style.height = "20px"; byId("o").scrollTop = 0; }],
    scrolled_back_and_contained: [
      box("o", "height: 100px; overflow: hidden; overflow-anchor: none; overscroll-behavior: contain", red("a") + red("b") + box("c", "height: 300px")),
      (byId) => { byId("o").scrollTop = 30; }, (byId) => { byId("a").style.height = "20px"; byId("o").scrollTop = 0; }],
    // What overflows on the left moves all by as much, as if by a scroll.
    pushed_out_on_the_left: [box("o", "display: flex; direction: rtl; height: 100px; overflow: hidden", red("a", "width: 100px; flex: none") + red("b", "flex: none")),
      { a: "width: 160px" }],
    pushed_only_out_on_the_left: [box("o", "display: flex; direction: rtl; height: 100px; overflow: hidden", red("a", "width: 140px; flex: none") + red("b", "flex: none")),
      { a: "width: 160px" }],
    anchored: [box("o", "height: 100px; overflow: hidden", red("a") + red("b") + box("c", "height: 300px")),
      (byId) => { byId("o").scrollTop = 60; }, { a: "height: 80px" }],
    anchored_and_scrolled: [box("o", "height: 100px; overflow: hidden", red("a") + red("b") + box("c", "height: 300px")),
      (byId) => { byId("o").scrollTop = 60; }, (byId) => { byId("a").style.height = "80px"; byId("o").scrollTop += 10; }],
    pushed_scroller_with_content: [strip(box("b", "width: 60px; height: 50px; overflow: hidden", red("c", "height: 100px"))), pushed],
    in_a_scrolled_page: [red("a") + red("b", "height: 400px"), (byId, doc) => doc.defaultView.scrollTo(0, 40),
      { a: "margin-bottom: 20px" }],
    fixed: [red("b", "position: fixed; top: 0") + box("c", "height: 400px"), (byId, doc) => doc.defaultView.scrollTo(0, 40), { b: "top: 20px" }],
    fixed_with_a_child: [fixed() + box("d", "height: 400px"), { b: "top: 20px" }],
    fixed_with_a_child_and_nothing_to_scroll: [fixed(), { b: "top: 20px" }],
    fixed_and_its_child_move: [fixed() + box("d", "height: 400px"), { b: "top: 20px", c: "top: 65px" }],
    // What flows in a fixed box counts from there, once the page has something to scroll to.
    fixed_and_one_in_it_move: [fixed("position: relative") + box("d", "height: 400px"), { b: "top: 20px", c: "top: 65px" }],
    fixed_and_one_in_it_move_once_scrolled: [fixed("position: relative") + box("d", "height: 400px"),
      (byId, doc) => doc.defaultView.scrollTo(0, 40), { b: "top: 20px", c: "top: 65px" }],
    fixed_and_one_in_it_move_with_nothing_to_scroll: [fixed("position: relative"), { b: "top: 20px", c: "top: 65px" }],
    // Several at once.
    two: [at("b", 0) + at("c", 60, "left: 100px"), { b: "top: 10px", c: "top: 90px" }],
    that_overlap: [at("b", 0, "width: 30px") + at("c", 0), { b: "top: 20px", c: "top: 20px" }],
    six: [[1, 2, 3, 4, 5, 6].map((i) => at(`b${i}`, 20 * i - 20, `width: ${10 * i}px; height: 10px`)).join(""),
      Object.fromEntries([1, 2, 3, 4, 5, 6].map((i) => [`b${i}`, "left: 30px"]))],
    in_a_shadow_tree: [strip("<div id=h></div>"), (byId) => {
      byId("h").attachShadow({ mode: "open" }).innerHTML = "<div style='width: 60px; height: 50px; background: red; position: relative'></div>";
    }, (byId) => { byId("h").shadowRoot.firstChild.style.top = "20px"; }],
    before: [strip("<style>#b::before { content: ''; display: block; position: relative; width: 60px; height: 50px; background: red } .m::before { top: 20px }</style><div id=b></div>"),
      (byId) => { byId("b").className = "m"; }],
  };
  const results = { shifts: {} };
  const names = Object.keys(all);
  const values = await Promise.all(names.map((key) => run(...all[key])));
  names.forEach((key, i) => { results.shifts[key] = values[i]; });

  // Its members, and where a script finds it later.
  const frame = await opened();
  const { contentWindow: view, contentDocument: doc } = frame;
  let entry;
  const heard = new Promise((resolve) => new view.PerformanceObserver((list) => resolve(list.getEntries()[0])).observe({ type: "layout-shift" }));
  doc.body.innerHTML = at("b", 0);
  await settled();
  const before = view.performance.now();
  doc.getElementById("b").style.top = "20px";
  entry = await heard;
  await settled();
  const source = entry.sources[0];
  results.entry = {
    is: `${entry.constructor.name} ${entry.entryType} "${entry.name}" ${source.constructor.name}`,
    members: Object.keys(entry.toJSON()), of_a_source: Object.keys(source.toJSON()),
    in_json: typeof JSON.parse(JSON.stringify(entry)).sources[0].node,
    times: [entry.startTime >= before, entry.startTime <= view.performance.now(), entry.duration, entry.hadRecentInput, entry.lastInputTime],
    same: [entry.sources === entry.sources, source.previousRect === source.previousRect, Object.isFrozen(entry.sources)],
    rect: source.currentRect.constructor.name,
    by_type: view.performance.getEntriesByType("layout-shift").length, by_name: view.performance.getEntriesByName("").length,
    buffered: await new Promise((resolve) => {
      new view.PerformanceObserver((list) => resolve(list.getEntries().length)).observe({ type: "layout-shift", buffered: true });
      setTimeout(resolve, 500, 0);
    }),
  };
  doc.getElementById("b").remove();
  results.entry.node_once_removed = [source.node];
  frame.remove();
  return JSON.stringify(results);
})()
