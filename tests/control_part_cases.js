// The sizes of form controls that are no text fields, which tests/test_page_control_parts.py runs in the Page program
// and compares with what Chrome 157 gave for the same script on the same page, in tests/data/control_part_cases.json.
// No script reaches the parts in Chrome's own shadow trees, so the rules of the page give them sizes that show in the
// control's own. In the page's font each letter is 12 pixels wide and each line 20 pixels high. The value is the record
// as JSON, each case's value or error by name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  await document.fonts.load("20px even");
  const run = (name, f) => {
    work.textContent = "";
    try {
      cases[name] = String(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const build = (html) => (work.innerHTML = html);
  const controls = "input, meter, progress";
  const number = (value) => String(Math.round(value * 100) / 100);
  const size = (element) => {
    const rect = element.getBoundingClientRect();
    return `${number(rect.width)}x${number(rect.height)}`;
  };
  const place = (element) => {
    const rect = element.getBoundingClientRect();
    return `${number(rect.width)}x${number(rect.height)}@${number(rect.left)},${number(rect.top)}`;
  };
  const sizes = (markups) =>
    markups
      .map((markup) => {
        build(markup);
        return size(work.querySelector(controls));
      })
      .join(" ");
  const types = ["checkbox", "radio", "range", "color", "file", "button", "submit", "reset"];
  // Every control, with these declarations.
  const all = (style) =>
    sizes([
      ...types.map((type) => `<input type=${type} style="${style}">`),
      `<meter value=.5 style="${style}"></meter>`,
      `<progress value=.5 style="${style}"></progress>`,
    ]);
  const inside = (style) =>
    sizes([
      ...types.map((type) => `<div style="${style}"><input type=${type}></div>`),
      `<div style="${style}"><meter value=.5></meter></div>`,
      `<div style="${style}"><progress value=.5></progress></div>`,
    ]);
  const rules = (sheet, markups) => sizes(markups.map((markup) => `<style>${sheet}</style>${markup}`));

  run("all: as they are", () => all(""));
  for (const style of [
    "display: block", "display: flex", "display: inline-flex", "display: grid", "display: table", "display: flow-root",
    "display: list-item", "position: absolute", "float: left", "box-sizing: content-box", "box-sizing: border-box",
    "padding: 5px", "border: 3px solid", "padding: 5px; border: 3px solid; box-sizing: content-box", "width: 80px",
    "height: 50px", "width: 50%", "width: 80px; height: 50px; padding: 4px", "width: min-content", "width: max-content",
    "width: fit-content", "width: stretch", "min-width: 200px", "max-width: 20px", "min-height: 60px",
    "max-height: 8px",
    "aspect-ratio: 2; width: 80px", "field-sizing: content", "writing-mode: vertical-rl", "writing-mode: vertical-lr",
    "writing-mode: sideways-lr", "zoom: 2", "zoom: .5", "font-size: 40px", "line-height: 40px", "contain: size",
    "contain: inline-size", "contain: size; contain-intrinsic-size: 30px 40px", "appearance: none",
    "appearance: none; padding: 4px", "appearance: button", "appearance: textfield", "appearance: base-select",
    "display: contents", "display: none", "letter-spacing: 2px", "text-transform: uppercase; font-size: 10px",
  ]) {
    run(`all: ${style}`, () => all(style));
  }
  for (const style of [
    "display: flex", "display: flex; height: 100px", "display: flex; flex-direction: column", "display: grid",
    "display: inline-block", "width: min-content", "display: table", "columns: 2", "writing-mode: vertical-rl",
    "display: flex; width: 20px", "display: inline-grid; grid-template-columns: auto auto",
  ]) {
    run(`all, in a box: ${style}`, () => inside(style));
  }
  // The box is as wide as it can be, or as narrow.
  const everything = [...types.map((type) => `<input type=${type} `), "<meter value=.5 ", "<progress value=.5 "];
  for (const box of [
    "width: min-content", "width: max-content", "float: left", "display: grid; grid-template-columns: min-content",
  ]) {
    for (const style of [
      "width: 100%", "width: calc(50% + 20px)", "max-width: 100%", "width: 100%; field-sizing: content",
      "width: 50%; padding: 3px; box-sizing: content-box",
    ]) {
      run(`all, of a part of the box: ${style}, in ${box}`, () =>
        everything.map((start) => {
          build(`<div style="${box}">${start}style="${style}"></div>`);
          return `${number(work.firstChild.getBoundingClientRect().width)}(${size(work.querySelector(controls))})`;
        }).join(" "));
    }
  }

  // Beside a text, whose top shows where the control's baseline is.
  const baselines = (style) =>
    [
      ...types.map((type) => `<input type=${type} style="${style}">`), "<input type=button>",
      `<meter style="${style}"></meter>`, `<progress style="${style}"></progress>`,
    ]
      .map((control) => {
        build(`<div><span id=beside>a</span>${control}</div>`);
        const line = work.firstChild;
        return `${place(line.lastChild)} ${number(line.firstChild.getBoundingClientRect().top)} ${size(line)}`;
      })
      .join("; ");
  run("baselines", () => baselines(""));
  run("baselines: height", () => baselines("height: 60px"));
  run("baselines: margin", () => baselines("margin: 7px 0 9px"));
  run("baselines: no look", () => baselines("appearance: none"));
  run("baselines: flex", () => baselines("display: inline-flex; height: 50px"));

  run("button: labels", () =>
    sizes([
      "", "value", "value=a", "value='a b'", "value='a  b  '", "value='a&#10;bcd'",
      "value='abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz'", "value='a&#9;b'",
    ].flatMap((attributes) => ["button", "submit", "reset"].map((type) => `<input type=${type} ${attributes}>`))));
  run("button: white space", () =>
    sizes(["normal", "nowrap", "pre-wrap", "pre-line"].map(
      (value) => `<input type=button value="ab cd&#10;ef" style="width: 40px; white-space: ${value}">`)));
  run("button: a new label", () => {
    build("<input type=submit>");
    const input = work.firstChild;
    const seen = [size(input)];
    input.value = "abc";
    seen.push(size(input));
    input.setAttribute("value", "abcdef");
    seen.push(size(input));
    input.removeAttribute("value");
    seen.push(size(input));
    input.type = "reset";
    seen.push(size(input));
    input.type = "button";
    seen.push(size(input));
    return seen.join(" ");
  });
  run("button: scrolling", () => {
    build("<input type=button value=abcdefgh style='width: 50px'>");
    const input = work.firstChild;
    return [input.clientWidth, input.clientHeight, input.scrollWidth, input.scrollHeight, input.offsetWidth];
  });

  run("checkbox: states", () => {
    build("<input type=checkbox><input type=checkbox checked><input type=checkbox disabled><input type=radio checked>");
    work.firstChild.indeterminate = true;
    return Array.from(work.children, size).join(" ");
  });
  run("checkbox: other elements with its look", () => {
    build("<div style='appearance: checkbox; display: inline-block'></div>" +
      "<button style='appearance: radio; font: inherit'></button><span style='appearance: checkbox'></span>");
    return Array.from(work.children, size).join(" ");
  });
  run("checkbox: other types with its look", () =>
    sizes(["button", "range", "color", "file"].map((type) => `<input type=${type} style="appearance: checkbox">`)));

  // A thumb keeps the theme's size as long as the range or the thumb itself has the theme's look.
  const thumb = (style) =>
    rules(`#work ::-webkit-slider-thumb { ${style} }`,
      ["<input type=range>", "<input type=range style='appearance: none'>"]);
  run("range: thumbs", () =>
    ["appearance: none", "width: 30px; height: 40px", "appearance: none; width: 30px; height: 40px",
      "appearance: none; height: 50%", "margin: 10px", "border: 5px solid", "padding: 12px", "display: none",
      "display: inline", "position: absolute; height: 50px", "float: left; appearance: none; height: 30px",
      "appearance: none; height: 2em", "zoom: 2",
      "appearance: none; box-sizing: content-box; height: 10px; border: 1px solid",
      "appearance: textfield; height: 30px",
    ].map(thumb).join("; "));
  run("range: tracks", () =>
    ["height: 40px", "padding: 5px", "border: 5px solid; margin: 3px", "display: none", "align-self: stretch",
      "appearance: none; height: 4px", "min-height: 30px", "position: absolute", "display: flex",
    ].map((style) => rules(`#work ::-webkit-slider-runnable-track { ${style} }`, ["<input type=range>"])).join(" "));
  run("range: vertical", () =>
    rules("#work ::-webkit-slider-thumb { appearance: none; width: 30px; height: 40px }", [
      "<input type=range style='appearance: none; writing-mode: vertical-lr'>",
      "<input type=range style='appearance: none; writing-mode: vertical-rl; direction: rtl; height: 200px'>",
      "<input type=range style='writing-mode: vertical-lr'>",
    ]));
  run("range: with a datalist", () =>
    sizes(["<input type=range list=l><datalist id=l><option value=5></datalist>", "<input type=range list=none>"]));
  run("range: a datalist that comes", () => {
    build("<input type=range list=l>");
    const seen = [size(work.firstChild)];
    work.insertAdjacentHTML("beforeend", "<datalist id=l><option value=5></datalist>");
    seen.push(size(work.firstChild));
    work.lastChild.remove();
    seen.push(size(work.firstChild));
    return seen.join(" ");
  });
  run("range: another datalist, or none", () => {
    build("<p></p><input type=range list=l><div><datalist id=l><option value=5></datalist></div>");
    const [other, input, holder] = work.children;
    const list = holder.firstChild;
    return [
      () => {},
      () => (other.id = "l"),
      () => (other.id = "m"),
      () => (list.id = ""),
      () => list.setAttribute("id", "l"),
      () => input.setAttribute("list", "m"),
      () => input.setAttribute("list", "l"),
      () => other.append(list),
      () => (other.textContent = ""),
      () => holder.append(list),
      () => input.removeAttribute("list"),
    ].map((change) => {
      change();
      return size(input);
    }).join(" ");
  });
  run("range: scrolling", () => {
    build("<input type=range value=100 style='width: 50px'>");
    const input = work.firstChild;
    return [input.clientWidth, input.clientHeight, input.scrollWidth, input.scrollHeight];
  });

  run("color: the swatch", () =>
    ["::-webkit-color-swatch-wrapper { padding: 20px }", "::-webkit-color-swatch { border-width: 10px }",
      "::-webkit-color-swatch { min-width: 90px }", "::-webkit-color-swatch-wrapper { height: 50px }",
    ].flatMap((sheet) => ["", "width: auto; height: auto", "width: auto; height: auto; padding: 0; border: 0"].map(
      (style) => rules(`#work ${sheet}`, [`<input type=color style="${style}">`]))).join(" "));
  run("color: with a datalist", () =>
    sizes(["<input type=color list=l><datalist id=l><option value=#ffffff></datalist>",
      "<input type=color list=l style='width: auto; height: auto'><datalist id=l><option value=#ffffff></datalist>"]));

  const button = (input) => {
    const style = getComputedStyle(input, "::file-selector-button");
    return ["width", "height", "margin-inline-end", "padding-left", "display"].map((name) =>
      style.getPropertyValue(name)).join(" ");
  };
  run("file: attributes", () =>
    sizes(["", "multiple", "disabled", "required", "webkitdirectory", "size=5", "value=a", "accept='image/*'"].map(
      (attribute) => `<input type=file ${attribute}>`)));
  run("file: buttons", () =>
    ["", "width: 300px", "width: 500px; height: 50px", "display: none", "margin: 20px", "font-size: 60px",
      "appearance: none; border: 0; padding: 0", "float: right", "display: block", "position: absolute", "width: 50%",
      "box-sizing: content-box; width: 400px", "letter-spacing: 20px", "writing-mode: vertical-rl", "zoom: 4",
    ].map((style) => {
      build(`<style>#work ::file-selector-button { ${style} }</style><input type=file>`);
      return `${size(work.lastChild)} (${button(work.lastChild)})`;
    }).join("; "));
  run("file: a new number of files", () => {
    build("<input type=file>");
    const input = work.firstChild;
    const seen = [button(input)];
    input.multiple = true;
    seen.push(button(input));
    input.multiple = false;
    seen.push(button(input));
    return seen.join("; ");
  });
  // Whether the input is disabled, and whether its button looks as at first, which it does if neither is disabled.
  run("file: the button in a fieldset that is disabled", () => {
    build("<fieldset><legend></legend><input type=file></fieldset>");
    const [fieldset, legend, input] = ["fieldset", "legend", "input"].map((name) => work.querySelector(name));
    const style = getComputedStyle(input, "::file-selector-button");
    const first = style.color;
    return [
      () => {},
      () => (fieldset.disabled = true),
      () => (input.disabled = true),
      () => (input.disabled = false),
      () => (fieldset.disabled = false),
      () => (input.disabled = true),
      () => (input.disabled = false),
      () => (fieldset.disabled = true),
      () => legend.append(input),
      () => (fieldset.disabled = false),
      () => (fieldset.disabled = true),
      () => legend.before(document.createElement("legend")),
      () => legend.previousElementSibling.remove(),
      () => fieldset.append(input),
      () => fieldset.after(input),
    ].map((change) => {
      change();
      return `${input.matches(":disabled")} ${style.color === first}`;
    }).join("; ");
  });
  run("file: the button in the legend of a changed fieldset", () => {
    build("<fieldset disabled><legend></legend><input type=file></fieldset>");
    const [fieldset, legend, input] = ["fieldset", "legend", "input"].map((name) => work.querySelector(name));
    const style = getComputedStyle(input, "::file-selector-button");
    const disabled = style.color;
    return [
      () => legend.append(input),
      () => legend.append("a"),
      () => fieldset.append("b"),
      () => fieldset.append(input),
      () => legend.append(input),
      () => fieldset.append(document.createElement("p")),
      () => fieldset.append(input),
      () => legend.append(input),
      () => fieldset.lastChild.remove(),
      () => fieldset.append(input),
      () => legend.append(input),
      () => (fieldset.lastChild.textContent = "c"),
    ].map((change) => {
      change();
      return `${input.matches(":disabled")} ${style.color === disabled}`;
    }).join("; ");
  });
  run("file: scrolling", () => {
    build("<input type=file style='width: 50px'>");
    const input = work.firstChild;
    return [input.clientWidth, input.clientHeight, input.scrollWidth, input.scrollHeight];
  });

  const bars = (name, sheet, markups) => rules(`#work ::-webkit-${name} { ${sheet} }`, markups);
  const auto = "display: inline-block; width: auto; height: auto";
  run("meter: parts", () =>
    ["meter-inner-element", "meter-bar", "meter-optimum-value"].flatMap((name) =>
      ["width: 200px; height: 40px", "display: none", "position: static; height: 30px", "padding: 10px"].map((sheet) =>
        bars(name, sheet, [`<meter value=.5 style="${auto}"></meter>`,
          `<meter value=.5 style="${auto}; appearance: none"></meter>`]))).join(" "));
  run("progress: parts", () =>
    ["progress-inner-element", "progress-bar", "progress-value"].flatMap((name) =>
      ["width: 200px; height: 40px", "display: none", "height: 30px", "padding: 10px"].map((sheet) =>
        bars(name, sheet, [`<progress value=.5 style="${auto}"></progress>`,
          `<progress value=.5 style="${auto}; appearance: none"></progress>`,
          `<progress style="${auto}; appearance: none"></progress>`]))).join(" "));
  run("meter and progress: what they hold", () =>
    sizes([`<meter style="${auto}">abc</meter>`, `<progress style="${auto}">abc</progress>`,
      `<meter style="${auto}; appearance: none"><b>abc</b></meter>`,
      `<progress style="${auto}; appearance: none"><b>abc</b></progress>`]));
  // The bar's height goes by the value's.
  run("meter: which value", () => {
    const sheet = `#work ::-webkit-meter-bar { position: static; height: auto }
      #work ::-webkit-meter-optimum-value { height: 10px !important }
      #work ::-webkit-meter-suboptimum-value { height: 20px !important }
      #work ::-webkit-meter-even-less-good-value { height: 30px !important }`;
    const style = `style="${auto}; appearance: none"`;
    return rules(sheet, [
      "", "value=5", "max=100 low=30 high=70 optimum=90 value=20", "max=100 low=30 high=70 optimum=90 value=50",
      "max=100 low=30 high=70 optimum=90 value=80", "max=100 low=30 high=70 optimum=10 value=80",
      "max=100 low=30 high=70 optimum=10 value=50", "max=100 low=30 high=70 optimum=50 value=20",
      "min=5 max=1 value=3",
    ].map((attributes) => `<meter ${attributes} ${style}></meter>`));
  });
  run("progress: a new value", () => {
    // The value is as high as it is wide.
    build(`<style>#work ::-webkit-progress-inner-element { width: 100px; height: auto }
      #work ::-webkit-progress-bar { height: auto }
      #work ::-webkit-progress-value { height: auto !important; aspect-ratio: 1 }</style>
      <progress style="${auto}; appearance: none"></progress>`);
    const progress = work.querySelector("progress");
    const seen = [size(progress)];
    for (const change of [
      () => (progress.value = .25), () => (progress.max = .5), () => (progress.value = 5),
      () => progress.removeAttribute("value"), () => progress.setAttribute("value", "x"),
    ]) {
      change();
      seen.push(size(progress));
    }
    return seen.join(" ");
  });
  run("a control's look that changes", () => {
    build(`<style>#work .plain { appearance: none }</style><input type=checkbox><input type=range>
      <progress value=.5 style="${auto}"></progress><meter value=.5></meter>`);
    const all = () => Array.from(work.querySelectorAll(controls), size).join(" ");
    const seen = [all()];
    for (const name of ["plain", "", "plain"]) {
      for (const control of work.querySelectorAll(controls)) control.className = name;
      seen.push(all());
    }
    return seen.join("; ");
  });
  run("image: where a click was", () => {
    const shape = "width: 40px; height: 30px; padding: 5px 7px; border: 3px solid";
    build("<form method=dialog><input type=image name=a><input type=image><label>b<input type=image></label></form>");
    const form = work.firstChild;
    const seen = [];
    form.addEventListener("submit", (event) => {
      event.preventDefault();
      seen.push(Array.from(new FormData(form, event.submitter), (entry) => entry.join("=")).join("&"));
    });
    const click = (element, x, y) => {
      const rect = element.getBoundingClientRect();
      const [clientX, clientY] = [rect.left + x, rect.top + y];
      element.dispatchEvent(new MouseEvent("click", { clientX, clientY, bubbles: true, cancelable: true }));
    };
    const [named, unnamed, labelled] = form.querySelectorAll("input");
    for (const input of [named, unnamed, labelled]) {
      input.style.cssText = shape;
    }
    click(named, 20, 10);
    click(named, 0, 0);
    click(named, 200, -50);
    click(named, 20.4, 10.6);
    click(unnamed, 12, 14);
    unnamed.style.zoom = 2;
    click(unnamed, 60, 40);
    unnamed.style.zoom = "";
    unnamed.style.transform = "translate(9px, 4px) scale(2)";
    click(unnamed, 60, 40);
    unnamed.style.display = "none";
    click(unnamed, 5, 6);
    click(labelled, 15, 16);
    click(labelled.parentNode, 15, 16);
    named.click();
    named.dispatchEvent(new Event("click", { bubbles: true }));
    seen.push(Array.from(new FormData(form, named), (entry) => entry.join("=")).join("&"));
    return seen.join(" | ");
  });
  run("image: where a click was, for a dialog", () => {
    build("<dialog open><form method=dialog><input type=image style='width: 40px; height: 30px'></form></dialog>");
    const dialog = work.firstChild;
    const input = dialog.querySelector("input");
    const rect = input.getBoundingClientRect();
    const [clientX, clientY] = [rect.left + 11, rect.top + 13];
    input.dispatchEvent(new MouseEvent("click", { clientX, clientY, bubbles: true, cancelable: true }));
    const first = `${dialog.open} ${dialog.returnValue}`;
    dialog.show();
    input.click();
    return `${first} ${dialog.open} ${dialog.returnValue}`;
  });
  run("types that change", () => {
    build("<input type=text>");
    return ["checkbox", "file", "range", "color", "submit", "radio", "button", "hidden", "reset"]
      .map((type) => {
        work.firstChild.type = type;
        return size(work.firstChild);
      })
      .join(" ");
  });
  run("pseudo-elements of parts", () =>
    [["range", "::-webkit-slider-thumb"], ["range", "::-webkit-slider-runnable-track"], ["range", "::slider-thumb"],
      ["color", "::-webkit-color-swatch"], ["file", "::-webkit-file-upload-button"],
      ["button", "::file-selector-button"],
    ].map(([type, pseudo]) => {
      build(`<input type=${type}>`);
      const style = getComputedStyle(work.firstChild, pseudo);
      return `${style.length > 0} ${style.width} ${style.display}`;
    }).join("; "));
  run("what a point hits", () => {
    const inputs = types.map((type) => `<input type=${type} style="display: block">`);
    build(`${inputs.join("")}<meter></meter><progress></progress>`);
    return Array.from(work.children, (control) => {
      const rect = control.getBoundingClientRect();
      const hit = document.elementFromPoint(rect.left + rect.width / 2, rect.top + rect.height / 2);
      return hit === control;
    });
  });
  run("audio and video: the caret at a point", () =>
    ["<audio controls></audio>", "<video controls></video>", "<video></video>", "<audio controls>x</audio>"]
      .map((markup) => {
        build(`<div style="width: 400px">ab${markup}cd</div>`);
        const rect = work.querySelector("audio, video").getBoundingClientRect();
        return [0.25, 0.75].map((part) => {
          const [x, y] = [rect.left + part * rect.width, rect.top + rect.height / 2];
          const position = document.caretPositionFromPoint(x, y);
          const range = document.caretRangeFromPoint(x, y);
          return [position.offsetNode.nodeName, position.offset, range.startContainer.nodeName, range.startOffset];
        }).join(", ");
      }).join("; "));
  run("the text of a button in the page's", () => {
    build("a<input type=button value=bcd>e<input type=file>f");
    const position = document.caretPositionFromPoint(30, 10);
    return [work.innerText, work.textContent, work.childNodes.length, position && position.offsetNode.nodeName];
  });

  work.textContent = "";
  return JSON.stringify(cases);
})()
