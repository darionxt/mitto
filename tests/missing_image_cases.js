// How often a document asks for images that its styles name and the server does not have, which
// tests/test_page_missing_images.py runs in the Page program and compares with what Chrome 157 gave for the same script
// on the same page, in tests/data/missing_image_cases.json. A url() of a declaration asks once, whatever comes, but one
// out of var() or if() is another one in each style that is made, which asks again after a failure. So the counts tell
// which changes have a style made. The value is the record as JSON, each case's value or error by name: how often each
// kind is asked for before and after the change.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  const frames = async (count) => {
    for (let i = 0; i < count; i++) {
      await new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
    }
  };
  // What a change asks for comes in its next frame, and its entry once the server has answered.
  const rest = async () => {
    await frames(3);
    await new Promise((resolve) => setTimeout(resolve, 80));
    await frames(2);
  };
  const shown = async (html) => {
    const element = document.createElement("iframe");
    element.style.cssText = "width: 200px; height: 100px; border: 0";
    element.srcdoc = "<!DOCTYPE html>" + html;
    const loaded = new Promise((resolve) => (element.onload = resolve));
    work.append(element);
    await loaded;
    return element;
  };
  const add = (to, rules) => {
    const style = to.createElement("style");
    style.textContent = rules;
    to.head.append(style);
  };
  const kinds = {
    plain: (url) => `background-image: ${url}`,
    var: () => "background-image: var(--image)",
    if: (url) => `background-image: if(media(min-width: 1px): ${url})`,
    before: () => "",
    attribute: () => "",
  };
  const names = Object.keys(kinds);
  let number = 0;
  // How often the server was asked for the image of each kind until `act`, and how often after it.
  const run = async (name, act) => {
    const file = (kind) => `missing-${number}-${kind}.png`;
    number++;
    try {
      const other = await shown("<p>a</p>");
      const rules = names.map((kind) => {
        const url = `url(/${file(kind)})`;
        return `#${kind} { --image: ${url}; ${kinds[kind](url)} }`;
      });
      const element = await shown(`<style>${rules.join(" ")} #before::before { content: var(--image) }</style>
        <div id=around>${names.map((kind) => (kind === "attribute"
          ? `<table id=${kind} background="/${file(kind)}"><td>a</table>` : `<p id=${kind}>a</p>`)).join("")}</div>
        <p id=last>a</p>`);
      await rest();
      const w = element.contentWindow;
      const asked = names.map(() => 0);
      const count = () =>
        names.map((kind, i) => {
          const entries = w.performance.getEntriesByType("resource").filter((e) => e.name.endsWith(`/${file(kind)}`));
          const before = asked[i];
          asked[i] = entries.length;
          return entries.length - before;
        }).join(" ");
      const first = count();
      const $ = (id) => w.document.getElementById(id);
      await act({ document: w.document, window: w, element, other, $, each: (f) => names.forEach((id) => f($(id))) });
      await rest();
      cases[name] = `${first}, then ${count()}`;
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
    work.textContent = "";
  };

  await run("nothing", () => {});
  // In other documents.
  await run("a sheet of another frame", ({ other }) => add(other.contentDocument, "p { color: red }"));
  await run("a sheet of the page around", () => add(document, "p { color: red }"));
  await run("a new document in another frame", ({ other }) => {
    other.srcdoc = "<!DOCTYPE html><style>p { color: red }</style><p>a</p>";
  });
  // Sheets.
  await run("a sheet for nothing", ({ document }) => add(document, ".none { color: red }"));
  await run("a sheet for another element", ({ document }) => add(document, "#last { color: red }"));
  await run("a sheet for the elements", ({ document }) => add(document, "#around p { color: red }"));
  await run("a sheet for every element", ({ document }) => add(document, "* { color: red }"));
  await run("a rule for another element", ({ document }) =>
    document.styleSheets[0].insertRule("#last { color: red }"));
  await run("a sheet for another element turned off", ({ document }) => {
    add(document, "#last { color: red }");
    document.styleSheets[1].disabled = true;
  });
  await run("a sheet for the elements that changes nothing", ({ document }) =>
    add(document, "#around p { float: none }"));
  await run("an empty rule for the elements", ({ document }) => add(document, "#around p {}"));
  await run("a sheet for such elements elsewhere", ({ document }) => add(document, "#last p { color: red }"));
  await run("a sheet for the elements' children", ({ document }) => add(document, "#around p b { color: red }"));
  await run("the same rules anew", ({ document }) => {
    const sheet = document.styleSheets[0];
    const rules = Array.from(sheet.cssRules, (rule) => rule.cssText);
    rules.forEach(() => sheet.deleteRule(0));
    rules.forEach((rule, i) => sheet.insertRule(rule, i));
  });
  await run("another sheet of the same text", ({ document }) =>
    add(document, document.querySelector("style").textContent));
  await run("a declaration more in the rules that changes nothing", ({ document }) => {
    for (const rule of document.styleSheets[0].cssRules) rule.style.float = "none";
  });
  await run("a font face", ({ document }) => add(document, "@font-face { font-family: none; src: url(/none.ttf) }"));
  // Elements.
  await run("another element's color", ({ $ }) => ($("last").style.color = "red"));
  await run("the elements' color", ({ each }) => each((p) => (p.style.color = "red")));
  await run("a class that a rule without a value is for", ({ document, each }) => {
    add(document, ".named {}");
    each((p) => (p.className = "named"));
  });
  await run("a class that no rule is for", ({ each }) => each((p) => (p.className = "named")));
  await run("the color of what is around", ({ $ }) => ($("around").style.color = "red"));
  await run("the font size of what is around", ({ $ }) => ($("around").style.fontSize = "30px"));
  await run("the width of what is around", ({ $ }) => ($("around").style.width = "30px"));
  await run("another element", ({ document }) => document.body.append(document.createElement("p")));
  await run("another text", ({ each }) => each((p) => (p.textContent = "ab")));
  // The attribute that names an image.
  await run("the same background attribute", ({ $ }) => {
    $("attribute").setAttribute("background", $("attribute").getAttribute("background"));
  });
  await run("a background attribute taken off and put back", async ({ $ }) => {
    const value = $("attribute").getAttribute("background");
    $("attribute").removeAttribute("background");
    await rest();
    $("attribute").setAttribute("background", value);
  });
  await run("a background attribute taken off and put back at once", ({ $ }) => {
    const value = $("attribute").getAttribute("background");
    $("attribute").removeAttribute("background");
    $("attribute").setAttribute("background", value);
  });
  await run("another attribute that stands for a style", ({ $ }) => $("attribute").setAttribute("bgcolor", "red"));
  await run("an attribute that stands for none", ({ $ }) => $("attribute").setAttribute("title", "a"));
  // The document and its frame.
  await run("the language", ({ document }) => (document.documentElement.lang = "en"));
  await run("the target", ({ window }) => (window.location.hash = "#last"));
  await run("the frame's width", ({ element }) => (element.style.width = "300px"));
  await run("another answer of a media query", ({ document, element }) => {
    add(document, "@media (min-width: 250px) { #last { color: red } }");
    element.style.width = "300px";
  });

  return JSON.stringify(cases);
})()
