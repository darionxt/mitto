// What <use>, <symbol>, <image>, <foreignObject> and <textPath> show in SVG, which tests/test_page_svg_use.py runs in a
// Page and compares with what Chrome 157 gave for the same script, in tests/data/svg_use_cases.json. Its value is a
// function of a font, in base 64, which gives a promise of the record as JSON: what each case gave, by name. At 20px, an
// A of the font is 20 pixels wide and a B is 10, and both reach from 16 pixels above the baseline to 4 below it. No point
// lies close to an edge that hangs on rounding.

async (font) => {
  const face = new FontFace("Test", Uint8Array.from(atob(font), (c) => c.charCodeAt(0)).buffer);
  document.fonts.add(face);

  const cases = {};
  const near = (v) => Math.round(v * 1000) / 1000 || 0;
  const rect = (r) => `${near(r.x)},${near(r.y)} ${near(r.width)}x${near(r.height)}`;
  const point = (p) => `${near(p.x)},${near(p.y)}`;
  const matrix = (m) => m && [m.a, m.b, m.c, m.d, m.e, m.f].map(near).join(" ");
  const name = (e) => (e === null ? "null" : e.id || e.localName);
  const names = (list) => Array.from(list, name).join(" ");
  const tried = (run) => {
    try {
      return run();
    } catch (e) {
      return `threw ${e.name}: ${e.message}`;
    }
  };
  const loaded = (e) => new Promise((done) => ["load", "error"].forEach((type) => e.addEventListener(type, () => done(type))));
  // A case of markup in an svg at 0,0, of 400 by 200 pixels: what `run` gives, which may change the markup and may wait.
  const changed = async (title, html, run, attributes = "") => {
    const root = document.createElement("div");
    root.style.cssText = "position: absolute; left: 0; top: 0; font: 20px/1 Test";
    document.body.append(root);
    try {
      root.innerHTML = `<svg width=400 height=200 style="display: block" ${attributes}>${html}</svg>`;
      cases[title] = await run((id) => root.querySelector(`#${id}`), root.firstChild);
    } catch (e) {
      cases[title] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // One that gives what `read` does of each element with an ID.
  const each = (svg, read) => Object.fromEntries([...svg.querySelectorAll("[id]")].map((e) => [e.id, tried(() => read(e))]));
  const markup = (title, html, read, attributes) => changed(title, html, (_, svg) => each(svg, read), attributes);
  // What each of the points hits, written "x,y x,y".
  const hits = (points) =>
    points.split(" ").map((at) => name(document.elementFromPoint(...at.split(",").map(Number)))).join(" ");
  const box = (e) => `${e.getBBox ? rect(e.getBBox()) : "-"} | ${rect(e.getBoundingClientRect())}`;
  // The box after each of some steps, by the step's name.
  const steps = (e, changes) =>
    Object.fromEntries([["start", box(e)], ...Object.entries(changes).map(([key, change]) => (change(), [key, box(e)]))]);

  await markup(
    "boxes of uses",
    `<defs><rect id=rect x=1 y=2 width=10 height=5 /><g id=group><rect width=4 height=4 /><circle cx=20 cy=20 r=5 /></g>
       <text id=text x=5 y=20>AB</text><g id=moved transform="translate(5 5)"><rect width=4 height=4 /></g>
       <path id=path d="M0 0L10 5" stroke=black stroke-width=4 /><g id=empty></g></defs>
     <use id=of_rect href="#rect" /><use id=of_group href="#group" x=10 y=20 /><use id=of_text href="#text" x=50 />
     <use id=of_moved href="#moved" x=1 /><use id=of_path href="#path" y=30 /><use id=of_empty href="#empty" x=9 />
     <use id=turned href="#rect" x=10 transform="rotate(90)" /><use id=xlink xlink:href="#rect" />
     <use id=percent href="#rect" x="10%" y="10%" /><use id=styled href="#rect" x=5 style="x: 20px; y: 1em" />
     <use id=none href="#rect" style="display: none" /><use id=contents href="#rect" style="display: contents" />
     <use id=missing href="#nothing" /><use id=without_href x=4 /><use id=outside href="#in_html" />
     <use id=of_defs href="#in_defs_only" /><defs id=in_defs_only><rect width=3 height=3 /></defs>
     <use id=of_clip href="#clip" /><clipPath id=clip><rect width=3 height=3 /></clipPath>
     <use id=own_children href="#rect"><rect id=own_child width=99 height=99 /></use>
     <g id=around><use href="#rect" x=100 y=100 /></g>`,
    box,
  );
  await markup(
    "sizes of symbols",
    `<symbol id=plain><rect width=10 height=5 /></symbol>
     <symbol id=boxed viewBox="0 0 10 20"><rect width=10 height=20 /></symbol>
     <symbol id=sized viewBox="0 0 10 20" width=30 height=30><rect width=10 height=20 /></symbol>
     <symbol id=placed x=7 y=8 width=10 height=10 viewBox="0 0 10 10"><rect width=10 height=10 /></symbol>
     <symbol id=anchored viewBox="0 0 10 10" refX=5 refY=center><rect width=10 height=10 /></symbol>
     <symbol id=stretched viewBox="0 0 10 20" preserveAspectRatio=none><rect width=10 height=20 /></symbol>
     <symbol id=nested><symbol><rect width=50 height=50 /></symbol><rect width=2 height=2 /></symbol>
     <symbol id=undisplayed style="display: none"><rect width=10 height=10 /></symbol>
     <use id=u_plain href="#plain" x=3 /><use id=u_boxed href="#boxed" /><use id=u_boxed_sized href="#boxed" width=20 height=20 />
     <use id=u_boxed_wide href="#boxed" width=40 /><use id=u_percent href="#boxed" width="10%" height="50%" />
     <use id=u_zero href="#boxed" width=0 height=20 /><use id=u_negative href="#boxed" width=-5 height=20 />
     <use id=u_sized href="#sized" /><use id=u_sized_over href="#sized" width=10 height=10 />
     <use id=u_css href="#sized" style="width: 10px; height: 10px" /><use id=u_placed href="#placed" x=1 y=1 />
     <use id=u_anchored href="#anchored" x=50 y=50 width=10 height=10 /><use id=u_stretched href="#stretched" width=30 height=30 />
     <use id=u_nested href="#nested" /><use id=u_undisplayed href="#undisplayed" />
     <use id=u_auto href="#sized" width=auto height=auto />`,
    box,
  );
  await markup(
    "sizes of svgs that a use shows",
    `<defs><svg id=svg viewBox="0 0 10 10" width=20 height=20><rect width=10 height=10 /></svg>
       <svg id=unsized viewBox="0 0 10 10"><rect width=10 height=10 /></svg><rect id=rect width=10 height=10 />
       <svg id=visible width=10 height=10 style="overflow: visible"><rect width=40 height=40 /></svg></defs>
     <use id=u_svg href="#svg" /><use id=u_svg_sized href="#svg" width=40 height=60 /><use id=u_unsized href="#unsized" />
     <use id=u_unsized_sized href="#unsized" width=5 height=5 /><use id=u_rect href="#rect" width=99 height=99 />
     <use id=u_visible href="#visible" /><use id=u_width_alone href="#svg" width=40 />`,
    box,
  );
  await markup(
    "matrices of uses",
    `<symbol id=symbol viewBox="0 0 10 10"><rect width=10 height=10 /></symbol>
     <g transform="scale(2)"><use id=use href="#symbol" x=5 y=6 width=20 height=20 transform="translate(1 1)" /></g>
     <svg x=100 y=50 width=100 height=100 viewBox="0 0 50 50"><use id=in_svg href="#symbol" x=5 width=10 height=10 /></svg>`,
    (e) => (e.getCTM ? `${matrix(e.getCTM())} | ${matrix(e.getScreenCTM())}` : "-"),
  );
  await markup(
    "uses of uses and circles",
    `<defs><rect id=rect width=10 height=10 /><use id=one href="#rect" x=5 /><use id=two href="#one" x=7 />
       <g id=group><use href="#two" y=9 /></g></defs>
     <use id=of_one href="#one" x=100 /><use id=of_two href="#two" x=100 /><use id=of_group href="#group" x=100 />
     <use id=itself href="#itself" /><g id=parent><rect width=3 height=3 /><use id=in_parent href="#parent" x=20 /></g>
     <use id=a href="#b" /><use id=b href="#a" />
     <g id=left><rect width=2 height=2 /><use id=to_right href="#right" x=30 /></g>
     <g id=right><rect width=4 height=4 /><use id=to_left href="#left" x=50 /></g>`,
    box,
  );
  await changed(
    "changes of what a use shows",
    `<defs><g id=target><rect id=rect width=10 height=10 /></g><rect id=other width=3 height=4 /></defs>
     <use id=use href="#target" />`,
    (id, svg) => {
      const use = id("use");
      const group = id("target");
      return steps(use, {
        "a width": () => id("rect").setAttribute("width", 20),
        "a style": () => id("rect").style.setProperty("height", "30px"),
        "a child": () => group.append(Object.assign(document.createElementNS(svg.namespaceURI, "circle"), { id: "circle" })),
        "its radius": () => id("circle").setAttribute("r", 40),
        "a child less": () => id("circle").remove(),
        "a transform": () => id("rect").setAttribute("transform", "translate(5 5)"),
        "a transform of the group": () => group.setAttribute("transform", "scale(2)"),
        "x and y": () => (use.setAttribute("x", 7), use.setAttribute("y", 8)),
        "x by CSS": () => (use.style.x = "50px"),
        "another target": () => use.setAttribute("href", "#other"),
        "a target that is not there": () => use.setAttribute("href", "#late"),
        "its ID": () => (id("other").id = "late"),
        "no ID": () => (id("late").id = "gone"),
        "a target before it": () => {
          use.setAttribute("href", "#target");
          svg.insertAdjacentHTML("afterbegin", `<rect id=target width=1 height=2 />`);
        },
        "the first target gone": () => svg.firstChild.remove(),
        "a target out of the document": () => group.remove(),
        "a target back": () => svg.append(group),
        "no href": () => use.removeAttribute("href"),
        "an old href": () => use.setAttributeNS("http://www.w3.org/1999/xlink", "xlink:href", "#target"),
        "a use that moves": () => id("target").before(use),
        "a use without a display": () => (use.style.display = "none"),
        "its display again": () => (use.style.display = ""),
      });
    },
  );
  await changed(
    "changes of a symbol and its use",
    `<symbol id=symbol viewBox="0 0 10 10"><rect width=10 height=10 /></symbol><use id=use href="#symbol" width=20 height=20 />`,
    (id) =>
      steps(id("use"), {
        "a width": () => id("use").setAttribute("width", 40),
        "a height": () => id("use").setAttribute("height", 40),
        "a viewBox": () => id("symbol").setAttribute("viewBox", "0 0 20 20"),
        "no width": () => id("use").removeAttribute("width"),
        "a width of the symbol": () => id("symbol").setAttribute("width", 10),
        "a width of both": () => id("use").setAttribute("width", 60),
        "an aspect ratio": () => id("symbol").setAttribute("preserveAspectRatio", "none"),
        "a percentage": () => id("use").setAttribute("width", "50%"),
        "a wider svg": () => id("use").ownerSVGElement.setAttribute("width", 600),
      }),
  );
  // The copy takes a size that its symbol or svg gets, over that of the use, until the use's own attributes change.
  await changed(
    "sizes that a symbol and an svg get under a use",
    `<symbol id=symbol viewBox="0 0 10 10"><rect width=10 height=10 /></symbol>
     <defs><svg id=inner viewBox="0 0 10 10"><rect width=10 height=10 /></svg></defs>
     <use id=of_symbol href="#symbol" width=100 height=100 /><use id=of_svg href="#inner" width=100 height=100 />`,
    (id) => {
      const sizes = (use, target) =>
        steps(use, {
          "a size": () => ["width", "height"].forEach((side) => target.setAttribute(side, 20)),
          "an x of the use": () => use.setAttribute("x", 1),
          "no size": () => ["width", "height"].forEach((side) => target.removeAttribute(side)),
          "a y of the use": () => use.setAttribute("y", 2),
        });
      return { symbol: sizes(id("of_symbol"), id("symbol")), svg: sizes(id("of_svg"), id("inner")) };
    },
  );
  // A width by a rule says whether the rule matches what the use shows.
  await markup(
    "rules in a use",
    `<style>
       .by_class { width: 11px } #by_id { width: 12px } .outer .descendant { width: 13px } .there .use_descendant { width: 14px }
       .parent > .child { width: 15px } .first + .sibling { width: 16px } .only:first-child { width: 17px }
       .inherits { width: inherit } rect:not(.a_b) { height: 5px } .outer > .in_first:nth-child(2) { width: 18px }
       svg .from_root { width: 19px } .in_use:is(use *) { width: 20px } .scoped:where(:root *) { width: 21px }
     </style>
     <defs class=outer>
       <rect id=by_class class=by_class /><rect id=by_id /><rect id=descendant class=descendant />
       <rect id=use_descendant class=use_descendant /><g class=parent><rect id=child class=child /></g>
       <rect class=first /><rect id=sibling class=sibling /><g><rect id=only class=only /></g>
       <g id=whole class=parent><rect class=first height=5 /><rect class=sibling /></g><rect id=inherits class=inherits />
       <rect id=from_root class=from_root /><rect id=in_use class=in_use /><rect id=scoped class=scoped />
     </defs>
     ${"by_class by_id descendant use_descendant child sibling only whole inherits from_root in_use scoped"
       .split(" ")
       .map((of) => `<g class=there><use id=u_${of} href="#${of}" style="width: 33px" /></g>`)
       .join("")}`,
    (e) => (e.localName === "use" ? rect(e.getBBox()) : "-"),
  );
  await changed(
    "what a use hands down",
    `<style>.wide { width: 30px } @media (min-width: 1px) { .media { width: 40px } }
       @keyframes grow { from, to { width: 60px } } .grows { animation: grow 1s infinite paused }</style>
     <defs><rect id=rect width=10 height=10 /><rect id=em style="width: 1em; height: 1em" />
       <rect id=var style="width: var(--w, 1px); height: 1px" /></defs>
     <use id=use href="#rect" /><use id=of_em href="#em" style="font-size: 40px" /><use id=of_var href="#var" style="--w: 9px" />`,
    (id) => {
      const target = id("rect");
      const result = steps(id("use"), {
        "a class": () => target.classList.add("wide"),
        "another class": () => (target.className.baseVal = "media"),
        "an animation": () => (target.className.baseVal = "grows"),
        "none of them": () => target.removeAttribute("class"),
        "a style of its own": () => (target.style.width = "50px"),
        "an important one": () => target.style.setProperty("width", "55px", "important"),
        "a style by text": () => target.setAttribute("style", "width: 70px"),
        "no style": () => target.removeAttribute("style"),
      });
      return { ...result, em: box(id("of_em")), variable: box(id("of_var")) };
    },
  );
  await changed(
    "hits of uses",
    `<style>.none { pointer-events: none }</style>
     <defs><rect id=rect width=20 height=20 /><g id=group><rect id=inner width=20 height=20 /><rect class=none x=20 width=20 height=20 /></g></defs>
     <symbol id=symbol viewBox="0 0 10 10"><rect width=20 height=20 /></symbol>
     <symbol id=open viewBox="0 0 10 10" style="overflow: visible"><rect width=20 height=20 /></symbol>
     <rect id=below width=400 height=100 fill=none pointer-events=all />
     <use id=use href="#rect" /><use id=of_group href="#group" x=40 /><use id=of_symbol href="#symbol" x=100 width=20 height=20 />
     <use id=of_open href="#open" x=150 width=20 height=20 /><use id=off href="#rect" x=200 pointer-events=none />
     <a id=link href="#x"><use id=in_link href="#rect" x=250 /></a>
     <use id=hidden href="#rect" x=300 visibility=hidden />`,
    (id) => ({
      points: hits("10,10 30,10 50,10 70,10 110,10 130,10 160,10 180,10 210,10 260,10 310,10"),
      all: names(document.elementsFromPoint(10, 10)),
      shadow: String(id("use").shadowRoot),
      children: id("use").childNodes.length,
      ids: document.querySelectorAll("#rect").length,
      instance: [typeof id("use").instanceRoot, typeof SVGElementInstance].join(" "),
    }),
  );
  await changed(
    "uses in clip paths",
    `<defs><rect id=rect width=20 height=20 /><g id=group><rect width=20 height=20 /></g><text id=text y=16>A</text>
       <use id=again href="#rect" /></defs>
     <clipPath id=of_rect><use href="#rect" x=10 /></clipPath><clipPath id=of_group><use href="#group" x=10 /></clipPath>
     <clipPath id=of_moved><use href="#rect" transform="translate(20 0)" /></clipPath>
     <clipPath id=of_again><use href="#again" x=10 /></clipPath><clipPath id=of_none><use href="#rect" x=10 style="display: none" /></clipPath>
     <clipPath id=units clipPathUnits=objectBoundingBox><use href="#rect" transform="scale(.025)" /></clipPath>
     <g id=back>${["rect", "group", "moved", "again", "none"].map((of, i) => `<rect id=r_${of} y=${i * 20} width=40 height=20 clip-path="url(#of_${of})" />`).join("")}
       <rect id=r_units y=100 width=40 height=20 clip-path="url(#units)" /></g>`,
    () => Object.fromEntries([0, 1, 2, 3, 4, 5].map((i) => [i, hits(`5,${i * 20 + 5} 15,${i * 20 + 5} 25,${i * 20 + 5} 35,${i * 20 + 5}`)])),
  );
  await changed(
    "lists of what a rect meets",
    `<defs><rect id=rect width=20 height=20 /><g id=group><rect width=5 height=5 /><rect x=50 width=5 height=5 /></g></defs>
     <use id=use href="#rect" /><use id=of_group href="#group" x=40 /><image id=image x=120 width=20 height=20 />
     <foreignObject id=foreign x=150 width=20 height=20><p id=html>A</p><svg id=inner><rect id=in_inner width=9 height=9 /></svg></foreignObject>
     <text id=text y=60>A<textPath id=path href="#none">B</textPath></text>`,
    (_, svg) => {
      const at = (...numbers) => {
        const area = svg.createSVGRect();
        [area.x, area.y, area.width, area.height] = numbers;
        return `${names(svg.getIntersectionList(area, null))} | ${names(svg.getEnclosureList(area, null))}`;
      };
      return { all: at(0, 0, 400, 200), corner: at(0, 0, 10, 10), group: at(30, -5, 70, 20), image: at(110, -1, 35, 30) };
    },
  );

  // Images. This one is of 4 by 2 pixels.
  const png = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAQAAAACCAAAAABawyK/AAAAC0lEQVR42mNggAEAAAoAAewkA7kAAAAASUVORK5CYII=";
  const vector = (attributes) => `data:image/svg+xml,${encodeURIComponent(`<svg xmlns="http://www.w3.org/2000/svg" ${attributes}/>`)}`;
  const image = async (title, html, read) =>
    changed(title, html, async (id, svg) => {
      await Promise.all([...svg.querySelectorAll("image[data-to]")].map((e) => {
        const done = loaded(e);
        e.setAttribute("href", { png, broken: "data:image/png,x", sized: vector("width='30' height='60'"), boxed: vector("viewBox='0 0 10 5'"), wide: vector("width='30'"), bare: vector("") }[e.dataset.to]);
        return done;
      }));
      return read(id, svg);
    });
  await image(
    "sizes of images",
    `<image id=natural data-to=png /><image id=width data-to=png width=40 /><image id=height data-to=png height=40 />
     <image id=both data-to=png width=40 height=5 x=3 y=4 /><image id=percent data-to=png width="50%" x="10%" />
     <image id=zero data-to=png width=0 /><image id=negative data-to=png width=-3 height=10 />
     <image id=css data-to=png style="width: 12px; height: auto" /><image id=broken data-to=broken />
     <image id=broken_sized data-to=broken width=8 /><image id=no_href /><image id=no_href_sized width=8 height=9 />
     <image id=sized data-to=sized /><image id=boxed data-to=boxed /><image id=boxed_width data-to=boxed width=20 />
     <image id=wide data-to=wide /><image id=bare data-to=bare /><image id=bare_width data-to=bare width=20 />
     <image id=turned data-to=png width=10 height=20 transform="rotate(90)" />`,
    (_, svg) => each(svg, box),
  );
  await image(
    "changes of images",
    `<image id=image data-to=png />`,
    async (id) => {
      const e = id("image");
      const found = steps(e, {
        "a width": () => e.setAttribute("width", 8),
        "a height": () => e.setAttribute("height", 9),
        "no width": () => e.removeAttribute("width"),
        "x and y": () => (e.setAttribute("x", 1), e.setAttribute("y", 2)),
        "a width by CSS": () => (e.style.width = "33px"),
        "no size": () => (e.removeAttribute("height"), e.removeAttribute("style")),
      });
      const done = loaded(e);
      e.setAttribute("href", vector("width='30' height='60'"));
      found["another image"] = `${await done} ${box(e)}`;
      e.removeAttribute("href");
      found["no image"] = box(e);
      return found;
    },
  );
  await image(
    "hits of images",
    `${["auto", "none", "visiblePainted", "visibleFill", "visibleStroke", "painted", "fill", "stroke", "all", "bounding-box"]
       .map((value, i) => `<image id=${value} data-to=png x=${i * 30} width=20 height=20 fill=none pointer-events=${value} /><image id=hidden_${value} data-to=png x=${i * 30} y=30 width=20 height=20 visibility=hidden pointer-events=${value} />`)
       .join("")}<image id=broken data-to=broken y=60 width=20 height=20 /><image id=no_href y=90 width=20 height=20 />
     <clipPath id=clip><rect y=120 width=10 height=20 /></clipPath><image id=clipped data-to=png y=120 width=20 height=20 clip-path="url(#clip)" />`,
    () => ({
      shown: hits(Array.from({ length: 10 }, (_, i) => `${i * 30 + 10},10`).join(" ")),
      hidden: hits(Array.from({ length: 10 }, (_, i) => `${i * 30 + 10},40`).join(" ")),
      others: hits("10,70 10,100 5,130 15,130"),
    }),
  );

  // foreignObject.
  const html = (e) => `${box(e)}${e.offsetWidth === undefined ? "" : ` | ${e.offsetLeft},${e.offsetTop} ${e.offsetWidth}x${e.offsetHeight} in ${name(e.offsetParent)}`}`;
  await markup(
    "boxes of foreign objects",
    `<style>p { margin: 5px }</style>
     <foreignObject id=foreign x=10 y=20 width=100 height=50><p id=p style="height: 10px"></p><p id=half style="width: 50%; height: 50%"></p></foreignObject>
     <foreignObject id=unsized><p id=in_unsized>AB</p></foreignObject>
     <foreignObject id=percent x="50%" y="50%" width="10%" height="10%"><div id=in_percent style="height: 100%"></div></foreignObject>
     <foreignObject id=moved width=50 height=50 transform="translate(200 5) scale(2)"><div id=in_moved style="width: 10px; height: 10px"></div></foreignObject>
     <foreignObject id=padded width=50 height=50 style="padding: 5px; border: 1px solid; margin: 3px"><div id=in_padded>A</div></foreignObject>
     <foreignObject id=negative width=-10 height=50><div id=in_negative>A</div></foreignObject>
     <foreignObject id=positioned x=100 y=100 width=100 height=100><div id=absolute style="position: absolute; right: 0; bottom: 0; width: 10px; height: 10px"></div>
       <div id=fixed style="position: fixed; left: 5px; top: 6px; width: 10px; height: 10px"></div></foreignObject>
     <foreignObject id=flex width=100 height=40 style="display: flex"><i id=item style="flex: 1"></i><i id=item2 style="flex: 1; height: 9px"></i></foreignObject>
     <foreignObject id=none width=10 height=10 style="display: none"><div id=in_none>A</div></foreignObject>
     <foreignObject id=contents width=10 height=10 style="display: contents"><div id=in_contents>A</div></foreignObject>
     <pattern><foreignObject id=in_pattern width=10 height=10><div id=in_in_pattern>A</div></foreignObject></pattern>
     <g id=around><foreignObject x=300 width=10 height=10><div style="width: 90px; height: 90px"></div></foreignObject></g>
     <foreignObject id=text_alone x=5 width=100 height=20>ABAB</foreignObject>`,
    html,
  );
  await markup(
    "foreign objects in a viewBox",
    `<g transform="translate(10 0)"><foreignObject id=foreign x=10 y=20 width=100 height=50 style="font-size: 10px">
       <div id=div style="width: 50%; height: 1em">AB</div><svg id=inner width=20 height=20 viewBox="0 0 10 10"><rect id=rect width="50%" height=5 /></svg>
     </foreignObject></g>`,
    (e) => `${html(e)}${e.getCTM ? ` | ${matrix(e.getCTM())} | ${matrix(e.getScreenCTM())}` : ""}`,
    `viewBox="0 0 200 100"`,
  );
  await changed(
    "foreign objects with a zoom",
    `<foreignObject id=foreign x=10 y=20 width=100 height=50><div id=div style="width: 50%; height: 10px"></div>
       <svg id=inner width=20 height=20><rect id=rect width=5 height=5 /></svg></foreignObject>`,
    (_, svg) => {
      svg.style.zoom = 2;
      return each(svg, (e) => `${html(e)}${e.getScreenCTM ? ` | ${matrix(e.getScreenCTM())}` : ""}`);
    },
  );
  await changed(
    "changes of a foreign object",
    `<foreignObject id=foreign x=10 y=20 width=100 height=50><div id=div>ABAB ABAB</div></foreignObject>`,
    (id, svg) => {
      const e = id("foreign");
      const found = steps(id("div"), {
        "a width": () => e.setAttribute("width", 60),
        "a place": () => (e.setAttribute("x", 1), e.setAttribute("y", 2)),
        "a transform": () => e.setAttribute("transform", "scale(2)"),
        "a width by CSS": () => (e.style.width = "200px"),
        "a zoom": () => (svg.style.zoom = 2),
        "a zoom of its own": () => ((svg.style.zoom = ""), (e.style.zoom = 2)),
        "a height in it": () => ((e.style.zoom = ""), (id("div").style.height = "90px")),
        "a viewBox": () => svg.setAttribute("viewBox", "0 0 100 50"),
      });
      return { ...found, itself: box(e) };
    },
  );
  await changed(
    "hits in foreign objects",
    `<rect id=back width=400 height=200 />
     <foreignObject id=foreign x=10 y=10 width=100 height=50><div id=div style="width: 50px; height: 20px"></div>
       <div id=tall style="width: 20px; height: 100px"></div></foreignObject>
     <foreignObject id=open x=150 y=10 width=50 height=20 style="overflow: visible"><div id=over style="width: 20px; height: 100px"></div></foreignObject>
     <foreignObject id=turned x=0 y=0 width=40 height=20 transform="translate(300 10) rotate(90)"><div id=in_turned style="width: 20px; height: 20px"></div></foreignObject>
     <foreignObject id=layered x=220 y=10 width=40 height=40><div id=low style="position: relative; z-index: 1; height: 20px"></div>
       <div id=high style="position: relative; z-index: 2; height: 20px; margin-top: -20px"></div></foreignObject>
     <clipPath id=clip><rect x=10 y=100 width=20 height=20 /></clipPath>
     <foreignObject id=clipped x=10 y=100 width=50 height=50 clip-path="url(#clip)"><div id=in_clipped style="height: 50px"></div></foreignObject>
     <foreignObject id=off x=100 y=100 width=50 height=50 pointer-events=none><div id=in_off style="width: 20px; height: 20px"></div>
       <div id=on style="pointer-events: auto; width: 20px; height: 20px"></div></foreignObject>
     <foreignObject id=lower x=160 y=140 width=40 height=40><div id=in_lower style="height: 40px; position: relative; z-index: 9"></div></foreignObject>
     <rect id=above x=160 y=140 width=20 height=40 />`,
    () => ({
      plain: hits("5,5 20,20 80,20 20,40 80,40 20,70"),
      open: hits("160,20 180,20 160,60"),
      turned: hits("290,20 290,40 310,20"),
      layered: hits("230,20 230,40"),
      clipped: hits("20,110 40,110 20,130"),
      off: hits("110,110 110,130 140,110"),
      order: hits("170,150 190,150"),
      all: names(document.elementsFromPoint(20, 20)),
    }),
  );

  await changed(
    "hits in a foreign object that scrolls",
    `<foreignObject width=3000 height=3000><div id=top style="width: 3000px; height: 1500px"></div><div id=bottom style="height: 1500px"></div></foreignObject>`,
    (id, svg) => {
      const scroller = document.createElement("div");
      scroller.style.cssText = "width: 300px; height: 300px; overflow: auto; scrollbar-width: none";
      svg.before(scroller);
      scroller.append(svg);
      svg.setAttribute("width", 3000);
      svg.setAttribute("height", 3000);
      const before = hits("150,150");
      scroller.scrollTop = 2000;
      return `${before} ${hits("150,150")} ${rect(id("bottom").getBoundingClientRect())}`;
    },
  );

  // Text on a path. Each character's place and turn, and what the element reads.
  const places = (e) =>
    Array.from({ length: e.getNumberOfChars() }, (_, i) =>
      tried(() => `${point(e.getStartPositionOfChar(i))} ${point(e.getEndPositionOfChar(i))} @${near(e.getRotationOfChar(i))}`),
    ).join(" | ");
  const paths = `<defs><path id=p_line d="M10 50H210" /><path id=p_short d="M10 50h30" /><path id=p_corner d="M10 50h40v60" />
     <path id=p_back d="M210 50H10" /><path id=p_moved d="M0 0H200" transform="translate(20 80)" /><path id=p_empty />
     <path id=p_measured d="M10 50H210" pathLength=100 /><path id=p_closed d="M50 50h40v40h-40z" /><rect id=p_rect x=10 y=50 width=60 height=40 />
     <path id=p_two d="M10 50h30M10 100h60" /></defs>`;
  const along = (title, texts) =>
    changed(title, paths + Object.entries(texts).map(([id, text]) => `<text id=${id}>${text}</text>`).join(""), (id) =>
      Object.fromEntries(Object.keys(texts).map((key) => [key, places(id(key))])),
    );
  await along("places on paths", {
    on_line: `<textPath href="#p_line">ABA</textPath>`,
    xlink: `<textPath xlink:href="#p_line">AB</textPath>`,
    on_corner: `<textPath href="#p_corner">ABAA</textPath>`,
    backwards: `<textPath href="#p_back">AB</textPath>`,
    on_moved: `<textPath href="#p_moved">AB</textPath>`,
    on_closed: `<textPath href="#p_closed">AAAAAAAAA</textPath>`,
    on_two: `<textPath href="#p_two">AAAAA</textPath>`,
    too_long: `<textPath href="#p_short">AAA</textPath>`,
    on_rect: `<textPath href="#p_rect">AB</textPath>`,
    on_empty: `<textPath href="#p_empty">AB</textPath>`,
    missing: `<textPath href="#nothing">AB</textPath>`,
    no_href: `<textPath>AB</textPath>`,
  });
  await along("where a text starts on a path", {
    number: `<textPath href="#p_line" startOffset=20>AB</textPath>`,
    percent: `<textPath href="#p_line" startOffset="50%">AB</textPath>`,
    negative: `<textPath href="#p_line" startOffset=-15>AAA</textPath>`,
    past_end: `<textPath href="#p_line" startOffset=190>ABA</textPath>`,
    measured: `<textPath href="#p_measured" startOffset=50>AB</textPath>`,
    measured_percent: `<textPath href="#p_measured" startOffset="25%">AB</textPath>`,
    em: `<textPath href="#p_line" startOffset=2em>AB</textPath>`,
    middle: `<textPath href="#p_line" startOffset=100 text-anchor=middle>AB</textPath>`,
    end: `<textPath href="#p_line" startOffset="100%" text-anchor=end>AB</textPath>`,
  });
  await along("other places with text on a path", {
    before_after: `A<textPath href="#p_line">A</textPath>B`,
    two: `<textPath href="#p_line">A</textPath><textPath href="#p_back">B</textPath>`,
    text_x: `<textPath href="#p_line">AB</textPath>`,
    spans: `<textPath href="#p_line">A<tspan dx=10 dy=5>B</tspan>A</textPath>`,
    span_xy: `<textPath href="#p_line">A<tspan x=60 y=9>B</tspan>A</textPath>`,
    rotated: `<textPath href="#p_line"><tspan rotate=30>AB</tspan></textPath>`,
    in_link: `<a href="#"><textPath href="#p_line">AB</textPath></a>`,
    link_in: `<textPath href="#p_line">A<a href="#">B</a></textPath>`,
    in_span: `<tspan><textPath href="#p_line">AB</textPath></tspan>`,
    nested: `<textPath href="#p_line">A<textPath href="#p_back">B</textPath></textPath>`,
    length: `<textPath href="#p_line" textLength=100>ABA</textPath>`,
    length_glyphs: `<textPath href="#p_line" textLength=80 lengthAdjust=spacingAndGlyphs>AA</textPath>`,
    stretched: `<textPath href="#p_corner" method=stretch spacing=exact>AAA</textPath>`,
    right: `<textPath href="#p_line" side=right>AB</textPath>`,
    raised: `<textPath href="#p_corner" dominant-baseline=hanging>AAA</textPath>`,
    shifted: `<textPath href="#p_line"><tspan baseline-shift=10>A</tspan></textPath>`,
    spaced: `<textPath href="#p_line" letter-spacing=5>ABA</textPath>`,
    right_to_left: `<textPath href="#p_line" direction=rtl unicode-bidi=bidi-override>AB</textPath>`,
  });
  await changed(
    "boxes and hits of text on a path",
    `${paths}<text id=text><textPath id=path href="#p_line">AB</textPath></text><text id=down><textPath id=down_path href="#p_corner" startOffset=50>AA</textPath></text>
     <text id=hidden><textPath id=hidden_path href="#p_short">AAA</textPath></text>`,
    (id) => ({
      ...Object.fromEntries(["text", "path", "down", "down_path", "hidden", "hidden_path"].map((key) => [key, `${box(id(key))} ${near(id(key).getComputedTextLength())}`])),
      extents: [0, 1].map((i) => rect(id("text").getExtentOfChar(i))).join(" | "),
      at: [[20, 45], [35, 45], [60, 45]].map(([x, y]) => id("text").getCharNumAtPosition(new DOMPoint(x, y))).join(" "),
      hits: hits("20,45 35,45 55,80 300,150"),
    }),
  );
  await changed(
    "changes of text on a path",
    `${paths}<text id=text><textPath id=on href="#p_line">AB</textPath></text>`,
    (id) => {
      const text = id("text");
      const found = { start: places(text) };
      const then = (key, change) => (change(), (found[key] = places(text)));
      then("the path", () => id("p_line").setAttribute("d", "M0 100V0"));
      then("a transform of the path", () => id("p_line").setAttribute("transform", "translate(5 5)"));
      then("a start", () => id("on").setAttribute("startOffset", 30));
      then("another path", () => id("on").setAttribute("href", "#p_back"));
      then("no path there", () => id("on").setAttribute("href", "#late"));
      then("its ID", () => (id("p_corner").id = "late"));
      then("the path gone", () => id("late").remove());
      then("a text", () => (id("on").setAttribute("href", "#p_moved"), (id("on").textContent = "BBB")));
      return found;
    },
  );
  // Chrome places the text again for a new style of its path only if the path is in a resource, such as a <clipPath>.
  await changed(
    "a text whose path has another style",
    `<style>.moved { d: path("M60 60h200") }</style><defs><path id=line d="M10 10h200" /></defs><clipPath><path id=in_clip d="M10 10h200" /></clipPath>
     <text id=text><textPath href="#line">AB</textPath></text><text id=other><textPath href="#in_clip">AB</textPath></text>`,
    (id) => {
      const start = (key) => ((p) => `${near(p.x)},${near(p.y)}`)(id(key).getStartPositionOfChar(0));
      const found = {};
      const then = (key, change) => (["line", "in_clip"].forEach((path) => change(id(path))), (found[key] = `${start("text")} | ${start("other")}`));
      then("start", () => {});
      then("a d", (path) => path.style.setProperty("d", 'path("M30 30h200")'));
      then("a layout of the text", () => id("text").setAttribute("dx", 1));
      then("a class", (path) => (path.removeAttribute("style"), path.setAttribute("class", "moved")));
      then("a transform", (path) => (path.style.transform = "translate(5px, 7px)"));
      then("an attribute", (path) => (path.removeAttribute("style"), path.removeAttribute("class"), path.setAttribute("d", "M70 70h200")));
      return found;
    },
  );
  await changed(
    "what a page reads of texts in an svg",
    `<text id=text>AB<tspan>A</tspan></text><text id=on><textPath id=path href="#p_line">BA</textPath></text>${paths}<defs><text id=in_defs>AAA</text></defs>
     <use href="#in_defs" /><foreignObject width=100 height=50><p>BB</p><p>B</p></foreignObject><title>AAAA</title>`,
    (id, svg) => {
      const selected = (node) => {
        getSelection().selectAllChildren(node);
        return getSelection().toString();
      };
      const found = { inner: svg.parentNode.innerText, text: selected(id("text")), path: selected(id("path")), all: selected(svg), defs: selected(id("in_defs")) };
      getSelection().removeAllRanges();
      return found;
    },
  );
  await changed(
    "what an IntersectionObserver gets",
    `<defs><rect id=rect width=40 height=40 /></defs>
     <foreignObject id=foreign x=10 y=20 width=50 height=40 transform="translate(0 10) scale(2)">
       <div id=cut style="margin: 30px 35px 0; width: 30px; height: 20px"></div>
       <div id=fixed style="position: fixed; left: 45px; top: 0; width: 10px; height: 10px"></div></foreignObject>
     <foreignObject id=open x=200 y=20 width=50 height=40 style="overflow: visible">
       <div id=outside style="margin: 30px 35px 0; width: 30px; height: 20px"></div></foreignObject>
     <image id=image x=350 y=150 width=100 height=100 /><use id=use href="#rect" x=380 y=90 /><foreignObject id=unsized></foreignObject>`,
    async (id) => {
      const text = ({ boundingClientRect, intersectionRect, intersectionRatio, isIntersecting }) =>
        `${rect(boundingClientRect)} | ${rect(intersectionRect)} | ${near(intersectionRatio)} ${isIntersecting}`;
      const seen = (keys, root) =>
        new Promise((done) => {
          const observer = new IntersectionObserver(
            (entries) => {
              observer.disconnect();
              done(Object.fromEntries(entries.map((e) => [e.target.id, root ? `${text(e)} in ${rect(e.rootBounds)}` : text(e)])));
            },
            { root },
          );
          for (const key of keys) observer.observe(id(key));
        });
      const all = await seen(["foreign", "cut", "fixed", "open", "outside", "image", "use", "unsized"], null);
      return { ...all, in_foreign: await seen(["cut", "fixed"], id("foreign")), in_open: await seen(["outside"], id("open")) };
    },
  );
  return JSON.stringify(cases);
}
