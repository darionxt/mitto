// What an XHTML document's parser does with defined elements, which tests/test_page_custom_elements.py runs over
// tests/data/custom_element_xml_parser_page.xhtml and compares with what Chrome 157 gave for the same page and script,
// in tests/data/custom_element_xml_parser_cases.json: it constructs a defined element as it makes it, after a microtask
// checkpoint and with document.write() throwing, sets the token's attributes after the constructor, moves an element
// that its constructor put elsewhere, and leaves an element with a customelementregistry attribute of no registry.

(() => {
  const ids = ["first", "second", "para", "mover", "noreg"];
  const states = ids.map((id) => {
    const element = document.getElementById(id);
    const registry = element.customElementRegistry;
    return `${id}: defined=${element.matches(":defined")} parent=${element.parentNode.localName}${element.parentNode.id ? "#" + element.parentNode.id : ""} registry=${registry === null ? "null" : registry === customElements ? "global" : "other"}`;
  });
  return JSON.stringify({
    log: window.xmlLog.join(" | "),
    states: states.join(" | "),
    elsewhere: document.getElementById("elsewhere").childNodes.length,
    movers: document.querySelectorAll("x-moves").length,
  });
})()
