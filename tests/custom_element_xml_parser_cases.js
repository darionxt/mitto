// What an XHTML document's parser does with defined elements, which tests/test_page_custom_elements.py runs over
// tests/data/custom_element_xml_parser_page.xhtml and compares with what Chrome 157 gave for the same page and script,
// in tests/data/custom_element_xml_parser_cases.json: it constructs a defined element as it makes it, after a microtask
// checkpoint and with document.write() throwing, sets the token's attributes after the constructor, moves back a
// customized built-in element that its constructor put elsewhere, fails an autonomous one, and leaves an element with a
// customelementregistry attribute of no registry.

(() => {
  const ids = ["first", "second", "para", "moving-para", "mover", "noreg"];
  const states = ids.map((id) => {
    const element = document.getElementById(id);
    const registry = element.customElementRegistry;
    return `${id}: defined=${element.matches(":defined")} parent=${element.parentNode.localName}${element.parentNode.id ? "#" + element.parentNode.id : ""} registry=${registry === null ? "null" : registry === customElements ? "global" : "other"}`;
  });
  return JSON.stringify({
    log: window.xmlLog.join(" | "),
    states: states.join(" | "),
    elsewhere: document.getElementById("elsewhere").childNodes.length,
    holder: document.getElementById("holder").childNodes.length,
    sameMovingPara: window.movingPara === document.getElementById("moving-para"),
    movers: document.querySelectorAll("x-moves").length,
  });
})()
