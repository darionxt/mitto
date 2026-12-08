// What a document's parser does once a custom element's callback opens the document again, which
// tests/test_page_custom_elements.py runs over tests/data/custom_element_parser_open_page.html and compares with what
// Chrome 157 gave for the same page and script, in tests/data/custom_element_parser_open_cases.json: the parser that
// document.open() stopped makes nothing more of its markup.

(() => JSON.stringify({log: (window.openLog || []).join(" | "), body: document.body ? document.body.innerHTML : "no body"}))()
