// What a document's parser does with elements of defined names, which tests/test_page_custom_elements.py runs in the
// Page program over tests/data/custom_element_parser_page.html and compares with what Chrome 157 gave for the same page
// and script, in tests/data/custom_element_parser_cases.json: what the page's custom elements logged while the parser
// constructed them, and what the parser left.

(() => {
  const state = (element) =>
    element ? `${Object.prototype.toString.call(element)} defined=${element.matches(":defined")}` : "none";
  const template = document.getElementById("template");
  return JSON.stringify({
    log: parserLog.join(" | "),
    throws: state(document.getElementById("throws")),
    other: state(document.getElementById("other")),
    template: state(template.content.firstElementChild),
    removed: String(document.getElementById("before-removes")),
    count: String(document.querySelectorAll("x-parsed").length),
  });
})()
