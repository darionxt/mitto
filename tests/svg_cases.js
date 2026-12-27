// The boxes and the geometry of SVG elements, which tests/test_page_svg.py runs in the Page program and compares with
// what Chrome 157 gave for the same script, in tests/data/svg_cases.json. Its value is the record as JSON: what each
// case gave, by name. The icons come first, an <svg> among the boxes of a page. No case has text or goes by a font but
// by its size, and the icon in a button is measured alone, as a button's own size is the platform's.

(() => {
  const cases = {};
  // To 1/1000, as the platforms' curves may end in another last bit.
  const near = (v) => Math.round(v * 1000) / 1000 || 0;
  const rect = (r) => `${near(r.x)},${near(r.y)} ${near(r.width)}x${near(r.height)}`;
  const size = (e) => `${near(e.getBoundingClientRect().width)}x${near(e.getBoundingClientRect().height)}`;
  const matrix = (m) => (m === null ? "null" : [m.a, m.b, m.c, m.d, m.e, m.f].map(near).join(" "));
  const point = (p) => `${near(p.x)},${near(p.y)}`;
  // A case of markup, whose root is 500 pixels wide and starts at 8,8: what `run` gives, which may change the markup.
  const changed = (name, html, run) => {
    const root = document.createElement("div");
    root.style.cssText = "width: 500px; display: flow-root";
    document.body.append(root);
    try {
      root.innerHTML = html;
      cases[name] = run((id) => root.querySelector(`#${id}`));
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // One that gives what `read` does of each element with an ID.
  const markup = (name, html, read) =>
    changed(name, `<div id=all>${html}</div>`, (byId) =>
      Object.fromEntries([...byId("all").querySelectorAll("[id]")].map((e) => [e.id, read(e)])),
    );

  const square = `viewBox="0 0 24 24"`;
  const wide = `viewBox="0 0 24 12"`;
  markup(
    "sizes of icons",
    `<style>.b svg { display: block }</style><div class=b>
     <svg id=attributes width=24 height=24 ${square}></svg>
     <svg id=css style="width: 32px; height: 16px" ${square}></svg>
     <svg id=css_width style="width: 48px" ${wide}></svg>
     <svg id=css_height style="height: 30px" ${wide}></svg>
     <svg id=css_over_attribute width=24 height=24 style="width: 10px" ${square}></svg>
     <svg id=css_auto_height width=24 height=12 style="width: 48px; height: auto"></svg>
     <svg id=view_box ${wide}></svg>
     <svg id=nothing></svg>
     <svg id=empty_view_box viewBox="0 0 0 0"></svg>
     <svg id=attribute_width width=40 ${wide}></svg>
     <svg id=attribute_height height=40 ${wide}></svg>
     <svg id=attribute_width_alone width=40></svg>
     <svg id=zero width=0 height=24 ${square}></svg>
     <svg id=percent width="50%" height=10 ${square}></svg>
     <svg id=percent_of_auto width="100%" height="100%" ${wide}></svg>
     <svg id=em style="font-size: 20px; width: 1em; height: 1em" ${square}></svg>
     <svg id=em_attributes style="font-size: 20px" width="1em" height="1em" ${square}></svg>
     <svg id=em_natural style="font-size: 20px; height: auto" width="2em" height="1em"></svg>
     <svg id=boxed style="width: 20px; height: 20px; border: 2px solid; padding: 3px" ${square}></svg>
     <svg id=border_box style="width: 20px; height: 20px; border: 2px solid; padding: 3px; box-sizing: border-box"></svg>
     <svg id=ratio style="width: 40px; aspect-ratio: 1 / 1"></svg>
     <svg id=zoomed style="zoom: 2" width=24 height=24 ${square}></svg>
     <div style="width: 100px"><svg id=max_width width=200 height=100 style="max-width: 100%; height: auto"></svg></div>
     </div>`,
    size,
  );
  markup(
    "icons in a line",
    `<div style="font-size: 0; line-height: 0">
       <svg id=attributes width=24 height=24 ${square}></svg><svg id=view_box ${wide}></svg><svg id=nothing></svg>
       <svg id=css_height style="height: 30px" ${wide}></svg>
     </div>`,
    size,
  );
  markup(
    "icons in flex and grid containers",
    `<div style="display: flex; width: 200px; height: 60px">
       <svg id=fixed width=24 height=24 ${square}></svg>
       <svg id=stretched width=24 ${square}></svg>
       <svg id=started width=24 style="align-self: flex-start" ${square}></svg>
     </div>
     <div style="display: flex; width: 100px">
       <div style="flex: none; width: 90px"></div><svg id=kept width=24 height=24 ${square}></svg>
     </div>
     <div style="display: flex; width: 100px">
       <div style="flex: none; width: 90px"></div>
       <svg id=shrunk width=24 height=24 style="min-width: 0" ${square}></svg>
     </div>
     <div style="display: inline-flex"><svg id=in_inline_flex width=24 height=24 ${square}></svg></div>
     <div style="display: grid; grid-template-columns: 50px 50px; width: 100px">
       <svg id=cell ${wide}></svg><svg id=cell_attributes width=24 height=24 ${square}></svg>
     </div>`,
    size,
  );
  markup(
    "icons in a button and out of the flow",
    `<button><svg id=in_button width=16 height=16 ${square}><path id=glyph d="M0 0h24v12H0z"/></svg></button>
     <div style="position: relative; width: 100px; height: 80px">
       <svg id=absolute style="position: absolute" width=24 height=24 ${square}></svg>
       <svg id=inset style="position: absolute; inset: 0; width: 100%; height: 100%" ${square}></svg>
       <svg id=floated style="float: left" width=24 height=24 ${square}></svg>
     </div>`,
    size,
  );
  markup(
    "sprites",
    `<svg id=sheet style="display: none">
       <symbol id=symbol viewBox="0 0 24 24"><path id=in_symbol d="M0 0h24v12H0z"/></symbol>
       <path id=in_sheet d="M0 0h10v5H0z"/>
     </svg>
     <svg id=shown style="display: block" width=24 height=24 ${square}><use id=use href="#symbol"/></svg>`,
    size,
  );
  markup(
    "bounding boxes of shapes",
    `<svg style="display: block" id=svg width=100 height=100>
       <rect id=rect x=2 y=3 width=10 height=5 />
       <rect id=rounded x=2 y=3 width=10 height=5 rx=2 />
       <rect id=stroked x=2 y=3 width=10 height=5 stroke=black stroke-width=4 />
       <rect id=moved x=2 y=3 width=10 height=5 transform="translate(10 20)" />
       <rect id=flat x=2 y=3 width=0 height=5 />
       <circle id=circle cx=5 cy=6 r=3 />
       <ellipse id=ellipse cx=5 cy=6 rx=3 ry=2 />
       <line id=line x1=1 y1=5 x2=9 y2=5 />
       <polyline id=polyline points="1,1 5,9 7,3" />
       <polygon id=polygon points="1,1 5,9 7,3" />
       <path id=path d="M2 3L12 8" />
       <path id=curve d="M0 0C0 10 10 10 10 0" />
       <path id=arc d="M10 0A10 10 0 0 1 0 10" />
       <path id=no_path />
       <path id=none style="display: none" d="M2 3L12 8" />
       <path id=hidden style="visibility: hidden" d="M2 3L12 8" />
     </svg>`,
    (e) => rect(e.getBBox()),
  );
  markup(
    "bounding boxes of containers",
    `<svg style="display: block" id=svg width=100 height=100>
       <g id=empty></g>
       <g id=group><rect x=10 y=10 width=5 height=5 /><rect x=20 y=30 width=5 height=5 /></g>
       <g id=turned><rect x=10 y=10 width=5 height=2 transform="rotate(90)" /></g>
       <g id=scaled><g transform="translate(10 20) scale(2)"><rect x=1 y=1 width=3 height=4 /></g></g>
       <g id=with_none><rect x=1 y=1 width=2 height=2 /><rect style="display: none" x=50 y=50 width=9 height=9 /></g>
       <g id=with_defs><defs><rect x=50 y=50 width=9 height=9 /></defs><rect x=1 y=1 width=2 height=2 /></g>
       <g id=with_nested><svg id=nested x=5 y=6 width=20 height=20 viewBox="0 0 10 10"><rect width=5 height=5 /></svg></g>
     </svg>`,
    (e) => rect(e.getBBox()),
  );
  const drawing = `<rect id=rect x=1 y=2 width=3 height=4 />
    <g id=group transform="translate(2 3) scale(2)"><rect id=inner x=1 y=1 width=2 height=2 stroke=black /></g>
    <svg id=nested x=2 y=4 width=6 height=6 viewBox="0 0 3 3"><rect id=in_nested width=3 height=1 /></svg>`;
  for (const [name, attributes] of [
    ["an icon", `width=24 height=24 viewBox="0 0 12 12"`],
    ["a wide icon", `width=48 height=24 viewBox="0 0 12 12"`],
    ["a wide icon without its ratio", `width=48 height=24 viewBox="0 0 12 12" preserveAspectRatio=none`],
    ["an icon that slices", `width=48 height=24 viewBox="0 0 12 12" preserveAspectRatio="xMaxYMax slice"`],
    ["an icon with an origin", `width=24 height=24 viewBox="-6 6 12 12"`],
    ["an icon without a viewBox", `width=24 height=24`],
    ["an icon with borders", `width=24 height=24 viewBox="0 0 12 12" style="border: 1px solid; padding: 2px"`],
    ["a zoomed icon", `width=24 height=24 viewBox="0 0 12 12" style="zoom: 2"`],
    ["a turned icon", `width=24 height=24 viewBox="0 0 12 12" style="transform: rotate(90deg)"`],
  ]) {
    const html = `<div style="font-size: 0; line-height: 0; display: flex"><svg id=svg ${attributes}>${drawing}</svg></div>`;
    markup(`matrices of ${name}`, html, (e) => matrix(e.getCTM()));
    markup(`screen matrices of ${name}`, html, (e) => matrix(e.getScreenCTM()));
    markup(`rects of ${name}`, html, (e) => rect(e.getBoundingClientRect()));
  }
  markup(
    "lengths of shapes",
    `<svg width=100 height=100>
       <rect id=rect x=2 y=3 width=10 height=5 /><line id=line x1=1 y1=2 x2=4 y2=6 />
       <polyline id=polyline points="0,0 3,4 3,10" /><polygon id=polygon points="0,0 3,4 3,0" />
       <circle id=circle cx=5 cy=6 r=3 /><path id=path d="M0 0H10V10" pathLength=5 />
       <path id=gap d="M0 0H10M20 0H30" />
     </svg>`,
    (e) => [near(e.getTotalLength()), ...[-1, 0, 4, 12, 100].map((l) => point(e.getPointAtLength(l)))].join(" | "),
  );

  // What Chrome keeps as it was after a change.
  const box = (e) => `${e.getClientRects().length} ${rect(e.getBBox())}`;
  const two = `<rect id=a width=10 height=10 /><rect id=b width=20 height=20 />`;
  for (const [name, html, change] of [
    ["the first child no longer matches", two, (byId) => byId("a").setAttribute("requiredExtensions", "x")],
    ["the first child matches", two.replace("id=a", "id=a requiredExtensions=x"), (byId) => byId("a").removeAttribute("requiredExtensions")],
    ["the first child goes", two, (byId) => byId("a").remove()],
    ["a child comes before the first", two, (byId) => byId("a").before(byId("b"))],
  ]) {
    changed(`a switch as ${name}`, `<svg width=100 height=100><switch id=switch>${html}</switch></svg>`, (byId) => {
      const read = () => ["switch", "a", "b"].map((id) => (byId(id) ? box(byId(id)) : "gone")).join(" | ");
      const before = read();
      change(byId);
      return { before, after: read() };
    });
  }
  for (const parent of ["g", "switch"]) {
    changed(
      `an outermost svg in a ${parent}`,
      `<svg width=100 height=100><${parent} id=parent></${parent}></svg><div id=div style="display: contents"><svg id=svg width=30 height=20></svg></div>`,
      (byId) => {
        const before = size(byId("svg"));
        byId("parent").append(byId("div"));
        return { before, after: `${byId("svg").getClientRects().length} ${size(byId("svg"))}`, parent: box(byId("parent")) };
      },
    );
  }
  for (const resource of ["mask", "pattern"]) {
    changed(
      `a ${resource} whose tests change`,
      `<svg width=100 height=100><${resource} id=on>${two}</${resource}><${resource} id=off requiredExtensions=x><rect id=c width=30 height=30 /></${resource}></svg>`,
      (byId) => {
        const read = () => ["a", "c"].map((id) => rect(byId(id).getBBox())).join(" | ");
        const before = read();
        byId("on").setAttribute("requiredExtensions", "x");
        byId("off").removeAttribute("requiredExtensions");
        return { before, after: read() };
      },
    );
  }
  changed(
    "lines as the viewport and the font size change",
    `<svg id=svg width=100 height=100><g id=g style="font-size: 10px">
       <line id=half x2="50%" /><line id=mixed x2="calc(10px + 50%)" /><line id=em x2="2em" />
       <line id=own x2="2em" style="font-size: 10px" /><rect id=rect width="2em" height=1 />
     </g></svg>`,
    (byId) => {
      const read = () =>
        Object.fromEntries(
          ["half", "mixed", "em", "own", "rect"].map((id) => {
            const e = byId(id);
            const length = (e.x2 ?? e.width).baseVal.value;
            return [id, [length, e.getBBox().width, e.getTotalLength(), (e.x2 ?? e.width).baseVal.value].map(near).join(" ")];
          }),
        );
      const values = {};
      const add = (step) => Object.entries(read()).forEach(([id, v]) => (values[`${id}, ${step}`] = v));
      add("first");
      byId("svg").setAttribute("width", "200");
      // Before anything lays the page out again.
      values["mixed, at once"] = `${near(byId("mixed").x2.baseVal.value)}`;
      add("wider");
      byId("g").style.fontSize = "20px";
      byId("own").style.fontSize = "20px";
      add("larger font");
      return values;
    },
  );
  const moved = (id, style) => `<rect id=${id} x=1 y=2 width=10 height=10 style="${style}" />`;
  markup(
    "shapes on motion paths",
    `<svg width=100 height=100>
       ${moved("circle", "offset-path: circle(25%); offset-distance: 25%")}
       ${moved("placed_circle", "offset-path: circle(10px at 30px 40px); offset-distance: 25%")}
       ${moved("inset", "offset-path: inset(10%); offset-distance: 25%")}
       ${moved("view_box", "offset-path: view-box; offset-distance: 25%")}
       ${moved("path", "offset-path: path('M10 20H40'); offset-distance: 50%")}
       ${moved("anchor", "offset-path: path('M10 20H40'); offset-distance: 50%; offset-anchor: 50% 50%; transform-box: fill-box")}
     </svg>`,
    (e) => `${matrix(e.getCTM())} | ${rect(e.getBoundingClientRect())}`,
  );
  // Halfway between two functions that do not match, one of which goes by the reference box: as the animation has it, after
  // a change of that box, and as the style that the animation leaves.
  changed(
    "transforms halfway between functions",
    `<svg id=svg width=200 height=100 style="display: block">
       <rect id=view_box x=10 y=10 width=40 height=20 />
       <rect id=fill_box x=10 y=10 width=40 height=20 style="transform-box: fill-box" />
       <g id=group><rect width=10 height=10 /></g>
     </svg>`,
    (byId) => {
      const result = {};
      const elements = ["view_box", "fill_box", "group"].map(byId);
      const read = (when) => {
        for (const e of elements) {
          result[`${e.id} ${when}`] = `${matrix(e.getCTM())} | ${rect(e.getBoundingClientRect())} | ${getComputedStyle(e).transform}`;
        }
      };
      const animations = elements.map((e) => {
        const animation = e.animate({ transform: ["translate(50%)", "rotate(90deg)"] }, { duration: 1000 });
        animation.pause();
        animation.currentTime = 500;
        return animation;
      });
      read("animated");
      byId("svg").setAttribute("width", 100);
      byId("fill_box").setAttribute("width", 20);
      read("in another box");
      for (const animation of animations) {
        animation.commitStyles();
        animation.cancel();
      }
      for (const e of elements) result[`${e.id} committed`] = e.style.transform;
      read("after it");
      return result;
    },
  );
  // Lengths that go by the viewport and by the element's font, also of elements that draw no shape.
  markup(
    "lengths of elements in an icon",
    `<svg id=svg width=200 height=100 style="font-size: 10px">
       <image id=image x="10%" y="10%" width="calc(10% + 5px)" height="2em" style="font-size: 20px" />
       <use id=use x="10%" y="10%" width="50%" height="50%" />
       <foreignObject id=foreign x="10%" y="10%" width="50%" height="50%">
         <svg width=40 height=20><rect id=in_foreign x="50%" y="50%" /></svg>
       </foreignObject>
       <text id=text x="10% 2em" y="10%" style="font-size: 20px"><tspan id=tspan x="50%" y="1em" style="font-size: 30px"></tspan></text>
       <svg width=40 height=40 viewBox="0 0 20 10"><image id=in_nested x="10%" y="10%" width="50%" height="50%" /></svg>
       <g style="display: contents"><text id=in_contents x="10%" y="1em"></text></g>
       <text id=none x="10%" y="1em" style="display: none; font-size: 20px"></text>
       <clipPath><text id=in_clip x="10%" y="1em"></text></clipPath>
     </svg>`,
    (e) => {
      const values = ({ baseVal }) => ("numberOfItems" in baseVal ? [...baseVal].map((l) => near(l.value)).join("+") : near(baseVal.value));
      return ["x", "y", "width", "height"].filter((name) => name in e).map((name) => values(e[name])).join(" ");
    },
  );
  // Where a mouse event is over each element: in the padding box of the outermost svg, and in the layer.
  const place = (e) => {
    let value;
    const read = (event) => (value = `${near(event.offsetX)},${near(event.offsetY)} | ${near(event.layerX)},${near(event.layerY)}`);
    e.addEventListener("mousedown", read);
    e.dispatchEvent(new MouseEvent("mousedown", { clientX: 40, clientY: 50 }));
    return value;
  };
  markup(
    "places over an icon",
    `<svg id=svg width=48 height=48 ${square} style="display: block; margin: 5px; border: 2px solid; padding: 3px">
       <title id=title></title><rect id=rect x=1 y=2 width=3 height=4 />
       <g id=group transform="translate(5 6) scale(2)"><rect id=inner width=2 height=2 /></g>
       <svg id=nested x=2 y=3 width=10 height=10 viewBox="0 0 5 5"><rect id=in_nested width=5 height=5 /></svg>
       <defs id=defs><rect id=in_defs width=5 height=5 /></defs>
       <linearGradient id=gradient><stop id=stop /></linearGradient>
       <switch id=switch><rect id=chosen width=5 height=5 /><rect id=passed width=5 height=5 /></switch>
       <rect id=none width=5 height=5 style="display: none" /><rect id=unmatched width=5 height=5 requiredExtensions=x />
       <text id=text><tspan id=tspan></tspan></text><image id=image width=5 height=5 /><use id=use />
       <foreignObject id=foreign width=5 height=5></foreignObject>
     </svg>`,
    place,
  );
  markup(
    "places over what a foreignObject holds",
    `<svg id=svg width=48 height=48 style="display: block">
       <foreignObject id=foreign x=10 y=20 width=30 height=20>
         <div id=inner style="height: 5px; margin: 3px"><b id=none style="display: none"></b></div>
         <svg id=held width=9 height=9 style="display: block"><rect id=in_held width=5 height=5 /><title id=title></title></svg>
       </foreignObject>
     </svg>`,
    place,
  );
  markup(
    "places over a scaled icon",
    `<svg id=svg width=24 height=24 style="display: block; transform: scale(2); transform-origin: 0 0">
       <g id=group transform="rotate(90)"><rect id=inner width=5 height=5 /></g><text id=text></text>
     </svg>`,
    place,
  );
  markup(
    "places over a zoomed icon",
    `<svg id=svg width=24 height=24 style="display: block; zoom: 2; border: 1px solid"><rect id=rect width=5 height=5 /><text id=text></text></svg>`,
    place,
  );
  markup(
    "places in unboxed groups",
    `<svg id=svg width=48 height=48 ${square} style="display: block; margin: 5px; border: 2px solid; padding: 3px">
       <g id=group style="display: contents"><g id=inner_group style="display: contents">
         <rect id=rect width=2 height=2 /><text id=text></text><image id=image width=5 height=5 />
       </g></g>
       <svg id=nested style="display: contents"><text id=in_nested></text></svg>
       <text><tspan id=span style="display: contents"><tspan id=in_span></tspan></tspan></text>
       <text id=unboxed style="display: contents"><tspan id=in_unboxed></tspan></text>
     </svg>`,
    place,
  );
  // In a frame alone, as an element has the focus in the frame of its document.
  markup(
    "focus in an icon",
    `<svg id=svg width=48 height=48 ${square}>
       <rect id=plain width=5 height=5 /><rect id=tabindex width=5 height=5 tabindex=0 />
       <rect id=negative width=5 height=5 tabindex=-1 /><rect id=listener width=5 height=5 onfocus="0" />
       <rect id=invisible width=5 height=5 tabindex=0 visibility=hidden />
       <rect id=none width=5 height=5 tabindex=0 style="display: none" />
       <g id=group tabindex=0><circle id=circle r=2 tabindex=0 /></g>
       <g id=no_group tabindex=0 style="display: none"><circle id=in_no_group r=2 tabindex=0 /></g>
       <svg id=nested tabindex=0 width=5 height=5></svg>
       <a id=link href="#x"><rect width=5 height=5 /></a><a id=no_link><rect width=5 height=5 /></a>
       <a id=old_link xlink:href="#x"></a>
       <defs id=defs tabindex=0><rect id=in_defs width=5 height=5 tabindex=0 /><a id=link_in_defs href="#x"></a></defs>
       <symbol id=symbol tabindex=0></symbol><clipPath id=clip tabindex=0></clipPath><mask id=mask tabindex=0></mask>
       <linearGradient id=gradient tabindex=0><stop id=stop tabindex=0 /></linearGradient>
       <switch id=switch tabindex=0><rect id=chosen tabindex=0 /><rect id=passed tabindex=0 /></switch>
       <text id=text tabindex=0><tspan id=tspan tabindex=0></tspan></text><image id=image tabindex=0 />
       <use id=use tabindex=0 /><foreignObject id=foreign tabindex=0></foreignObject>
     </svg>`,
    (e) => {
      e.focus();
      const has_focus = document.activeElement === e;
      e.blur();
      return has_focus;
    },
  );
  // An undisplayed group is there for the resources in it.
  markup(
    "transforms of undisplayed elements",
    `<svg id=svg width=200 height=100 style="display: block">
       <g id=group transform="translate(5 6)" style="display: none">
         <rect id=in_group transform="scale(2)" width=5 height=5 />
         <g id=inner style="display: none; transform: translate(3px, 4px)" />
       </g>
       <g id=percent style="display: none; transform: translate(50%, 10px)" />
       <g id=own_box style="display: none; transform: translate(50%, 10px); transform-box: fill-box"><rect width=9 height=9 /></g>
       <rect id=rect transform="scale(2)" style="display: none" width=5 height=5 />
       <defs id=defs transform="scale(2)"><g id=in_defs transform="translate(1 2)" style="display: none" /></defs>
     </svg>
     <svg style="display: none"><g id=in_none transform="scale(2)" /></svg>
     <div id=box style="display: none; transform: scale(2)"></div>`,
    (e) => getComputedStyle(e).transform,
  );
  markup(
    "colors of animations",
    `<svg id=svg fill=lime><g id=group fill=red /><animate id=animate fill=red /><animateMotion id=motion fill=red />
       <animateTransform id=transform fill=red /><set id=set fill=red stroke=red /></svg>`,
    (e) => `${getComputedStyle(e).fill} ${getComputedStyle(e).stroke}`,
  );
  changed("numbers beyond a float", `<svg id=svg />`, (byId) =>
    [3.402824e38, -3.402824e38, 3.4028235e38, 3.4028234663852886e38, -3.4028234663852886e38, 1e-50].map((value) => {
      const number = byId("svg").createSVGNumber();
      try {
        number.value = value;
      } catch (e) {
        return `${e.name}: ${e.message}`;
      }
      return number.value;
    }),
  );
  return JSON.stringify(cases);
})();
