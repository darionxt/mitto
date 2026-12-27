// What points and rects hit in SVG, which tests/test_page_svg_hits.py runs in a Page and compares with what Chrome 157
// gave for the same script, in tests/data/svg_hit_cases.json. Its value is a function of a font, in base 64, which gives
// the record as JSON: what each case gave, by name. At 20px, an A of the font is 20 pixels wide and a B is 10, and both
// reach from 16 pixels above the baseline to 4 below it. No point lies close to an edge that hangs on rounding.

(font) => {
  const face = new FontFace("Test", Uint8Array.from(atob(font), (c) => c.charCodeAt(0)).buffer);
  document.fonts.add(face);

  const cases = {};
  const near = (v) => Math.round(v * 1000) / 1000 || 0;
  const rect = (r) => `${near(r.x)},${near(r.y)} ${near(r.width)}x${near(r.height)}`;
  const name = (e) => (e === null ? "null" : e.id || e.localName);
  const names = (list) => Array.from(list, name).join(" ");
  // A case of markup in an svg at 0,0, of 400 by 200 pixels: what `run` gives, which may change the markup.
  const changed = (title, html, run, attributes = `style="display: block"`) => {
    const root = document.createElement("div");
    root.style.cssText = "position: absolute; left: 0; top: 0; font: 20px/1 Test";
    document.body.append(root);
    try {
      root.innerHTML = `<svg width=400 height=200 ${attributes}>${html}</svg>`;
      cases[title] = run((id) => root.querySelector(`#${id}`), root.firstChild);
    } catch (e) {
      cases[title] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // What each of the points hits, written "x,y x,y".
  const hits = (points) =>
    points.split(" ").map((point) => name(document.elementFromPoint(...point.split(",").map(Number)))).join(" ");
  const hit = (title, html, points, attributes) =>
    changed(title, html, () => Object.fromEntries(Object.entries(points).map(([key, at]) => [key, hits(at)])), attributes);

  hit(
    "dashes",
    `<g fill=none stroke=black stroke-width=10>
       <line id=even y1=10 x2=100 y2=10 stroke-dasharray="10 5" />
       <line id=odd y1=30 x2=100 y2=30 stroke-dasharray="10 5 20" />
       <line id=negative y1=50 x2=100 y2=50 stroke-dasharray=20 stroke-dashoffset=-5 />
       <line id=percent y1=70 x2=100 y2=70 stroke-dasharray="5%" />
       <line id=measured y1=90 x2=100 y2=90 stroke-dasharray="1 2" pathLength=10 />
       <line id=no_length y1=110 x2=100 y2=110 stroke-dasharray="1 2" pathLength=0 />
       <line id=zeros y1=130 x2=100 y2=130 stroke-dasharray="0 0" />
       <line id=round x1=150 y1=10 x2=250 y2=10 stroke-dasharray="0 20" stroke-linecap=round />
       <line id=square x1=150 y1=30 x2=250 y2=30 stroke-dasharray="10 20" stroke-linecap=square />
       <path id=closed d="M150 50h50v50h-50z" stroke-dasharray="40 20" />
       <circle id=circle cx=300 cy=50 r=40 stroke-dasharray=1 pathLength=4 />
       <rect id=rect x=150 y=130 width=100 height=50 stroke-dasharray=30 />
     </g>`,
    {
      even: "5,10 12,10 17,10 27,10",
      odd: "5,30 12,30 25,30 40,30 47,30 60,30 75,30",
      negative: "2,50 15,50 35,50 55,50",
      percent: "8,70 24,70 40,70",
      measured: "5,90 20,90 35,90",
      no_length: "5,110 50,110",
      zeros: "5,130 50,130",
      round: "147,10 153,10 160,10 167,10",
      square: "147,30 163,30 170,30 177,30",
      closed: "160,50 193,50 200,55 200,70 200,95 190,100 170,100 150,95 150,80 150,60",
      circle: "328,78 272,78 272,22 328,22",
      rect: "165,130 195,130 225,130 250,145 250,160",
    },
  );
  hit(
    "ends and joins of strokes",
    `<g fill=none stroke=black stroke-width=20>
       <path id=butt d="M20 20h30" /><path id=square d="M80 20h30" stroke-linecap=square />
       <path id=round d="M140 20h30" stroke-linecap=round /><path id=dot d="M200 20z" stroke-linecap=round />
       <path id=no_dot d="M230 20z" />
       <path id=miter d="M20 90v-30h30" /><path id=bevel d="M80 90v-30h30" stroke-linejoin=bevel />
       <path id=round_join d="M140 90v-30h30" stroke-linejoin=round />
       <path id=limited d="M200 90v-30h30" stroke-miterlimit=1 />
       <path id=long_miter d="M260 90l5 -30l5 30" stroke-width=4 stroke-miterlimit=10 />
       <rect id=beveled_rect x=20 y=120 width=30 height=30 stroke-linejoin=bevel />
       <rect id=mitered_rect x=80 y=120 width=30 height=30 />
     </g>`,
    {
      ends: "12,20 72,20 71,11 132,20 131,11 205,20 230,20",
      joins: "11,51 71,51 131,51 191,51 265,50",
      rects: "11,111 71,111 35,135 95,135",
    },
  );
  hit(
    "strokes that do not scale",
    `<g transform="scale(10)" fill=none stroke=black stroke-width=4 vector-effect=non-scaling-stroke>
       <rect id=rect x=1 y=1 width=4 height=4 vector-effect=non-scaling-stroke />
       <circle id=circle cx=10 cy=3 r=2 vector-effect=non-scaling-stroke />
       <line id=dashed x1=15 y1=1 x2=25 y2=1 vector-effect=non-scaling-stroke stroke-dasharray=20 />
       <line id=scaled x1=15 y1=10 x2=25 y2=10 />
     </g>
     <g transform="scale(4 1)"><line id=skewed x1=70 y1=100 x2=90 y2=120 stroke=black stroke-width=10
        vector-effect=non-scaling-stroke /></g>`,
    {
      rect: "9,30 11,30 13,30 30,30",
      circle: "81,30 83,30 100,30 119,30",
      dashed: "155,10 175,10 195,10 155,13",
      scaled: "155,85 155,115 155,125",
      skewed: "320,110 320,105 320,104 310,110",
    },
  );
  hit(
    "paints",
    `<linearGradient id=gradient /><pattern id=pattern width=10 height=10></pattern><defs id=defs></defs>
     <g stroke=none>
       <rect id=with_gradient width=20 height=20 fill="url(#gradient)" />
       <rect id=with_pattern x=20 width=20 height=20 fill="url(#pattern)" />
       <rect id=with_missing x=40 width=20 height=20 fill="url(#missing)" />
       <rect id=with_missing_or_none x=60 width=20 height=20 fill="url(#missing) none" />
       <rect id=with_missing_or_red x=80 width=20 height=20 fill="url(#missing) red" />
       <rect id=with_defs x=100 width=20 height=20 fill="url(#defs)" />
       <rect id=with_transparent x=120 width=20 height=20 fill=transparent />
       <rect id=with_fill_opacity x=140 width=20 height=20 fill-opacity=0 />
       <rect id=with_opacity x=160 width=20 height=20 opacity=0 />
       <rect id=with_context x=180 width=20 height=20 fill=context-fill />
       <rect id=all_with_missing x=200 width=20 height=20 fill="url(#missing)" pointer-events=all />
       <rect id=hidden x=220 width=20 height=20 visibility=hidden />
       <rect id=painted_hidden x=240 width=20 height=20 visibility=hidden pointer-events=painted />
       <rect id=unstroked x=270 y=5 width=20 height=20 fill=none stroke-width=10 pointer-events=stroke />
       <rect id=no_width x=310 y=5 width=20 height=20 fill=none stroke=red stroke-width=0 pointer-events=stroke />
     </g>`,
    {
      fills: "10,10 30,10 50,10 70,10 90,10 110,10 130,10 150,10 170,10 190,10 210,10 230,10 250,10",
      strokes: "266,15 274,15 280,15 310,15",
    },
  );
  hit(
    "what lies over what",
    `<rect id=back width=100 height=100 />
     <g id=group opacity=.5 transform="translate(10 10)"><rect id=in_group width=30 height=30 /></g>
     <circle id=turned r=10 cx=50 transform="rotate(90)" />
     <svg id=nested x=100 y=20 width=50 height=50 viewBox="0 0 100 100"><rect id=in_nested width=150 height=50 /></svg>
     <svg id=open x=200 y=20 width=50 height=50 overflow=visible><rect id=in_open width=70 height=50 /></svg>
     <svg id=boxed x=300 y=20 width=50 height=50 pointer-events=bounding-box><rect id=in_boxed width=20 height=20 /></svg>
     <g id=bounded pointer-events=bounding-box><rect id=first x=300 y=100 width=10 height=10 pointer-events=none />
       <rect id=last x=340 y=140 width=10 height=10 pointer-events=none /></g>
     <g transform="scale(0)"><rect id=flat width=400 height=400 /></g>
     <defs><rect id=in_defs width=400 height=400 /></defs><symbol><rect id=in_symbol width=400 height=400 /></symbol>
     <switch><rect id=chosen x=200 y=100 width=20 height=20 /><rect id=passed x=200 y=100 width=40 height=20 /></switch>
     <a id=link href="#x"><rect id=in_link x=250 y=100 width=20 height=20 /></a>`,
    {
      group: "5,5 15,15 45,45",
      turned: "5,45 5,55 15,50",
      nested: "110,30 140,40 110,50 160,30",
      open: "210,30 260,30 280,30",
      boxed: "310,30 335,60",
      bounded: "305,105 325,125 345,145 355,145",
      others: "205,105 230,105 255,105 390,190",
    },
  );
  changed(
    "all that is at a point",
    `<rect id=back width=100 height=100 /><g id=group><rect id=over width=50 height=50 /></g>
     <text id=text x=10 y=40>A<tspan id=span>AA</tspan></text><g id=box pointer-events=bounding-box>
       <circle id=in_box cx=80 cy=80 r=10 /></g>`,
    () =>
      Object.fromEntries(
        [[5, 5], [15, 30], [35, 30], [80, 80], [72, 72], [150, 150]].map(([x, y]) => [
          `${x},${y}`,
          names(document.elementsFromPoint(x, y)),
        ]),
      ),
  );
  hit(
    "an svg with a box",
    `<rect id=rect x=-20 y=-20 width=60 height=60 /><rect id=far x=90 y=0 width=100 height=20 />`,
    { inside: "5,30 12,30 20,30 40,30 80,30 105,30", around: "105,15 135,15" },
    `style="display: block; width: 80px; height: 80px; border: 10px solid; padding: 10px; overflow: hidden"`,
  );
  hit(
    "an svg that shows its overflow",
    `<rect id=rect x=-20 y=-20 width=60 height=60 /><rect id=far x=90 y=0 width=100 height=20 />`,
    { inside: "25,35 32,35 40,40 60,75", around: "15,15 125,45 160,45 160,65" },
    `style="display: block; width: 80px; height: 80px; margin: 20px; border: 10px solid; overflow: visible"`,
  );
  // A square that a clip path cuts, in a place of its own in a row.
  const cell = (y) => (id, i) =>
    `<g transform="translate(${i * 40} ${y})"><rect id=by_${id} width=40 height=40 clip-path="url(#${id})" /></g>`;
  hit(
    "clip paths",
    `<clipPath id=moved transform="translate(20)"><rect width=20 height=40 /></clipPath>
     <clipPath id=box_units clipPathUnits=objectBoundingBox transform="translate(10)"><rect width=.5 height=1 /></clipPath>
     <clipPath id=two><rect width=10 height=40 /><rect x=30 width=10 height=40 /></clipPath>
     <clipPath id=hidden><rect width=20 height=40 visibility=hidden /><rect x=20 width=20 height=40 display=none /></clipPath>
     <clipPath id=group><g><rect width=20 height=40 /></g></clipPath>
     <clipPath id=contents><g style="display: contents"><rect width=20 height=40 /></g></clipPath>
     <clipPath id=even><path clip-rule=evenodd fill-rule=nonzero d="M0 0h40v40h-40zM10 10h20v20h-20z" /></clipPath>
     <clipPath id=not_even><path clip-rule=nonzero fill-rule=evenodd d="M0 0h40v40h-40zM10 10h20v20h-20z" /></clipPath>
     <clipPath id=stroked><rect x=10 y=10 width=20 height=20 fill=none stroke=red stroke-width=10 /></clipPath>
     <clipPath id=text><text y=30>A</text></clipPath>
     <clipPath id=text_without_events><text y=30 pointer-events=none>A</text></clipPath>
     <clipPath id=rect_without_events><rect width=20 height=40 pointer-events=none /></clipPath>
     <clipPath id=clipped clip-path="url(#moved)"><rect width=30 height=40 /></clipPath>
     <clipPath id=clipped_child><rect width=40 height=40 clip-path="url(#moved)" /></clipPath>
     <clipPath id=self clip-path="url(#self)"><rect width=20 height=40 /></clipPath>
     <clipPath id=self_child><rect width=20 height=40 clip-path="url(#self_child)" /></clipPath>
     <clipPath id=ping clip-path="url(#pong)"><rect width=20 height=40 /></clipPath>
     <clipPath id=pong clip-path="url(#ping)"><rect x=10 width=30 height=40 /></clipPath>
     ${["moved", "box_units", "two", "hidden", "group", "even", "not_even", "stroked", "text", "clipped"].map(cell(0)).join("")}
     ${["clipped_child", "self", "self_child", "ping", "missing", "by_two", "contents"].map(cell(50)).join("")}
     ${["text_without_events", "rect_without_events"].map(cell(150)).join("")}
     <g transform="translate(0 100)"><g clip-path="url(#moved)"><rect id=in_moved width=40 height=20 /></g></g>
     <g clip-path="url(#nothing)"><rect id=in_nothing y=130 width=40 height=20 /></g>
     <clipPath id=nothing></clipPath>`,
    {
      moved: "10,20 30,20",
      box_units: "45,20 55,20 65,20",
      two: "85,20 100,20 115,20",
      hidden: "130,20 150,20",
      group: "170,20",
      even: "205,20 220,20",
      not_even: "245,20 260,20",
      stroked: "283,20 288,20 300,20",
      text: "325,10 325,20 345,20 325,36",
      clipped: "370,20 385,20 395,20",
      clipped_child: "10,70 30,70",
      self: "50,70 70,70",
      self_child: "90,70 110,70",
      ping: "125,70 135,70 150,70",
      missing: "170,70",
      by_two: "210,70",
      contents: "250,70 270,70",
      without_events: "5,170 45,170 65,170",
      groups: "10,110 30,110 10,140",
    },
  );
  changed(
    "clip paths of boxes",
    `<clipPath id=user><circle cx=20 cy=20 r=20 /></clipPath>
     <clipPath id=boxed clipPathUnits=objectBoundingBox><circle cx=.5 cy=.5 r=.5 /></clipPath>
     <clipPath id=text><text y=30>A</text></clipPath>
     <clipPath id=text_without_events><text y=30 pointer-events=none>A</text></clipPath>
     <clipPath id=rect_without_events><rect width=20 height=40 pointer-events=none /></clipPath>`,
    (_, svg) => {
      const boxes = document.createElement("div");
      boxes.style.cssText = "position: absolute; left: 0; top: 0; width: 400px";
      boxes.innerHTML = `<style>.b { position: absolute; top: 10px; width: 40px; height: 40px; background: red }</style>
        <div id=by_user class=b style="left: 10px; clip-path: url(#user)"></div>
        <div id=by_boxed class=b style="left: 60px; clip-path: url(#boxed)"></div>
        <div id=zoomed class=b style="left: 55px; top: 5px; zoom: 2; clip-path: url(#user)"></div>
        <div id=layer class=b style="left: 210px; transform: translate(0); clip-path: url(#boxed)"><i id=in_layer
          style="position: absolute; width: 40px; height: 40px"></i></div>
        <div id=by_text class=b style="left: 260px; clip-path: url(#text)"></div>
        <div id=by_text_without_events class=b style="left: 310px; clip-path: url(#text_without_events)"></div>
        <div id=by_rect_without_events class=b style="left: 360px; clip-path: url(#rect_without_events)"></div>
        <span id=inline style="position: relative; top: 100px; clip-path: url(#boxed)">AAAA</span>`;
      svg.parentNode.append(boxes);
      return {
        user: hits("12,12 30,30 48,48"),
        boxed: hits("62,12 80,30"),
        zoomed: hits("114,14 150,50 180,80"),
        layer: hits("212,12 230,30"),
        text: hits("265,30 285,30"),
        without_events: hits("315,30 365,30 385,30"),
        inline: hits("3,103 40,110"),
      };
    },
  );
  hit(
    "clip paths of shapes and boxes",
    `<g stroke=black stroke-width=10>
       <rect id=circle x=10 y=10 width=40 height=40 style="clip-path: circle(closest-side)" />
       <rect id=fill_circle x=70 y=10 width=40 height=40 style="clip-path: circle(closest-side) fill-box" />
       <rect id=fill x=130 y=10 width=40 height=40 style="clip-path: fill-box" />
       <rect id=stroke x=190 y=10 width=40 height=40 style="clip-path: stroke-box" />
       <rect id=view x=360 y=10 width=60 height=40 style="clip-path: inset(0 20px 0 0) view-box" />
       <rect id=path x=10 y=70 width=40 height=40 style="clip-path: path('M0 0h20v20h-20z')" />
     </g>
     <text id=text x=70 y=90 style="clip-path: inset(0 50% 0 0)">AA</text>`,
    {
      circle: "7,30 12,30 13,13 20,20 30,30",
      fill_circle: "67,30 72,30 73,13 80,20 90,30",
      fill: "127,30 133,30",
      stroke: "187,30 193,30",
      view: "370,30 385,30",
      path: "10,70 30,90",
      text: "75,85 105,85",
    },
  );
  hit(
    "text",
    `<text id=plain y=20>AB<tspan id=span>A</tspan></text>
     <text id=placed y=50 x="0 50 100">AAA</text>
     <text id=turned y=80 x="20 60" rotate="0 90">AA</text>
     <text id=slanted transform="translate(100 60) rotate(45)">AAAA</text>
     <text id=box x="200 260" y="20 60" pointer-events=bounding-box>AA</text>
     <text id=box_span x="300" y="20">A<tspan id=in_box_span x="300 360" y="60 90" pointer-events=bounding-box>AA</tspan></text>
     <text id=none y=120 pointer-events=none>A<tspan id=not_none pointer-events=all>A</tspan></text>
     <text id=unfilled y=150 fill=none>A</text><text id=unfilled_stroke x=40 y=150 fill=none stroke=red>A</text>
     <text id=unfilled_fill x=80 y=150 fill=none pointer-events=fill>A</text>
     <text id=unfilled_stroke_only x=120 y=150 fill=none pointer-events=stroke>A</text>
     <text id=hidden x=160 y=150 visibility=hidden>A</text>
     <text id=hidden_fill x=200 y=150 visibility=hidden pointer-events=fill>A</text>
     <text id=stretched x=240 y=150 textLength=100 lengthAdjust=spacingAndGlyphs>AA</text>
     <g transform="scale(20)"><text id=small x=1 y=9 style="font-size: 1px">A</text></g>`,
    {
      plain: "10,10 25,10 35,10 55,10 10,2 10,26",
      placed: "10,40 30,40 60,40 110,40",
      turned: "30,70 58,95 68,95 90,75",
      slanted: "120,75 140,60 90,75",
      box: "210,10 230,40 270,50 290,20",
      box_span: "310,10 330,70 370,85 330,20",
      none: "10,110 30,110",
      paints: "10,140 50,140 90,140 130,140 170,140 210,140",
      stretched: "300,140",
      small: "30,170 45,170",
    },
  );
  // Where the caret is that each of the points gives.
  const carets = (points) =>
    Object.fromEntries(
      points.map(([x, y]) => {
        const caret = document.caretPositionFromPoint(x, y);
        const node = caret?.offsetNode;
        return [`${x},${y}`, caret ? `${node.nodeType === 3 ? `text of ${name(node.parentNode)}` : name(node)} ${caret.offset}` : "null"];
      }),
    );
  changed(
    "carets in text",
    `<text id=plain y=20>AB<tspan id=span>A</tspan></text>
     <text id=placed y=60 x="0 50 100">AAA</text>
     <text id=turned y=100 x="20 60" rotate="0 90">AA</text>
     <text id=slanted transform="translate(200 20) rotate(90)">AAAA</text>
     <text id=box x="200 360" y=150 pointer-events=bounding-box>AA</text>
     <rect id=rect x=300 y=20 width=20 height=20 />`,
    () =>
      carets([
        [2, 15], [18, 15], [22, 15], [28, 15], [33, 15], [48, 15], [3, 55], [16, 55], [53, 55], [115, 55], [22, 95], [68, 103],
        [68, 117], [205, 23], [205, 38], [205, 105], [240, 145], [320, 145], [378, 145], [310, 30], [150, 180],
      ]),
  );
  changed(
    "carets beside texts that are not drawn",
    `<defs><text id=in_defs y=20>A</text></defs><defs><g><text id=in_group_in_defs x=380 y=20>A</text></g></defs>
     <clipPath><text id=in_clip_path y=190>A</text></clipPath>
     <marker><text id=in_marker x=380 y=190>A</text></marker>
     <text id=drawn x=250 y=105>A</text>`,
    () => carets([[40, 10], [350, 10], [40, 190], [350, 190]]),
  );
  changed(
    "points in shapes",
    `<path id=star d="M0 0h40v40h-40zM10 10h20v20h-20z" /><path id=star_even fill-rule=evenodd d="M0 0h40v40h-40zM10 10h20v20h-20z" />
     <circle id=circle r=10 fill=none transform="translate(100 100)" stroke-width=4 />
     <line id=line x2=100 stroke-width=10 stroke-dasharray=10 /><rect id=measured width=100 height=50 pathLength=30 stroke-dasharray=1 />
     <rect id=unscaled width=10 height=10 transform="scale(10)" vector-effect=non-scaling-stroke stroke-width=10 />
     <defs><rect id=in_defs width=10 height=10 /></defs><rect id=none width=10 height=10 style="display: none" />
     <rect id=empty width=0 height=10 /><path id=open d="M0 0h10v10" /><path id=no_path />`,
    (byId, svg) => {
      const at = (e, points) =>
        points
          .map(([x, y]) => {
            const point = svg.createSVGPoint();
            point.x = x;
            point.y = y;
            return `${+e.isPointInFill(point)}${+e.isPointInStroke(new DOMPoint(x, y))}`;
          })
          .join(" ");
      const read = (id, ...points) => at(byId(id), points);
      const tried = (run) => {
        try {
          return run();
        } catch (e) {
          return `${e.name}: ${e.message}`;
        }
      };
      return {
        star: read("star", [5, 5], [20, 20], [0, 0], [40, 40], [41, 20]),
        star_even: read("star_even", [5, 5], [20, 20], [10, 20]),
        circle: read("circle", [0, 0], [10, 0], [11.9, 0], [12.1, 0], [8, 8]),
        line: read("line", [5, 4], [15, 0], [25, -4], [5, 6]),
        measured: read("measured", [5, 0], [15, 0], [25, 0], [100, 5]),
        unscaled: read("unscaled", [0, 5], [0.4, 5], [0.6, 5], [5, 5]),
        in_defs: read("in_defs", [5, 5], [0, 0]),
        none: read("none", [5, 5], [0, 0]),
        empty: read("empty", [0, 5]),
        open: read("open", [8, 2], [2, 8]),
        no_path: read("no_path", [0, 0]),
        odd: [
          tried(() => byId("star").isPointInFill()),
          tried(() => byId("star").isPointInFill({})),
          tried(() => byId("star").isPointInFill({ x: NaN, y: 0 })),
          tried(() => byId("star").isPointInFill({ x: 1e300, y: 0 })),
          tried(() => byId("star").isPointInStroke(null)),
          tried(() => byId("star").isPointInFill(5)),
        ].join(" | "),
      };
    },
  );
  changed(
    "elements in a rect",
    `<rect id=rect x=10 y=10 width=30 height=30 /><g id=group transform="translate(50)">
       <circle id=circle cx=20 cy=20 r=10 /><rect id=silent width=5 height=5 pointer-events=none />
       <path id=stroked d="M10 50h20" fill=none stroke=red stroke-width=10 /><path id=unpainted fill=none d="M10 70h20v20z" />
     </g>
     <svg id=nested x=100 y=0 width=50 height=50 viewBox="0 0 100 100"><rect id=in_nested width=200 height=20 />
       <rect id=outside x=120 width=10 height=10 /></svg>
     <text id=text x=10 y=90>AA<tspan id=span>A</tspan></text><rect id=hidden y=100 width=5 height=5 visibility=hidden />
     <rect id=clipped x=200 y=10 width=40 height=40 style="clip-path: inset(0 50% 0 0)" />
     <rect id=clipped_by_path x=250 y=10 width=40 height=40 clip-path="url(#clip)" />
     <clipPath id=clip><rect id=in_clip x=250 y=10 width=10 height=10 /></clipPath>
     <line id=marked x1=310 y1=10 x2=330 y2=10 stroke=red marker-end="url(#marker)" />
     <marker id=marker markerUnits=userSpaceOnUse markerWidth=20 markerHeight=20><rect id=in_marker width=20 height=20 /></marker>
     <rect id=tagged x=360 y=10 width=20 height=20 style="mask: url(#mask)" /><mask id=mask></mask>`,
    (byId, svg) => {
      const box = (x, y, width, height) => Object.assign(svg.createSVGRect(), { x, y, width, height });
      const all = box(0, 0, 400, 200);
      return {
        all: names(svg.getIntersectionList(all, null)),
        all_enclosed: names(svg.getEnclosureList(all, null)),
        in_group: names(svg.getIntersectionList(all, byId("group"))),
        group_enclosed: names(svg.getEnclosureList(all, byId("group"))),
        in_shape: names(svg.getIntersectionList(all, byId("rect"))),
        nested: names(byId("nested").getIntersectionList(all, null)),
        nested_enclosed: names(byId("nested").getEnclosureList(box(0, 0, 170, 100), null)),
        in_nested_of_root: names(svg.getIntersectionList(box(100, 0, 50, 50), byId("nested"))),
        by_other: names(byId("nested").getIntersectionList(all, byId("group"))),
        corner: names(svg.getIntersectionList(box(0, 0, 11, 11), null)),
        corner_of_circle: names(svg.getIntersectionList(box(58, 8, 4, 4), null)),
        stroke: names(svg.getIntersectionList(box(60, 42, 5, 4), null)),
        edge: names(svg.getIntersectionList(box(0, 0, 10, 10), null)),
        no_size: names(svg.getIntersectionList(box(20, 20, 0, 0), null)),
        unclipped: names(svg.getIntersectionList(box(205, 20, 5, 5), null)),
        clipped: names(svg.getIntersectionList(box(225, 20, 5, 5), null)),
        clipped_by_path: names(svg.getIntersectionList(box(275, 20, 5, 5), null)),
        rects_enclosed: names(svg.getEnclosureList(box(10, 10, 30, 30), null)),
        clipped_enclosed: names(svg.getEnclosureList(box(200, 10, 20, 40), null)),
        clipped_by_path_enclosed: names(svg.getEnclosureList(box(250, 10, 10, 10), null)),
        line_enclosed: names(svg.getEnclosureList(box(300, 0, 45, 40), null)),
        marked_line_enclosed: names(svg.getEnclosureList(box(300, 0, 51, 40), null)),
        intersects: ["rect", "group", "silent", "text", "span", "clip", "marked", "nested"]
          .map((id) => `${id} ${svg.checkIntersection(byId(id), box(0, 0, 70, 30))}`)
          .join(", "),
        intersects_whole: ["group", "nested", "text", "span"].map((id) => svg.checkIntersection(byId(id), all)).join(" "),
        encloses: ["rect", "group", "circle", "silent", "text", "span", "nested", "in_nested", "in_clip"]
          .map((id) => `${id} ${svg.checkEnclosure(byId(id), all)}`)
          .join(", "),
        list: `${svg.getIntersectionList(all, null).constructor.name} ${svg.getIntersectionList(all, null) === svg.getIntersectionList(all, null)}`,
      };
    },
  );
  // A Range around a shape gives the bounds of all that it paints.
  changed(
    "bounds with markers",
    `<marker id=auto orient=auto markerUnits=userSpaceOnUse markerWidth=10 markerHeight=10><rect width=10 height=10 /></marker>
     <marker id=reversed orient=auto-start-reverse markerUnits=userSpaceOnUse markerWidth=10 markerHeight=10><rect width=10 height=5 /></marker>
     <marker id=angled orient=90 markerUnits=userSpaceOnUse markerWidth=10 markerHeight=10><rect width=10 height=5 /></marker>
     <marker id=scaled viewBox="0 0 5 5" refX=2.5 refY=2.5 markerWidth=4 markerHeight=4><rect width=5 height=5 /></marker>
     <marker id=wide viewBox="0 0 10 5" refX=0 refY=0 markerUnits=userSpaceOnUse markerWidth=20 markerHeight=20
       preserveAspectRatio="xMinYMax"><rect width=10 height=5 /></marker>
     <marker id=named refX=right refY=center markerUnits=userSpaceOnUse markerWidth=10 markerHeight=10><rect width=10 height=10 /></marker>
     <marker id=nothing></marker><marker id=no_size markerWidth=0 viewBox="0 0 5 5"><rect width=5 height=5 /></marker>
     <marker id=nested markerUnits=userSpaceOnUse><path d="M0 0h10" stroke=black stroke-width=2 stroke-linejoin=round
       marker-end="url(#nested)" marker-start="url(#auto)" /></marker>
     <marker id=turned_content markerUnits=userSpaceOnUse><g transform="rotate(45)"><rect width=10 height=10 /></g></marker>
     <g stroke=black stroke-width=2 stroke-linejoin=round fill=none>
       <line id=line x1=50 y1=50 x2=100 y2=50 marker-end="url(#auto)" />
       <line id=down x1=50 y1=50 x2=50 y2=100 marker-end="url(#auto)" />
       <line id=no_line x1=50 y1=50 x2=50 y2=50 marker-start="url(#auto)" marker-end="url(#scaled)" />
       <line id=start x1=50 y1=50 x2=100 y2=50 marker-start="url(#reversed)" />
       <line id=both x1=50 y1=50 x2=100 y2=50 style="marker: url(#reversed)" />
       <line id=at_angle x1=50 y1=50 x2=100 y2=50 marker-start="url(#angled)" />
       <line id=by_width x1=50 y1=50 x2=100 y2=50 marker-start="url(#scaled)" />
       <line id=in_wide x1=50 y1=50 x2=100 y2=50 marker-start="url(#wide)" />
       <line id=by_name x1=50 y1=50 x2=100 y2=50 marker-start="url(#named)" />
       <line id=with_nothing x1=50 y1=50 x2=100 y2=50 marker-start="url(#nothing)" marker-end="url(#no_size)" />
       <line id=in_marker x1=50 y1=50 x2=100 y2=50 marker-end="url(#nested)" />
       <line id=in_turned x1=50 y1=50 x2=100 y2=50 marker-start="url(#turned_content)" />
       <line id=unscaled x1=5 y1=5 x2=10 y2=5 transform="scale(10)" vector-effect=non-scaling-stroke marker-start="url(#scaled)" />
       <polyline id=mid points="50 50 100 50 100 100" marker-mid="url(#auto)" />
       <polygon id=polygon points="50 50 100 50 100 100" marker-start="url(#auto)" marker-end="url(#auto)" />
       <path id=closed d="M50 50h50v50h-50z" marker-start="url(#auto)" marker-end="url(#scaled)" />
       <path id=subpaths d="M50 50h50M50 100h50v20" marker-mid="url(#auto)" />
       <path id=curve d="M50 50C50 100 100 100 100 50" marker-start="url(#auto)" marker-end="url(#auto)" />
       <path id=flat_curve d="M50 50C50 50 100 50 100 100" marker-start="url(#auto)" marker-end="url(#auto)" />
       <path id=quad d="M50 50Q100 50 100 100T150 150" marker-mid="url(#auto)" marker-end="url(#auto)" />
       <path id=arc d="M50 100A50 50 0 0 1 150 100" marker-start="url(#auto)" marker-end="url(#auto)" />
       <path id=flat_arc d="M50 50A0 50 0 0 1 100 50" marker-end="url(#auto)" />
       <path id=dot d="M50 50" marker-start="url(#auto)" marker-end="url(#auto)" />
       <rect id=rect x=50 y=50 width=50 height=50 marker-start="url(#auto)" />
       <g id=group marker-end="url(#auto)"><line id=in_group x1=50 y1=50 x2=100 y2=50 /></g>
     </g>
     <line id=unstroked x1=50 y1=50 x2=100 y2=50 marker-end="url(#auto)" />`,
    (_, svg) =>
      Object.fromEntries(
        Array.from(svg.querySelectorAll("line, polyline, polygon, g > path[id], g > rect[id], g[id]"), (e) => {
          const range = document.createRange();
          range.selectNode(e);
          return [e.id, rect(range.getBoundingClientRect())];
        }),
      ),
  );
  return JSON.stringify(cases);
};
