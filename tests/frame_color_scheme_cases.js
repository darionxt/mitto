// The color scheme that the document of an open frame prefers as its <iframe> gets another one, for a frame of another
// site and one of the page's own origin, which tests/test_page_style_details.py runs on a Session and compares with
// what Chrome 157 gave, in tests/data/style_detail_cases.json. The page is on 127.0.0.1, and each frame shows /child,
// tests/frame_color_scheme_child.html, whose script answers the message "state" with what its media queries and styles
// say and the `change` events since the last. The value is a promise for the cases as JSON, each by the frame's site.

(async () => {
  const settle = () => new Promise((resolve) => setTimeout(resolve, 300));
  const stateOf = (frame) =>
    new Promise((resolve) => {
      addEventListener("message", ({ data }) => resolve(data), { once: true });
      frame.contentWindow.postMessage("state", "*");
    });
  const cases = {};
  for (const [name, origin] of [
    ["another site", `http://localhost:${location.port}`],
    ["the same origin", location.origin],
  ]) {
    const frame = document.createElement("iframe");
    frame.style.colorScheme = "dark";
    frame.src = `${origin}/child?${name.replaceAll(" ", "-")}`;
    const loaded = new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
    document.body.append(frame);
    await loaded;
    await settle();
    const steps = [["loaded", await stateOf(frame)]];
    for (const style of [
      "color-scheme: light",
      "color-scheme: dark",
      "",
      "color-scheme: only dark",
      "color-scheme: only dark; width: 50px",
      "color-scheme: light; display: none",
      "color-scheme: dark; display: none",
      // Shown again with a scheme that it did not have while it was hidden, and then with the other.
      "color-scheme: light",
      "color-scheme: light; display: none",
      "color-scheme: dark",
      "color-scheme: dark; display: none",
      "color-scheme: light",
    ]) {
      frame.style.cssText = style;
      await settle();
      steps.push([style, await stateOf(frame)]);
    }
    cases[name] = steps;
    frame.remove();
  }
  // An <iframe> that stays hidden as the page changes around it, and what its frame says at once when it is shown.
  const hidden = document.createElement("iframe");
  document.body.append(hidden);
  const steps = [];
  const step = (name) =>
    steps.push([name, { now: hidden.contentWindow.matchMedia("(prefers-color-scheme: dark)").matches }]);
  for (const scheme of ["dark", "light"]) {
    hidden.style.cssText = `color-scheme: ${scheme}; display: none`;
    step(`${scheme}, hidden`);
    await settle();
    document.body.style.marginLeft = scheme === "dark" ? "1px" : "2px";
    step(`${scheme}, another change`);
    await settle();
    hidden.style.cssText = `color-scheme: ${scheme}`;
    step(`${scheme}, shown`);
    await settle();
    step(`${scheme}, drawn`);
  }
  cases["hidden for a while"] = steps;
  hidden.remove();
  return JSON.stringify(cases);
})();
