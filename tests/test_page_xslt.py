"""Tests of XSLTProcessor in a Page: Session._open_page(), which stays private until M10.

A local server serves the page that each script runs in, and each test goes through both APIs. What each script gives,
and what the console says, is what Chrome 157 gave in a top-level tab with the Personas' features: XSLT on, as every
Persona's variations seed leaves it, and XML read by libxml2, as XMLRustForNonXslt is off in each seed. They need a
native library with the Page program beside it, as CI's native job installs it on every Host.
"""

import collections
import http.server
import threading
import time
from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.local_server import QuietServer

pytestmark = pytest.mark.usefixtures("both_apis")

# Longer than any local load takes, even on a busy runner.
_TIMEOUT_SECONDS = 30.0

_PAGE = b"<!DOCTYPE html><html><head><title>p</title></head><body><p id=here>x</p></body></html>"
_IMPORTED = (
    b'<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">'
    b'<xsl:template match="/"><o>imported</o></xsl:template></xsl:stylesheet>'
)

_DEPRECATION = (
    "XSLTProcessor and XSLT Processing Instructions have been deprecated by all browsers. These features will be removed "
    "from this browser soon. See https://chromestatus.com/feature/4709671889534976."
)

# What every script starts with: a parser of XML and HTML, a style sheet of templates, and a document's summary.
_PRELUDE = r"""
const parse = (s, t = 'application/xml') => new DOMParser().parseFromString(s, t);
const XSL = 'xmlns:xsl="http://www.w3.org/1999/XSL/Transform"';
const sheet = body => parse(`<xsl:stylesheet version="1.0" ${XSL}>${body}</xsl:stylesheet>`);
const ser = n => n === null ? null : new XMLSerializer().serializeToString(n);
const describe = d => d === null ? null : [d.constructor.name, d.contentType, d.URL, d.characterSet, d.compatMode, ser(d)];
"""


class _Server:
    """A local server that answers each path with a Content-Type and a body, after any delay of its own, and counts what
    it was asked for, with the headers of the last request to each path, by their names in lower case."""

    def __init__(self) -> None:
        self.routes: dict[str, tuple[str, bytes]] = {}
        self.hits: collections.Counter[str] = collections.Counter()
        self.headers: dict[str, dict[str, str]] = {}
        self.extra_headers: dict[str, tuple[tuple[str, str], ...]] = {}
        self.delays: dict[str, float] = {}
        server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def do_GET(self) -> None:
                server.hits[self.path] += 1
                server.headers[self.path] = {name.lower(): value for name, value in self.headers.items()}
                time.sleep(server.delays.get(self.path, 0))
                content_type, body = server.routes.get(self.path, ("text/plain", b"not here"))
                self.send_response(200 if self.path in server.routes else 404)
                self.send_header("Content-Type", content_type)
                for name, value in server.extra_headers.get(self.path, ()):
                    self.send_header(name, value)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, format: str, *args: Any) -> None:
                pass

        self._server = QuietServer(("127.0.0.1", 0), Handler)
        self._thread = threading.Thread(target=self._server.serve_forever, daemon=True)

    @property
    def port(self) -> int:
        return self._server.server_port

    def serve(self, path: str, content_type: str, body: bytes, *headers: tuple[str, str]) -> str:
        self.routes[path] = (content_type, body)
        self.extra_headers[path] = headers
        return f"http://127.0.0.1:{self._server.server_port}{path}"

    def __enter__(self) -> "_Server":
        self._thread.start()
        return self

    def __exit__(self, *exc_info: object) -> None:
        self._server.shutdown()
        self._server.server_close()


@pytest.fixture
def server() -> Iterator[_Server]:
    with _Server() as local_server:
        yield local_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session through each API in turn, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session() as session:
        yield session


@pytest.fixture
def page_url(server: _Server) -> str:
    server.serve("/a.xml", "application/xml", b"<r><i>1</i></r>")
    server.serve("/i.xsl", "application/xml", _IMPORTED)
    return server.serve("/page.html", "text/html", _PAGE)


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _run(page: Page, script: str) -> Any:
    """What a script gives after the prelude, run as the body of a function."""
    return page.evaluate(f"(() => {{ {_PRELUDE} {script} }})()")


def _messages(page: Page) -> list[tuple[str, str]]:
    return [(message.level, message.text) for message in page.console_messages]


def _sheet(body: bytes) -> bytes:
    return (
        b'<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">' + body + b"</xsl:stylesheet>"
    )


def _serve_loads(server: _Server) -> None:
    """Serve what the tests of XSLT's loads ask for, beside the page."""
    named = b'<xsl:template name="t">from-i</xsl:template>'
    server.serve("/i.xsl", "application/xml", _sheet(b'<xsl:template match="/"><o>imported</o></xsl:template>' + named))
    server.serve("/inc.xsl", "text/xsl", _sheet(b'<xsl:template name="u">from-inc</xsl:template>'))
    server.serve("/sub/rel.xsl", "application/xml", _sheet(b'<xsl:import href="../i.xsl"/>'))
    server.serve(
        "/latin.xsl", "application/xml; charset=windows-1252", _sheet(b'<xsl:template name="l">\xe9</xsl:template>')
    )
    server.serve("/empty.xsl", "application/xml", b"")
    server.serve(
        "/c.xsl",
        "application/xml",
        _sheet(b'<xsl:import href="c.xsl"/><xsl:template match="/"><o>c</o></xsl:template>'),
    )
    server.serve("/bad.xml", "application/xml", b"not xml")


def _refused(server: _Server, path: str) -> tuple[str, str]:
    """Chrome's console error for a load of another origin's URL in mode same-origin."""
    return (
        "error",
        f"Unsafe attempt to load URL http://localhost:{server.port}{path} from frame with URL "
        f"http://127.0.0.1:{server.port}/page.html. Domains, protocols and ports must match.\n",
    )


def test_the_constructor_warns_once_of_the_deprecation_and_the_bindings_check_the_arguments(
    session: mitto.Session, page_url: str
) -> None:
    # Chrome puts the deprecation in the console once for its page, with a warning's level, and its bindings throw their
    # type errors.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            new XSLTProcessor();
            const p = new XSLTProcessor();
            const out = [XSLTProcessor.length];
            for (const f of [() => p.importStylesheet(null), () => p.importStylesheet(),
                             () => p.transformToFragment(parse('<r/>')), () => p.transformToFragment(parse('<r/>'), null),
                             () => p.transformToDocument(1), () => p.setParameter(null, 'a'), () => p.getParameter(),
                             () => XSLTProcessor()]) {
              try { out.push(['ok', String(f())]); } catch (e) { out.push([e.constructor.name, e.message]); }
            }
            return out;
            """,
        ) == [
            0,
            [
                "TypeError",
                "Failed to execute 'importStylesheet' on 'XSLTProcessor': parameter 1 is not of type 'Node'.",
            ],
            [
                "TypeError",
                "Failed to execute 'importStylesheet' on 'XSLTProcessor': 1 argument required, but only 0 present.",
            ],
            [
                "TypeError",
                "Failed to execute 'transformToFragment' on 'XSLTProcessor': 2 arguments required, but only 1 present.",
            ],
            [
                "TypeError",
                "Failed to execute 'transformToFragment' on 'XSLTProcessor': parameter 2 is not of type 'Document'.",
            ],
            [
                "TypeError",
                "Failed to execute 'transformToDocument' on 'XSLTProcessor': parameter 1 is not of type 'Node'.",
            ],
            [
                "TypeError",
                "Failed to execute 'setParameter' on 'XSLTProcessor': 3 arguments required, but only 2 present.",
            ],
            [
                "TypeError",
                "Failed to execute 'getParameter' on 'XSLTProcessor': 2 arguments required, but only 0 present.",
            ],
            [
                "TypeError",
                "Failed to construct 'XSLTProcessor': Please use the 'new' operator, this DOM object constructor cannot "
                "be called as a function.",
            ],
        ]
        assert _messages(page) == [("warning", _DEPRECATION)]


def test_transform_to_document_makes_a_document_of_no_window_of_the_type_the_output_method_says(
    session: mitto.Session, page_url: str
) -> None:
    # HTML gives an HTMLDocument, in quirks mode without a doctype, whose head libxslt's serializer gives a meta, and
    # whose scripts never run; XML an XMLDocument, whatever the root's namespace; and text a <pre> in an XHTML document.
    # The URL is the source document's, or about:blank for another node.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:template match="/"><html><head><title>T</title></head><body><p id="x">'
                + '<xsl:value-of select="r/i"/></p><script>window.ran=1</script></body></html></xsl:template>'));
            const d = p.transformToDocument(parse('<r><i>é漢😀</i></r>'));
            return [describe(d), window.ran, d.scripts.length];
            """,
        ) == [
            [
                "HTMLDocument",
                "text/html",
                page_url,
                "UTF-8",
                "BackCompat",
                '<html xmlns="http://www.w3.org/1999/xhtml"><head>\n<meta charset="UTF-8" />\n<title>T</title>\n'
                '</head>\n<body>\n<p id="x">é漢😀</p>\n<script>window.ran=1</script>\n\n</body></html>',
            ],
            None,
            1,
        ]
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:template match="/"><html><body>b</body></html></xsl:template>'));
            const html = describe(p.transformToDocument(parse('<r/>')));
            p.importStylesheet(sheet('<xsl:output method="xml"/><xsl:template match="/"><out a="1">'
                + '<xsl:copy-of select="r/*"/></out></xsl:template>'));
            const src = parse('<r><i>1</i><j/></r>');
            const xml = [describe(p.transformToDocument(src)), describe(p.transformToDocument(src.documentElement))];
            p.importStylesheet(sheet('<xsl:template match="/"><html xmlns="http://www.w3.org/1999/xhtml"><body>b'
                + '</body></html></xsl:template>'));
            const xhtml = describe(p.transformToDocument(parse('<r/>')));
            p.importStylesheet(sheet('<xsl:output method="text"/><xsl:template match="/">a &lt; b &amp; c'
                + '</xsl:template>'));
            const text = p.transformToDocument(parse('<r/>'));
            return [html, xml, xhtml, describe(text), text.childNodes.length];
            """,
        ) == [
            [
                "HTMLDocument",
                "text/html",
                page_url,
                "UTF-8",
                "BackCompat",
                '<html xmlns="http://www.w3.org/1999/xhtml"><head></head><body>b</body></html>',
            ],
            [
                ["XMLDocument", "application/xml", page_url, "UTF-8", "CSS1Compat", '<out a="1"><i>1</i><j/></out>'],
                [
                    "XMLDocument",
                    "application/xml",
                    "about:blank",
                    "UTF-8",
                    "CSS1Compat",
                    '<out a="1"><i>1</i><j/></out>',
                ],
            ],
            [
                "XMLDocument",
                "application/xml",
                page_url,
                "UTF-8",
                "CSS1Compat",
                '<html xmlns="http://www.w3.org/1999/xhtml"><body>b</body></html>',
            ],
            [
                "XMLDocument",
                "application/xhtml+xml",
                page_url,
                "UTF-8",
                "CSS1Compat",
                '<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE html PUBLIC "-//W3C//DTD XHTML 1.0 Strict//EN" '
                '"http://www.w3.org/TR/xhtml1/DTD/xhtml1-strict.dtd"><html xmlns="http://www.w3.org/1999/xhtml">\n'
                "<head><title></title></head>\n<body>\n<pre>a &lt; b &amp; c</pre>\n</body>\n</html>",
            ],
            2,
        ]
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:output method="html" doctype-public="-//W3C//DTD HTML 4.01//EN" '
                + 'doctype-system="http://www.w3.org/TR/html4/strict.dtd"/><xsl:template match="/"><html><body>x'
                + '</body></html></xsl:template>'));
            const d = p.transformToDocument(parse('<r/>'));
            p.importStylesheet(sheet('<xsl:output method="xml" doctype-system="about:legacy-compat" standalone="yes"/>'
                + '<xsl:template match="/"><r/></xsl:template>'));
            const e = p.transformToDocument(parse('<r/>'));
            p.importStylesheet(sheet('<xsl:output method="html" indent="yes"/><xsl:template match="/"><div><p>a</p>'
                + '</div></xsl:template>'));
            const f = p.transformToDocument(parse('<r/>'));
            return [d.compatMode, [d.doctype.name, d.doctype.publicId, d.doctype.systemId], e.doctype.systemId,
                    e.xmlStandalone, e.xmlEncoding, e.xmlVersion, f.documentElement.outerHTML, d.defaultView];
            """,
        ) == [
            "CSS1Compat",
            ["html", "-//W3C//DTD HTML 4.01//EN", "http://www.w3.org/TR/html4/strict.dtd"],
            "about:legacy-compat",
            False,
            None,
            "1.0",
            "<html><head></head><body><div><p>a</p></div></body></html>",
            None,
        ]


def test_the_result_takes_the_encoding_that_xsl_output_names(session: mitto.Session, page_url: str) -> None:
    # The text is UTF-8 whatever the encoding says, and a name that no encoding has leaves UTF-8 with a warning in the
    # processor's window.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const make = e => {
              const p = new XSLTProcessor();
              p.importStylesheet(sheet(`<xsl:output method="xml" encoding="${e}"/><xsl:template match="/"><o>é</o>`
                  + '</xsl:template>'));
              const d = p.transformToDocument(parse('<r/>'));
              return [d.characterSet, ser(d)];
            };
            return [make('ISO-8859-1'), make('bogus'), make('utf-16'), make(''), make('é')];
            """,
        ) == [
            ["windows-1252", "<o>é</o>"],
            ["UTF-8", "<o>é</o>"],
            ["UTF-16LE", "<o>é</o>"],
            ["UTF-8", "<o>é</o>"],
            ["UTF-8", "<o>é</o>"],
        ]
        # Blink reads the name's bytes as Latin-1.
        assert _messages(page) == [
            ("warning", _DEPRECATION),
            ("warning", "Document encoding not valid: bogus"),
            ("warning", "Document encoding not valid: Ã©"),
        ]


def test_transform_to_fragment_parses_the_result_by_its_method(session: mitto.Session, page_url: str) -> None:
    # An HTML output document takes the html method by default, whose scripts run once the fragment is connected; XML
    # goes through libxml2's fragment parser, whose scripts never run, and gives null where it is not well formed; and
    # text is one text node.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:template match="/"><p>a</p><script>window.ran=(window.ran||0)+1</script>'
                + '<b>c</b></xsl:template>'));
            const f = p.transformToFragment(parse('<r/>'), document);
            const kids = [...f.childNodes].map(n => n.nodeName + ':' + n.namespaceURI);
            const before = window.ran;
            document.body.appendChild(f);
            return [f.constructor.name, kids, before, window.ran];
            """,
        ) == [
            "DocumentFragment",
            ["P:http://www.w3.org/1999/xhtml", "SCRIPT:http://www.w3.org/1999/xhtml", "B:http://www.w3.org/1999/xhtml"],
            None,
            1,
        ]
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:template match="/"><p>a</p><script>window.xml=1</script>t</xsl:template>'));
            const out = parse('<x/>');
            const f = p.transformToFragment(parse('<r/>'), out);
            const owned = [...f.childNodes].every(n => n.ownerDocument === out);
            out.documentElement.appendChild(f);
            p.importStylesheet(sheet('<xsl:output method="xml"/><xsl:template match="/"><p>a</p>'
                + '<script>window.xml=2</script></xsl:template>'));
            const g = p.transformToFragment(parse('<r/>'), document);
            const kids = [...g.childNodes].map(n => n.nodeName + ':' + n.namespaceURI);
            document.body.appendChild(g);
            p.importStylesheet(sheet('<xsl:output method="text"/><xsl:template match="/">a &lt;b&gt;</xsl:template>'));
            const text = [...p.transformToFragment(parse('<r/>'), document).childNodes].map(n => [n.nodeName, n.data]);
            p.importStylesheet(sheet('<xsl:output method="xml"/><xsl:template match="/">'
                + '<xsl:text disable-output-escaping="yes">&lt;a&gt;</xsl:text></xsl:template>'));
            const broken = p.transformToFragment(parse('<r/>'), parse('<x/>'));
            return [owned, ser(out), kids, window.xml, text, broken];
            """,
        ) == [
            True,
            "<x><p>a</p><script>window.xml=1</script>t</x>",
            ["p:null", "script:null"],
            None,
            [["#text", "a <b>"]],
            None,
        ]


def test_parameters_are_strings_keyed_by_their_local_name_alone(session: mitto.Session, page_url: str) -> None:
    # The namespace counts for nothing, a value becomes a string, and reset() forgets the sheet and the parameters.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:param name="a" select="\'A\'"/><xsl:param name="b" select="\'B\'"/>'
                + '<xsl:template match="/"><o><xsl:value-of select="concat($a, \'/\', $b)"/></o></xsl:template>'));
            const run = () => ser(p.transformToDocument(parse('<r/>')));
            const out = [run()];
            p.setParameter('urn:x', 'a', 1);
            out.push(p.getParameter(null, 'a'), p.getParameter('urn:y', 'a'), p.getParameter(null, 'zz'), run());
            p.setParameter(null, 'b', "it's \"q\"");
            out.push(run());
            p.removeParameter('urn:z', 'a');
            out.push(run(), p.getParameter(null, 'a'));
            p.clearParameters();
            out.push(run());
            p.setParameter(null, 'a', 'x');
            p.reset();
            out.push(p.getParameter(null, 'a'), p.transformToDocument(parse('<r/>')));
            return out;
            """,
        ) == [
            "<o>A/B</o>",
            "1",
            "1",
            None,
            "<o>1/B</o>",
            '<o>1/it\'s "q"</o>',
            '<o>A/it\'s "q"</o>',
            None,
            "<o>A/B</o>",
            None,
            None,
        ]


def test_a_parameter_with_a_lone_surrogate_reaches_the_transform_as_blink_writes_it(
    session: mitto.Session, page_url: str
) -> None:
    # Blink writes a parameter in UTF-8 leniently, a lone surrogate as the three bytes of its code point, so it is not
    # U+FFFD in the transform and counts as one character, and a name with one names no parameter. Chrome's renderer
    # crashes on a result whose text that leaves not UTF-8, where a Page gives null.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:param name="p"/><xsl:param name="q" select="\'unset\'"/>'
                + '<xsl:template match="/"><o><xsl:value-of select="$p = \'\ufffd\'"/>,'
                + '<xsl:value-of select="string-length($p)"/>,<xsl:value-of select="$q"/></o></xsl:template>'));
            p.setParameter(null, 'p', '\ud800');
            p.setParameter(null, 'q\ud800', 'v');
            const a = ser(p.transformToDocument(parse('<r/>')));
            p.setParameter(null, 'p', 'x\udc00y');
            const b = ser(p.transformToDocument(parse('<r/>')));
            const kept = p.getParameter(null, 'p') === 'x\udc00y';
            p.importStylesheet(sheet('<xsl:param name="p"/><xsl:template match="/"><o><xsl:value-of select="$p"/></o>'
                + '</xsl:template>'));
            return [a, b, kept, p.transformToDocument(parse('<r/>'))];
            """,
        ) == ["<o>false,1,unset</o>", "<o>false,3,unset</o>", True, None]


def test_a_style_sheet_that_does_not_parse_puts_its_errors_in_the_console_of_its_owners_frame(
    session: mitto.Session, page_url: str
) -> None:
    # A sheet's markup is its node's, as HTML in an HTML document, so an element there gives libxml2 errors, which go to
    # the console of the frame of the sheet's owner: the node's parent's document, or the processor's for a node of no
    # parent. A DOMParser document has no frame, so its errors go nowhere.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            const e = document.createElementNS('http://www.w3.org/1999/XSL/Transform', 'xsl:stylesheet');
            e.setAttribute('version', '1.0');
            document.body.appendChild(e);
            p.importStylesheet(e);
            const a = p.transformToDocument(parse('<r/>'));
            const t = document.createElement('div');
            t.innerHTML = '<p>a<br>b';
            document.body.appendChild(t);
            p.importStylesheet(t);
            const b = p.transformToDocument(parse('<r/>'));
            p.importStylesheet(parse('<div><p>a<br>b</p></div>', 'text/html').body.firstChild);
            const c = p.transformToDocument(parse('<r/>'));
            p.importStylesheet(document.createTextNode('x'));
            const d = p.transformToDocument(parse('<r/>'));
            const u = document.createElement('div');
            u.appendChild(document.createElementNS('urn:x', 'pé:b'));
            document.body.appendChild(u);
            p.importStylesheet(u);
            return [a, b, c, d, p.transformToDocument(parse('<r/>'))];
            """,
        ) == [None, None, None, None, None]
        assert _messages(page) == [
            ("warning", _DEPRECATION),
            ("error", "Namespace prefix xsl on stylesheet is not defined\n"),
            ("error", "Opening and ending tag mismatch: br line 1 and p\n"),
            ("error", "Opening and ending tag mismatch: p line 1 and div\n"),
            ("error", "Start tag expected, '<' not found\n"),
            # Blink's console reads libxml2's message as Latin-1.
            ("error", "Namespace prefix pÃ© on b is not defined\n"),
        ]


def test_a_transform_that_cannot_run_gives_null(session: mitto.Session, page_url: str) -> None:
    # No sheet, one that does not compile, a document that is not a sheet, xsl:message that terminates, xsl:document,
    # whose extension element is gone, and an HTML document as the sheet, serialized as HTML, each give null, and what
    # libxslt says of them goes nowhere a page sees.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            const out = [p.transformToDocument(parse('<r/>')), p.transformToFragment(parse('<r/>'), document)];
            for (const s of [sheet('<xsl:template match="/"><xsl:value-of select="!!!"/></xsl:template>'),
                             parse('<notasheet/>'),
                             sheet('<xsl:template match="/"><o><xsl:message terminate="yes">stop</xsl:message></o>'
                                   + '</xsl:template>'),
                             sheet('<xsl:template match="/"><o><xsl:document href="x.xml" xsl:version="1.1"><x/>'
                                   + '<xsl:fallback>fb</xsl:fallback></xsl:document>after</o></xsl:template>'),
                             parse(`<xsl:stylesheet version="1.0" ${XSL}><xsl:template match="/"><o/></xsl:template>`
                                   + '</xsl:stylesheet>', 'text/html')]) {
              p.importStylesheet(s);
              out.push(p.transformToDocument(parse('<r/>')));
            }
            p.importStylesheet(sheet('<xsl:template match="/"><o><xsl:message>go</xsl:message></o></xsl:template>'));
            out.push(ser(p.transformToDocument(parse('<r/>'))));
            // A sort whose second key fails for one node of two that the first cannot tell apart.
            p.importStylesheet(sheet('<xsl:template match="/"><o><xsl:for-each select="r/w"><xsl:sort select="\'x\'"/>'
                + '<xsl:sort select="system-property(@k)"/><xsl:value-of select="."/></xsl:for-each></o>'
                + '</xsl:template>'));
            out.push(p.transformToDocument(parse('<r><w k="xsl:vendor">1</w><w k="nope:x">2</w></r>')),
                     p.transformToDocument(parse('<r><w k="nope:x">2</w><w k="xsl:vendor">1</w></r>')));
            return out;
            """,
        ) == [None, None, None, None, None, None, None, "<o/>", None, None]
        assert _messages(page) == [("warning", _DEPRECATION)]


def test_xsl_sort_collates_text_by_icu_and_numbers_with_nan_first(session: mitto.Session, page_url: str) -> None:
    # English by default, with upper case first, the language's collation where lang names one, and libxslt's order of
    # the source for what compares equal.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            const words = ['z', 'a', 'ö', 'Ä', 'b', 'B', 'å', 'o', 'é', 'e'];
            const src = parse('<r>' + words.map(w => `<w>${w}</w>`).join('') + '</r>');
            const run = attrs => {
              p.importStylesheet(sheet(`<xsl:template match="/"><o><xsl:for-each select="r/w"><xsl:sort ${attrs}/>`
                  + '<xsl:value-of select="."/></xsl:for-each></o></xsl:template>'));
              return p.transformToDocument(src).documentElement.textContent;
            };
            const text = [run(''), run('lang="sv"'), run('lang="de"'), run('case-order="lower-first"'),
                          run('case-order="upper-first"'), run('order="descending"'), run('data-type="number"'),
                          run('lang="de_DE@collation=phonebook"'), run('lang="xx-bogus"')];
            const numbers = parse('<r><n>10</n><n>x</n><n>2</n><n>-1</n><n>2</n><n>NaN</n></r>');
            p.importStylesheet(sheet('<xsl:template match="/"><o><xsl:for-each select="r/n"><xsl:sort data-type="number"/>'
                + '<xsl:value-of select="."/>,</xsl:for-each></o></xsl:template>'));
            const up = p.transformToDocument(numbers).documentElement.textContent;
            p.importStylesheet(sheet('<xsl:template match="/"><o><xsl:for-each select="r/n">'
                + '<xsl:sort data-type="number" order="descending"/><xsl:sort select="string-length(.)"/>'
                + '<xsl:value-of select="."/>,</xsl:for-each></o></xsl:template>'));
            return [text, up, p.transformToDocument(numbers).documentElement.textContent];
            """,
        ) == [
            [
                "aåÄBbeéoöz",
                "aBbeéozåÄö",
                "aåÄBbeéoöz",
                "aåÄbBeéoöz",
                "aåÄBbeéoöz",
                "zöoéebBÄåa",
                "zaöÄbBåoée",
                "aåÄBbeéoöz",
                "aåÄBbeéoöz",
            ],
            "x,NaN,-1,2,2,10,",
            "10,2,2,-1,x,NaN,",
        ]


def test_a_transform_has_exslts_node_set_and_libxslts_properties(session: mitto.Session, page_url: str) -> None:
    # node-set() makes a node-set of a string's text too, no other EXSLT function is there, and saxon:output is gone, so
    # its xsl:fallback applies.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(parse(`<xsl:stylesheet version="1.0" ${XSL} xmlns:exsl="http://exslt.org/common"
                xmlns:saxon="http://icl.com/saxon" xmlns:str="http://exslt.org/strings"
                extension-element-prefixes="saxon"><xsl:template match="/"><o>
                <a><xsl:value-of select="count(exsl:node-set('abc'))"/>:<xsl:value-of select="exsl:node-set('abc')"/></a>
                <b><xsl:value-of select="function-available('exsl:node-set')"/>,<xsl:value-of
                   select="function-available('str:tokenize')"/>,<xsl:value-of
                   select="function-available('exsl:object-type')"/></b>
                <c><xsl:value-of select="system-property('xsl:vendor')"/>|<xsl:value-of
                   select="system-property('xsl:vendor-url')"/>|<xsl:value-of select="system-property('xsl:version')"/></c>
                <d><saxon:output href="x.xml"><x/><xsl:fallback>fell</xsl:fallback></saxon:output></d>
                <e><xsl:variable name="v"><i>1</i><i>2</i></xsl:variable><xsl:value-of
                   select="count(exsl:node-set($v)/i)"/></e>
                </o></xsl:template></xsl:stylesheet>`));
            return ser(p.transformToDocument(parse('<r/>')));
            """,
        ) == (
            '<o xmlns:exsl="http://exslt.org/common" xmlns:str="http://exslt.org/strings"><a>1:abc</a>'
            "<b>true,false,false</b><c>libxslt|http://xmlsoft.org/XSLT/|1.0</c><d>fell</d><e>2</e></o>"
        )


def test_a_style_sheet_or_source_of_a_document_of_no_frame_loads_nothing(
    session: mitto.Session, page_url: str, server: _Server
) -> None:
    # Blink fetches nothing for a document of no frame: document() of a URL with a DOMParser document as the source gives
    # an empty node-set, and an xsl:import of a sheet that is an element of a DOMParser document does not load, so the
    # sheet does not compile. document('') is the sheet's document, which libxslt finds among the documents it holds by
    # its URL: the source document where the source is a document at the same URL, as two of DOMParser's are.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:template match="/"><o><xsl:value-of select="count(document(\'a.xml\')/*)"/>|'
                + '<xsl:value-of select="name(document(\'\')/*)"/></o></xsl:template>'));
            const src = parse('<r/>');
            const d = [ser(p.transformToDocument(src)), ser(p.transformToDocument(src.documentElement)),
                       ser(p.transformToDocument(document.implementation.createDocument(null, 'r')))];
            p.importStylesheet(sheet('<xsl:import href="i.xsl"/><xsl:template match="r"><own/></xsl:template>')
                .documentElement);
            return [d, p.transformToDocument(parse('<r/>'))];
            """,
        ) == [["<o>0|r</o>", "<o>0|xsl:stylesheet</o>", "<o>0|xsl:stylesheet</o>"], None]
        assert (server.hits["/a.xml"], server.hits["/i.xsl"]) == (0, 0)


def test_a_source_of_an_html_document_is_its_markup_as_html(session: mitto.Session, page_url: str) -> None:
    # The source is parsed again from its node's markup, which is HTML in an HTML document; a fragment of an HTML output
    # document is HTML whatever the result's namespaces.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:template match="/"><o><xsl:value-of select="name(/*)"/></o></xsl:template>'));
            const here = document.getElementById('here');
            return [ser(p.transformToDocument(document)),
                    ser(p.transformToDocument(document.implementation.createHTMLDocument('t'))),
                    ser(p.transformToDocument(here)), ser(p.transformToFragment(here, document))];
            """,
        ) == ["<o>html</o>", "<o>html</o>", "<o>p</o>", '<o xmlns="http://www.w3.org/1999/xhtml">p</o>']


def test_a_source_of_a_document_that_has_left_its_window_makes_no_document(
    session: mitto.Session, page_url: str
) -> None:
    # A frame's document whose frame has gone, or whose window another document has, has no execution context, as Blink's
    # Document::Shutdown() leaves it, so transformToDocument() gives null for its nodes; transformToFragment() asks for
    # no context, and a sheet's node there still parses.
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:template match="/"><o><xsl:value-of select="name(/*)"/></o></xsl:template>'));
            const f = document.createElement('iframe');
            document.body.appendChild(f);
            const d = f.contentDocument;
            d.body.innerHTML = '<p>x</p>';
            const el = d.body.firstChild;
            const before = ser(p.transformToDocument(el));
            const s = d.importNode(sheet('<xsl:template match="/"><o/></xsl:template>').documentElement, true);
            d.body.appendChild(s);
            f.remove();
            const after = [ser(p.transformToDocument(el)), ser(p.transformToDocument(d)),
                           ser(p.transformToFragment(el, document)), ser(p.transformToFragment(parse('<r/>'), d))];
            const q = new XSLTProcessor();
            q.importStylesheet(s);
            return [before, after, ser(q.transformToDocument(parse('<r/>')))];
            """,
        ) == [
            "<o>p</o>",
            [
                None,
                None,
                '<o xmlns="http://www.w3.org/1999/xhtml">p</o>',
                '<o xmlns="http://www.w3.org/1999/xhtml">r</o>',
            ],
            "<o/>",
        ]
        assert page.evaluate(
            f"""(async () => {{ {_PRELUDE}
                const f = document.createElement('iframe');
                document.body.appendChild(f);
                const d = f.contentDocument;
                const el = d.documentElement;
                f.src = 'a.xml';
                await new Promise(r => f.onload = r);
                const p = new XSLTProcessor();
                p.importStylesheet(sheet('<xsl:template match="/"><o><xsl:value-of select="name(/*)"/></o>'
                    + '</xsl:template>'));
                return [f.contentDocument === d, ser(p.transformToDocument(el)),
                        ser(p.transformToDocument(f.contentDocument))];
                }})()"""
        ) == [False, None, "<o>r</o>"]


def test_imports_and_includes_load_through_the_session_while_the_script_waits(
    session: mitto.Session, page_url: str, server: _Server
) -> None:
    # Each transform parses and compiles its sheet again, and so loads the sheet's imports and then its includes again,
    # each against the URL of the sheet that asks, decoded by the response's charset, in mode same-origin.
    _serve_loads(server)
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            p.importStylesheet(sheet('<xsl:import href="i.xsl"/><xsl:include href="inc.xsl"/><xsl:template match="/">'
                + '<own><xsl:call-template name="t"/>|<xsl:call-template name="u"/></own></xsl:template>'));
            const a = [ser(p.transformToDocument(parse('<r/>'))), ser(p.transformToDocument(parse('<x/>')))];
            p.importStylesheet(sheet('<xsl:import href="sub/rel.xsl"/><xsl:include href="latin.xsl"/>'
                + '<xsl:template match="/"><own><xsl:call-template name="t"/>|<xsl:call-template name="l"/></own>'
                + '</xsl:template>'));
            return [a, ser(p.transformToDocument(parse('<r/>')))];
            """,
        ) == [["<own>from-i|from-inc</own>", "<own>from-i|from-inc</own>"], "<own>from-i|\u00e9</own>"]
        assert _messages(page) == [("warning", _DEPRECATION)]
    assert {path: server.hits[path] for path in ("/i.xsl", "/inc.xsl", "/sub/rel.xsl", "/latin.xsl")} == {
        "/i.xsl": 3,
        "/inc.xsl": 2,
        "/sub/rel.xsl": 1,
        "/latin.xsl": 1,
    }
    headers = server.headers["/i.xsl"]
    assert (headers["accept"], headers["sec-fetch-mode"], headers["sec-fetch-dest"]) == (
        "text/css,*/*;q=0.1",
        "same-origin",
        "xslt",
    )


def test_a_sheet_that_does_not_load_leaves_the_sheet_that_imports_it_uncompiled(
    session: mitto.Session, page_url: str, server: _Server
) -> None:
    # A status of 400 or more, an empty body, another origin's URL, which the page refuses before anything is asked with
    # Chrome's console error, and a sheet that imports itself, which is asked for once more before the cycle shows.
    # Chrome's DevTools also log each failed load, which no page sees.
    _serve_loads(server)
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const out = [];
            for (const href of ['missing.xsl', 'empty.xsl', `http://localhost:${location.port}/i.xsl`, 'c.xsl']) {
              const p = new XSLTProcessor();
              p.importStylesheet(sheet(`<xsl:import href="${href}"/><xsl:template match="r"><own/></xsl:template>`));
              out.push(ser(p.transformToDocument(parse('<r/>'))));
            }
            return out;
            """,
        ) == [None, None, None, None]
        assert _messages(page) == [("warning", _DEPRECATION), _refused(server, "/i.xsl")]
    assert {path: server.hits[path] for path in ("/missing.xsl", "/empty.xsl", "/i.xsl", "/c.xsl")} == {
        "/missing.xsl": 1,
        "/empty.xsl": 1,
        "/i.xsl": 0,
        "/c.xsl": 2,
    }


def test_a_sheet_of_an_element_loads_through_the_window_of_its_document(
    session: mitto.Session, page_url: str, server: _Server
) -> None:
    # The sheet's owner is the element's parent's document: the page's loads the import, and an HTML document of no
    # frame loads nothing, so its sheet does not compile.
    _serve_loads(server)
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            const s = document.importNode(sheet('<xsl:import href="i.xsl"/><xsl:template match="r"><own/></xsl:template>')
                .documentElement, true);
            document.body.appendChild(s);
            p.importStylesheet(s);
            const a = ser(p.transformToDocument(parse('<r/>')));
            const d = document.implementation.createHTMLDocument('');
            const s2 = d.importNode(s, true);
            d.body.appendChild(s2);
            p.importStylesheet(s2);
            return [a, ser(p.transformToDocument(parse('<r/>')))];
            """,
        ) == ["<o>imported</o>", None]
    assert server.hits["/i.xsl"] == 1


def test_document_loads_through_the_window_of_the_sources_document_whatever_the_status(
    session: mitto.Session, page_url: str, server: _Server
) -> None:
    # The source's document asks, as a fetch() in mode same-origin with credentials: the page's, for the page or one of
    # its elements, and none for a DOMParser document. The body counts whatever its status, and gives a document only
    # when it parses, with libxml2's error in the console otherwise, and another origin's URL is refused.
    _serve_loads(server)
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const p = new XSLTProcessor();
            const other = `concat('http://localhost:', '${location.port}', '/a.xml')`;
            p.importStylesheet(sheet('<xsl:template match="/"><o><xsl:value-of select="count(document(\'a.xml\')/r/i)"/>|'
                + '<xsl:value-of select="count(document(\'missing.xml\')/*)"/>|'
                + '<xsl:value-of select="count(document(\'bad.xml\')/*)"/>|'
                + `<xsl:value-of select="count(document(${other})/*)"/></o></xsl:template>`));
            return [ser(p.transformToDocument(document)), ser(p.transformToDocument(parse('<r/>'))),
                    ser(p.transformToDocument(document.getElementById('here')))];
            """,
        ) == ["<o>1|0|0|0</o>", "<o>0|0|0|0</o>", "<o>1|0|0|0</o>"]
        parse_error = ("error", "Start tag expected, '<' not found")
        assert _messages(page) == [
            ("warning", _DEPRECATION),
            *[parse_error, parse_error, _refused(server, "/a.xml")] * 2,
        ]
    assert {path: server.hits[path] for path in ("/a.xml", "/missing.xml", "/bad.xml")} == {
        "/a.xml": 2,
        "/missing.xml": 2,
        "/bad.xml": 2,
    }
    headers = server.headers["/a.xml"]
    assert (headers["accept"], headers["sec-fetch-mode"], headers["sec-fetch-dest"]) == ("*/*", "same-origin", "empty")


def test_xslts_parses_load_external_dtds_and_entities_as_document_does(
    session: mitto.Session, page_url: str, server: _Server
) -> None:
    # What document() reads loads its external DTD and entities, and a sheet its external entities, through the same
    # window, in mode same-origin: never the DTD of XHTML, another origin's with Chrome's console error, and a response
    # that says nosniff only with the type of an external entity, with Chrome's console error otherwise.
    nosniff = ("X-Content-Type-Options", "nosniff")
    server.serve("/d.xml", "application/xml", b'<!DOCTYPE r SYSTEM "r.dtd"><r>&e;</r>')
    server.serve("/r.dtd", "application/xml-dtd", b'<!ENTITY e "from-dtd">')
    server.serve("/n.xml", "application/xml", b'<!DOCTYPE r SYSTEM "n.dtd"><r>&e;</r>')
    server.serve("/n.dtd", "application/xml-dtd", b'<!ENTITY e "from-dtd">', nosniff)
    server.serve("/k.xml", "application/xml", b'<!DOCTYPE r SYSTEM "k.dtd"><r>&e;</r>')
    server.serve("/k.dtd", "text/xml-external-parsed-entity", b'<!ENTITY e "from-k">', nosniff)
    xhtml = b'"-//W3C//DTD XHTML 1.0 Strict//EN" "http://www.w3.org/TR/xhtml1/DTD/xhtml1-strict.dtd"'
    server.serve("/x.xml", "application/xml", b"<!DOCTYPE html PUBLIC " + xhtml + b"><r>x</r>")
    other = f"http://localhost:{server.port}/r.dtd".encode()
    server.serve("/c.xml", "application/xml", b'<!DOCTYPE r SYSTEM "' + other + b'"><r>&e;</r>')
    server.serve("/ent.xml", "application/xml", b'<!DOCTYPE r [<!ENTITY e SYSTEM "e.txt">]><r>&e;</r>')
    server.serve("/e.txt", "text/plain", b"from-entity")
    server.serve(
        "/s.xsl",
        "application/xml",
        b'<!DOCTYPE xsl:stylesheet [<!ENTITY e SYSTEM "e.txt">]>'
        + _sheet(b'<xsl:template match="/"><o>&e;</o></xsl:template>'),
    )
    with _open_page(session, page_url) as page:
        assert _run(
            page,
            r"""
            const out = [];
            for (const f of ['d.xml', 'n.xml', 'k.xml', 'x.xml', 'c.xml', 'ent.xml']) {
              const p = new XSLTProcessor();
              p.importStylesheet(sheet(`<xsl:template match="/"><o><xsl:value-of select="document('${f}')/r"/></o>`
                  + '</xsl:template>'));
              out.push(ser(p.transformToDocument(document.getElementById('here'))));
            }
            const q = new XSLTProcessor();
            q.importStylesheet(sheet('<xsl:import href="s.xsl"/>'));
            out.push(ser(q.transformToDocument(document.getElementById('here'))));
            return out;
            """,
        ) == [
            "<o>from-dtd</o>",
            "<o/>",
            "<o>from-k</o>",
            "<o>x</o>",
            "<o/>",
            "<o>from-entity</o>",
            "<o>from-entity</o>",
        ]
        undefined = ("error", "Entity 'e' not defined\n")
        assert _messages(page) == [
            ("warning", _DEPRECATION),
            (
                "error",
                f"Refused to load XML external entity from 'http://127.0.0.1:{server.port}/n.dtd' because its MIME type "
                "('application/xml-dtd') is incorrect, and strict MIME type checking is enabled.",
            ),
            undefined,
            _refused(server, "/r.dtd"),
            undefined,
        ]
    assert {path: server.hits[path] for path in ("/r.dtd", "/n.dtd", "/k.dtd", "/e.txt")} == {
        "/r.dtd": 1,
        "/n.dtd": 1,
        "/k.dtd": 1,
        "/e.txt": 2,
    }
    headers = server.headers["/r.dtd"]
    assert (headers["accept"], headers["sec-fetch-mode"], headers["sec-fetch-dest"]) == ("*/*", "same-origin", "empty")


# The transform of a frame's XML document by its xml-stylesheet processing instruction, as Chrome for Testing 157 gave
# each in a tab of its own. Each source has an XHTML script with src under its root element, which keeps Chrome's
# deprecation banner away (SourceHasPolyfillScript()), and which never runs, as the parser stops before it.
_XHTML_SCRIPT_WITH_SRC = b'<script xmlns="http://www.w3.org/1999/xhtml" src="poly.js"/>'


def _source(href: bytes, *, before_root: bool = True, polyfill: bool = True) -> bytes:
    pi = b'<?xml-stylesheet type="text/xsl" href="' + href + b'"?>\n'
    root = b"<r>" + (_XHTML_SCRIPT_WITH_SRC if polyfill else b"") + b"<i>caf\xc3\xa9</i></r>"
    return b'<?xml version="1.0" encoding="UTF-8"?>\n' + (pi + root if before_root else root + b"\n" + pi)


# A result whose script logs its document's events.
_EVENT_LOG = (
    b"window.log=[];document.addEventListener('readystatechange',()=>log.push('rs:'+document.readyState));"
    b"document.addEventListener('DOMContentLoaded',()=>log.push('dcl'));addEventListener('load',()=>log.push('load'));"
    b"addEventListener('pageshow',e=>log.push('pageshow:'+e.persisted));log.push('script:'+document.readyState);"
)
_HTML_SHEET = _sheet(
    b'<xsl:output method="html"/><xsl:template match="/"><html><head><title>T</title><script>'
    + _EVENT_LOG
    + b'</script></head><body><p id="v"><xsl:value-of select="r/i"/></p></body></html></xsl:template>'
)

_RESULT = r"""
const d = document;
return {
  type: d.constructor.name, contentType: d.contentType, charset: d.characterSet, compat: d.compatMode,
  doctype: d.doctype && [d.doctype.name, d.doctype.publicId], url: d.URL, referrer: d.referrer, ready: d.readyState,
  children: [...d.childNodes].map(n => n.nodeType + ':' + n.nodeName), body: d.body && d.body.innerHTML,
  head: d.head && [...d.head.children].map(e => e.nodeName), log: window.log, poly: window.polyRan,
  history: history.length, entries: navigation.entries().length, cookie: d.cookie,
  nav: performance.getEntriesByType('navigation').map(e => e.type),
};
"""


def test_an_xml_stylesheet_transforms_its_document_into_a_new_one_at_its_url(session: mitto.Session, server: _Server):
    # The sheet loads as RequestKind.XSLT, and the result takes the document's place at its URL and origin, with its
    # cookies, its own events and the history as it was: the one entry of the Page, as Chrome's tab, which started at
    # about:blank, kept its two.
    url = server.serve("/doc.xml", "application/xml", _source(b"s.xsl"), ("Set-Cookie", "c=1; Path=/"))
    server.serve("/s.xsl", "application/xml", _HTML_SHEET)
    with _open_page(session, url) as page:
        assert page.evaluate(f"(() => {{ {_RESULT} }})()") == {
            "type": "HTMLDocument",
            "contentType": "text/html",
            "charset": "UTF-8",
            "compat": "BackCompat",
            "doctype": None,
            "url": url,
            "referrer": "",
            "ready": "complete",
            "children": ["1:HTML"],
            "body": '<p id="v">café</p>\n',
            "head": ["META", "TITLE", "SCRIPT"],
            "log": ["script:loading", "rs:interactive", "dcl", "rs:complete", "load", "pageshow:false"],
            "history": 1,
            "entries": 1,
            "cookie": "c=1",
            "nav": ["navigate"],
        }
        assert page.evaluate("document.querySelector('meta').outerHTML") == '<meta charset="UTF-8">'
        assert _messages(page) == [("warning", _DEPRECATION)]
    assert (server.hits["/doc.xml"], server.hits["/s.xsl"], server.hits["/poly.js"]) == (1, 1, 0)
    headers = server.headers["/s.xsl"]
    assert (headers["accept"], headers["sec-fetch-mode"], headers["sec-fetch-dest"]) == (
        "text/css,*/*;q=0.1",
        "same-origin",
        "xslt",
    )


@pytest.mark.parametrize(
    ("output", "template", "expected"),
    [
        (
            b'<xsl:output method="xml"/>',
            b'<out a="1"><xsl:value-of select="r/i"/></out>',
            ["XMLDocument", "application/xml", "UTF-8", ["1:out"], '<out a="1">café</out>'],
        ),
        (
            b'<xsl:output method="text"/>',
            b'text: <xsl:value-of select="r/i"/>',
            [
                "XMLDocument",
                "application/xhtml+xml",
                "UTF-8",
                ["10:html", "1:html"],
                '<html xmlns="http://www.w3.org/1999/xhtml">\n<head><title></title></head>\n<body>\n'
                "<pre>text: café</pre>\n</body>\n</html>",
            ],
        ),
        (
            b'<xsl:output method="html" encoding="windows-1252"/>',
            b'<html><body><p><xsl:value-of select="r/i"/></p></body></html>',
            [
                "HTMLDocument",
                "text/html",
                "windows-1252",
                ["1:HTML"],
                "<html><head></head><body><p>café</p></body></html>",
            ],
        ),
        (
            b'<xsl:output method="xml" encoding="iso-8859-1"/>',
            b'<out><xsl:value-of select="r/i"/></out>',
            ["XMLDocument", "application/xml", "windows-1252", ["1:out"], "<out>café</out>"],
        ),
    ],
    ids=["xml", "text", "html_windows_1252", "xml_latin1"],
)
def test_the_result_is_a_document_of_its_method_in_its_encoding(
    session: mitto.Session, server: _Server, output: bytes, template: bytes, expected: list[Any]
):
    url = server.serve("/doc.xml", "application/xml", _source(b"s.xsl"))
    server.serve(
        "/s.xsl", "application/xml", _sheet(output + b'<xsl:template match="/">' + template + b"</xsl:template>")
    )
    with _open_page(session, url) as page:
        assert (
            page.evaluate(
                "const d = document; [d.constructor.name, d.contentType, d.characterSet,"
                " [...d.childNodes].map(n => n.nodeType + ':' + n.nodeName), d.documentElement.outerHTML]"
            )
            == expected
        )


@pytest.mark.parametrize(
    ("href", "sheet", "children", "asked", "console"),
    [
        # A sheet that does not load, by its status too, leaves the document, which stopped at the processing
        # instruction, but tries the transform all the same.
        (b"nope.xsl", None, ["7:xml-stylesheet"], {"/nope.xsl": 1}, ["deprecation"]),
        # One of another origin is refused before anything is asked, with Chrome's console error.
        (b"http://localhost:PORT/s.xsl", _HTML_SHEET, ["7:xml-stylesheet"], {"/s.xsl": 0}, ["refused", "deprecation"]),
        # One that names an element that the document does not have loads nothing, and no transform compiles it.
        (b"#s", None, ["7:xml-stylesheet"], {}, ["deprecation"]),
        # One that runs into an error makes an empty result, which takes the document's place.
        (
            b"bad.xsl",
            _sheet(b'<xsl:template match="/"><xsl:bogus/></xsl:template>'),
            [],
            {"/bad.xsl": 1},
            ["deprecation"],
        ),
    ],
    ids=["status", "other_origin", "embedded", "error"],
)
def test_a_transform_that_fails_or_makes_nothing(
    session: mitto.Session,
    server: _Server,
    href: bytes,
    sheet: bytes | None,
    children: list[str],
    asked: dict[str, int],
    console: list[str],
):
    url = server.serve("/doc.xml", "application/xml", _source(href.replace(b"PORT", str(server.port).encode())))
    if sheet is not None:
        server.serve("/" + href.decode().rsplit("/", 1)[-1], "application/xml", sheet)
    refused = (
        "error",
        f"Unsafe attempt to load URL http://localhost:{server.port}/s.xsl from frame with URL {url}. Domains, protocols "
        "and ports must match.\n",
    )
    with _open_page(session, url) as page:
        assert page.evaluate(
            "const d = document; [d.constructor.name, d.contentType, d.readyState,"
            " [...d.childNodes].map(n => n.nodeType + ':' + n.nodeName)]"
        ) == ["XMLDocument", "application/xml", "complete", children]
        assert _messages(page) == [refused if kind == "refused" else ("warning", _DEPRECATION) for kind in console]
    assert {path: server.hits[path] for path in asked} == asked


@pytest.mark.parametrize(
    ("before", "name"),
    [(b"<!DOCTYPE d [<!ATTLIST xsl:stylesheet id ID #REQUIRED>]>", b"id"), (b"", b"xml:id")],
    ids=["dtd", "xml_id"],
)
def test_a_sheet_in_the_document_itself_transforms_it(
    session: mitto.Session, server: _Server, before: bytes, name: bytes
):
    # The href names the element by its ID, which a document type or xml:id gives it. Nothing is asked for.
    url = server.serve(
        "/doc.xml",
        "application/xml",
        b'<?xml-stylesheet type="text/xsl" href="#s"?>'
        + before
        + b"<d><i>text</i><xsl:stylesheet "
        + name
        + b'="s" version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"><xsl:template match="/">'
        b'<o><xsl:value-of select="d/i"/></o></xsl:template></xsl:stylesheet></d>',
    )
    with _open_page(session, url) as page:
        assert page.evaluate(
            "[document.contentType, document.documentElement.nodeName, document.documentElement.lastChild.data]"
        ) == ["application/xml", "o", "text"]
        assert _messages(page) == [("warning", _DEPRECATION)]
    assert [path for path in server.hits if path != "/favicon.ico"] == ["/doc.xml"]


def test_an_xml_stylesheet_after_the_root_element_transforms_nothing(session: mitto.Session, server: _Server):
    # The parser goes on, and a document with no element of a known namespace gets the XML tree viewer, which takes the
    # processing instruction away from the document's children. Its sheet's load starts as it goes in, as in Chrome, and
    # its leaving lets the load go soon, which may or may not reach the server first.
    url = server.serve("/doc.xml", "application/xml", _source(b"s.xsl", before_root=False, polyfill=False))
    server.serve("/s.xsl", "application/xml", _HTML_SHEET)
    with _open_page(session, url) as page:
        assert page.evaluate(
            "[[...document.childNodes].map(n => n.nodeType + ':' + n.nodeName),"
            " document.body.innerHTML.startsWith("
            '\'<div xmlns="http://www.w3.org/1999/xhtml" id="webkit-xml-viewer-source-xml"><r xmlns="">\')]'
        ) == [["1:html"], True]
        assert _messages(page) == []


def test_a_frames_transform_commits_a_new_window_in_the_frame_when_the_sheet_loads(
    session: mitto.Session, server: _Server
):
    # The parent sees the source, which stopped at the processing instruction, while the sheet loads, then the result
    # in a new window of the frame's WindowProxy, whose time origin is the commit's, with the source's referrer, and the
    # frame's element hears one load. Chrome's source document is complete by then, and a Page's stays interactive, a
    # Known Gap, and has a window left, as any document that its frame left has (Chrome's defaultView is null). The
    # parent looks once the source's parse has ended: before that, it may see the source loading with the processing
    # instruction already in it, as Blink's XML parser and a Page's parse each piece of the body as it comes.
    server.serve("/doc.xml", "application/xml", _source(b"slow.xsl"))
    server.serve("/slow.xsl", "application/xml", _HTML_SHEET)
    server.delays["/slow.xsl"] = 1.5
    parent = server.serve(
        "/frame.html",
        "text/html",
        b"""<!DOCTYPE html><title>parent</title><script>
window.seen = []; window.loads = 0;
const f = document.createElement('iframe');
f.onload = () => { loads++; };
f.src = 'doc.xml';
document.documentElement.append(f);
const tick = setInterval(() => {
  const d = f.contentDocument;
  if (d && d.URL.endsWith('doc.xml') && d.contentType == 'application/xml' && d.readyState != 'loading' &&
      !f.contentWindow.marker) {
    f.contentWindow.marker = 1;
    window.firstOrigin = f.contentWindow.performance.timeOrigin;
    window.firstWindow = f.contentWindow;
    window.firstDocument = d;
    seen.push([d.readyState, [...d.childNodes].map(n => n.nodeName).join(',')]);
  }
}, 5);
</script>""",
    )
    with _open_page(session, parent) as page:
        assert page.evaluate(
            r"""(async () => {
              await new Promise(resolve => setTimeout(resolve, 2500));
              const f = document.querySelector('iframe');
              const w = f.contentWindow, d = f.contentDocument;
              return {loads, seen, marker: w.marker === undefined, sameProxy: w === firstWindow,
                later: w.performance.timeOrigin - firstOrigin >= 1000,
                oldChildren: [...firstDocument.childNodes].map(n => n.nodeName),
                referrer: d.referrer, type: d.constructor.name,
                body: d.body.innerHTML, log: w.log, history: history.length,
                navType: w.performance.getEntriesByType('navigation').map(e => e.type)};
            })()"""
        ) == {
            "loads": 1,
            "seen": [["interactive", "xml-stylesheet"]],
            "marker": True,
            "sameProxy": True,
            "later": True,
            "oldChildren": ["xml-stylesheet"],
            "referrer": parent,
            "type": "HTMLDocument",
            "body": '<p id="v">café</p>\n',
            "log": ["script:loading", "rs:interactive", "dcl", "rs:complete", "load", "pageshow:false"],
            "history": 1,
            "navType": ["navigate"],
        }
        assert _messages(page) == [("warning", _DEPRECATION)]


def test_a_frames_result_keeps_its_entry_which_a_traversal_transforms_again(session: mitto.Session, server: _Server):
    # The result takes the frame's entry of the source, which a later navigation of the frame leaves and history.back()
    # goes to again: the Session repeats the source's navigation, whose record the result kept, and the sheet
    # transforms what comes, as Chrome's entry keeps the source's URL.
    server.serve("/doc.xml", "application/xml", _source(b"sheet.xsl"))
    server.serve("/sheet.xsl", "application/xml", _HTML_SHEET)
    server.serve("/start.html", "text/html", b"<!DOCTYPE html><title>start</title>")
    server.serve("/next.html", "text/html", b"<!DOCTYPE html><title>next</title>")
    parent = server.serve(
        "/parent.html", "text/html", b'<!DOCTYPE html><title>parent</title><iframe src="start.html"></iframe>'
    )
    with _open_page(session, parent) as page:
        assert page.evaluate(
            r"""(async () => {
              const f = document.querySelector('iframe');
              const until = async test => {
                for (let i = 0; i < 1000 && !test(); i++) await new Promise(resolve => setTimeout(resolve, 10));
              };
              const at = path => () => f.contentDocument && f.contentDocument.URL.endsWith(path) &&
                f.contentDocument.readyState == 'complete';
              const transformed = () => at('doc.xml')() && f.contentDocument.constructor.name == 'HTMLDocument';
              const state = () => {
                const n = f.contentWindow.navigation;
                return [history.length, n.entries().length, n.currentEntry.index];
              };
              await until(at('start.html'));
              f.contentWindow.location = 'doc.xml';
              await until(transformed);
              const result = state();
              f.contentWindow.location = 'next.html';
              await until(at('next.html'));
              const next = state();
              history.back();
              await until(transformed);
              return {result, next, back: state(), body: f.contentDocument.body.innerHTML,
                log: f.contentWindow.log};
            })()"""
        ) == {
            "result": [2, 2, 1],
            "next": [3, 3, 2],
            "back": [3, 3, 1],
            "body": '<p id="v">café</p>\n',
            "log": ["script:loading", "rs:interactive", "dcl", "rs:complete", "load", "pageshow:false"],
        }


# Chrome 157's deprecation banner, which it puts in a result unless the source prepared for XSLT's removal, as Chrome
# for Testing 157.0.8103.79 gave it in a tab of its own. Its text is the English of blink_strings.grd, the locale of every
# Persona, where Chrome for Testing gave the locale of its machine.
_BANNER_STYLE = (
    "background-color: #d9534f; color: white; padding: 12px 44px; font-size: 16px; font-weight: bold; text-align: "
    "center; font-family: sans-serif; line-height: normal; bottom: auto; width: auto; border: none;"
)
_BANNER_LINK = (
    '<a href="{href}" target="_blank" rel="noopener noreferrer" style="color: white; text-decoration: underline;">'
    "{text}</a>"
)
_BANNER_SHADOW = (
    "This site uses XSLT; that functionality is being "
    + _BANNER_LINK.format(
        href="https://chromestatus.com/feature/4709671889534976", text="removed from this browser very soon"
    )
    + ". When that happens, this page will likely no longer display correctly. You might be able to "
    + _BANNER_LINK.format(
        href="https://chromewebstore.google.com/search/XSLT%20Polyfill", text="install a browser extension"
    )
    + " that allows you to continue viewing it. Otherwise, you should contact the maintainer of the site for further "
    "information."
    '<label style="display: block; margin-top: 8px; font-size: 14px; font-weight: normal; cursor: pointer;">'
    '<input type="checkbox" style="vertical-align: middle; margin-right: 6px;">Never show this warning</label>'
    '<button type="button" style="position: absolute; top: 6px; right: 8px; background: transparent; border: none; '
    'color: inherit; font: inherit; font-size: 20px; line-height: 1; padding: 4px 8px; cursor: pointer;" '
    'aria-label="Close" title="Close" onclick="this.getRootNode().host.remove();">\u00d7</button>'
)
# A result whose script logs when a custom element's name comes into the document, and what its body starts with at
# DOMContentLoaded.
_BANNER_WATCH = (
    b"window.log=[];new MutationObserver(r=>{for(const m of r)for(const n of m.addedNodes)"
    b"if(n.nodeName.includes('-'))log.push('added:'+document.readyState)}).observe(document,{subtree:true,childList:true});"
    b"document.addEventListener('DOMContentLoaded',()=>log.push('dcl:'+(document.body ? (document.body.firstChild ? "
    b"document.body.firstChild.nodeName : 0) : 0)));addEventListener('load',()=>log.push('load'));"
)
_BANNER = r"""
const b = document.querySelector('xslt-warning-banner');
if (!b) return null;
const r = b.shadowRoot;
return {
  parent: b.parentNode.nodeName, index: [...b.parentNode.childNodes].indexOf(b), ns: b.namespaceURI,
  attrs: [...b.attributes].map(a => [a.name, a.value]), open: b.matches(':popover-open'), defined: b.matches(':defined'),
  constructor: b.constructor.name, clone: !!b.cloneNode(true).shadowRoot, log: window.log,
  shadow: r && [r.mode, r.clonable, r.serializable, r.delegatesFocus, r.slotAssignment, r.innerHTML],
};
"""


def test_a_result_gets_chromes_deprecation_banner_first_in_its_body_after_its_load(
    session: mitto.Session, server: _Server
):
    # A manual popover that shows at once, with an open shadow root that a clone takes, which says what Chrome says,
    # and whose close button removes it.
    url = server.serve("/doc.xml", "application/xml", _source(b"s.xsl", polyfill=False))
    server.serve(
        "/s.xsl",
        "application/xml",
        _sheet(
            b'<xsl:output method="html"/><xsl:template match="/"><html><head><script>'
            + _BANNER_WATCH
            + b"</script></head><body><p>v</p></body></html></xsl:template>"
        ),
    )
    with _open_page(session, url) as page:
        assert page.evaluate(f"(() => {{ {_BANNER} }})()") == {
            "parent": "BODY",
            "index": 0,
            "ns": "http://www.w3.org/1999/xhtml",
            "attrs": [["style", _BANNER_STYLE], ["popover", "manual"]],
            "open": True,
            "defined": False,
            "constructor": "HTMLElement",
            "clone": True,
            "log": ["dcl:P", "load", "added:complete"],
            "shadow": ["open", True, False, False, "named", _BANNER_SHADOW],
        }
        assert page.evaluate(
            "document.querySelector('xslt-warning-banner').shadowRoot.querySelector('button').click();"
            " [document.querySelector('xslt-warning-banner'), document.body.firstChild.nodeName]"
        ) == [None, "P"]


@pytest.mark.parametrize(
    ("output", "template", "parent"),
    [
        (b'<xsl:output method="xml"/>', b"<out><a/></out>", "out"),
        (b'<xsl:output method="text"/>', b"t", "body"),
        (b'<xsl:output method="html"/>', b"<html><head><title>t</title></head></html>", "BODY"),
    ],
    ids=["xml_document_element", "text_body", "html_parsed_body"],
)
def test_the_banner_goes_first_in_the_body_or_else_the_document_element(
    session: mitto.Session, server: _Server, output: bytes, template: bytes, parent: str
):
    url = server.serve("/doc.xml", "application/xml", _source(b"s.xsl", polyfill=False))
    server.serve(
        "/s.xsl", "application/xml", _sheet(output + b'<xsl:template match="/">' + template + b"</xsl:template>")
    )
    with _open_page(session, url) as page:
        assert page.evaluate(
            "const b = document.querySelector('xslt-warning-banner');"
            " [b.parentNode.nodeName, [...b.parentNode.childNodes].indexOf(b), b.matches(':popover-open')]"
        ) == [parent, 0, True]


@pytest.mark.parametrize(
    ("inner", "script", "banner"),
    [
        # An XHTML script with src as a child or a grandchild of the root says that the site has prepared.
        (b'<script xmlns="http://www.w3.org/1999/xhtml" src="p.js"/>', b"", False),
        (b'<k><script xmlns="http://www.w3.org/1999/xhtml" src="p.js"/></k>', b"", False),
        # Deeper, with no src, or of no namespace, it does not.
        (b'<k><l><script xmlns="http://www.w3.org/1999/xhtml" src="p.js"/></l></k>', b"", True),
        (b'<script xmlns="http://www.w3.org/1999/xhtml">1</script>', b"", True),
        (b'<script src="p.js"/>', b"", True),
        # Nor does a result whose window has a polyfill's createXSLTTransformModule that is neither undefined nor null.
        (b"", b"window.createXSLTTransformModule = 1;", False),
        (b"", b"window.createXSLTTransformModule = null;", True),
    ],
    ids=["child", "grandchild", "deeper", "no_src", "no_namespace", "polyfill_global", "null_global"],
)
def test_a_source_prepared_for_xslts_removal_gets_no_banner(
    session: mitto.Session, server: _Server, inner: bytes, script: bytes, banner: bool
):
    source = b'<?xml version="1.0"?>\n<?xml-stylesheet type="text/xsl" href="s.xsl"?>\n<r><i>x</i>' + inner + b"</r>"
    url = server.serve("/doc.xml", "application/xml", source)
    server.serve(
        "/s.xsl",
        "application/xml",
        _sheet(
            b'<xsl:output method="html"/><xsl:template match="/"><html><head><script>'
            + script
            + b"</script></head><body><p>v</p></body></html></xsl:template>"
        ),
    )
    with _open_page(session, url) as page:
        assert page.evaluate("!!document.querySelector('xslt-warning-banner')") is banner


_PLAIN_SHEET = _sheet(
    b'<xsl:output method="html"/><xsl:template match="/"><html><head></head><body><p>v</p></body></html></xsl:template>'
)
_CAP_TEXT = (
    "This CAP alert uses technology called XSLT; that functionality is being removed from this browser. When that "
    "happens, this alert will be shown as raw XML data. You might be able to install a browser extension that allows "
    "you to continue viewing it. See alert-hub for more details.Never show this warning\u00d7"
)
_CAP_LINKS = [
    "https://chromestatus.com/feature/4709671889534976",
    "https://chromewebstore.google.com/search/XSLT%20Polyfill",
    "https://www.alert-hub.org/chrome-xsl-deprecation",
]
_CAP_NODES = ["#text", "A", "#text", "A", "#text", "#text", "#text", "A", "#text", "LABEL", "BUTTON"]
_SITE_NODES = ["#text", "A", "#text", "A", "#text", "LABEL", "BUTTON"]


@pytest.mark.parametrize(
    ("root", "cap"),
    [
        (b'<alert xmlns="urn:oasis:names:tc:emergency:cap:1.2"><i>x</i></alert>', True),
        (b'<alert xmlns="urn:oasis:names:tc:emergency:cap"><i>x</i></alert>', True),
        # A CAP alert's source is not looked through for a polyfill's script.
        (
            b'<alert xmlns="urn:oasis:names:tc:emergency:cap:1.2"><script xmlns="http://www.w3.org/1999/xhtml"'
            b' src="p.js"/></alert>',
            True,
        ),
        (b'<alert xmlns="urn:oasis:names:tc:emergency:capx"><i>x</i></alert>', False),
        (b'<warning xmlns="urn:oasis:names:tc:emergency:cap:1.2"><i>x</i></warning>', False),
        (b"<alert><i>x</i></alert>", False),
    ],
    ids=["cap_1_2", "cap", "cap_with_script", "other_namespace", "other_name", "no_namespace"],
)
def test_a_cap_alerts_result_gets_the_banner_of_a_cap_alert(
    session: mitto.Session, server: _Server, root: bytes, cap: bool
):
    # The root element of the source, which the parser never reached, is an alert of the Common Alerting Protocol's
    # namespace: Chrome's text for one, with a sentence that links to alert-hub.
    source = b'<?xml version="1.0"?>\n<?xml-stylesheet type="text/xsl" href="s.xsl"?>\n' + root
    url = server.serve("/doc.xml", "application/xml", source)
    server.serve("/s.xsl", "application/xml", _PLAIN_SHEET)
    with _open_page(session, url) as page:
        banner = page.evaluate(
            "const r = document.querySelector('xslt-warning-banner').shadowRoot;"
            " ({nodes: [...r.childNodes].map(n => n.nodeName), links: [...r.querySelectorAll('a')].map(a => a.href),"
            " text: r.textContent})"
        )
    if cap:
        assert banner == {"nodes": _CAP_NODES, "links": _CAP_LINKS, "text": _CAP_TEXT}
    else:
        assert banner["nodes"] == _SITE_NODES
        assert banner["links"] == _CAP_LINKS[:2]
        assert banner["text"].startswith("This site uses XSLT;")


@pytest.mark.parametrize(
    "unset", ["button.onclick = null;", "button.removeAttribute('onclick');"], ids=["handler", "attribute"]
)
def test_the_banners_close_button_removes_it_without_its_onclick(session: mitto.Session, server: _Server, unset: str):
    # Its own listener removes it for any click, as Blink's BannerCloseListener does.
    url = server.serve("/doc.xml", "application/xml", _source(b"s.xsl", polyfill=False))
    server.serve("/s.xsl", "application/xml", _PLAIN_SHEET)
    with _open_page(session, url) as page:
        assert (
            page.evaluate(
                "const b = document.querySelector('xslt-warning-banner');"
                " const button = b.shadowRoot.querySelector('button');"
                f" {unset} button.click(); b.isConnected"
            )
            is False
        )


def test_a_clone_of_the_banner_closes_by_its_onclick_alone(session: mitto.Session, server: _Server):
    # A clone keeps the attribute, and not the listener.
    url = server.serve("/doc.xml", "application/xml", _source(b"s.xsl", polyfill=False))
    server.serve("/s.xsl", "application/xml", _PLAIN_SHEET)
    with _open_page(session, url) as page:
        assert page.evaluate(
            "const b = document.querySelector('xslt-warning-banner');"
            " const clone = b.cloneNode(true); document.body.append(clone);"
            " const button = clone.shadowRoot.querySelector('button'); button.click();"
            " const removed = !clone.isConnected; document.body.append(clone);"
            " button.onclick = null; button.click();"
            " [removed, clone.isConnected, b.isConnected]"
        ) == [True, True, True]


_INSERTS_ITS_STYLESHEET = (
    b'<script xmlns="http://www.w3.org/1999/xhtml">document.insertBefore(document.createProcessingInstruction('
    b'"xml-stylesheet", \'type="text/xsl" href="s.xsl"\'), document.documentElement)</script>'
)


_REPLACES_ITS_ROOT = (
    b'<script xmlns="http://www.w3.org/1999/xhtml">const r = document.createElementNS("%s", "'
    b'alert"); document.replaceChild(r, document.documentElement); document.insertBefore('
    b'document.createProcessingInstruction("xml-stylesheet", \'type="text/xsl" href="s.xsl"\'), r)</script>'
)


@pytest.mark.parametrize(
    ("root", "cap", "requests"),
    [
        (
            b'<alert xmlns="urn:oasis:names:tc:emergency:cap:1.2">' + _INSERTS_ITS_STYLESHEET + b"</alert>",
            True,
            ["/doc.xml", "/s.xsl"],
        ),
        # The parse went on, so the script with src ran, and with no transform source nothing is looked through.
        (
            b"<r>" + _INSERTS_ITS_STYLESHEET + b'<script xmlns="http://www.w3.org/1999/xhtml" src="p.js"/></r>',
            False,
            ["/doc.xml", "/s.xsl", "/p.js"],
        ),
        # A document whose parser met a CAP alert stays one when a script takes that root away, and one whose
        # transform reads a CAP alert's root becomes one.
        (
            b'<alert xmlns="urn:oasis:names:tc:emergency:cap:1.2">' + _REPLACES_ITS_ROOT % b"urn:x" + b"</alert>",
            True,
            ["/doc.xml", "/s.xsl"],
        ),
        (
            b"<r>" + _REPLACES_ITS_ROOT % b"urn:oasis:names:tc:emergency:cap:1.2" + b"</r>",
            True,
            ["/doc.xml", "/s.xsl"],
        ),
    ],
    ids=["cap", "other", "cap_replaced", "replaced_by_cap"],
)
def test_a_stylesheet_that_a_script_inserts_gets_the_banner_of_the_tree_that_it_transforms(
    session: mitto.Session, server: _Server, root: bytes, cap: bool, requests: list[str]
):
    # The document's markup, parsed again, is what the transform reads, and a CAP alert's root there gives its banner.
    url = server.serve("/doc.xml", "application/xml", b'<?xml version="1.0"?>\n' + root)
    server.serve("/s.xsl", "application/xml", _PLAIN_SHEET)
    server.serve("/p.js", "text/javascript", b"")
    with _open_page(session, url) as page:
        assert page.evaluate(
            "const r = document.querySelector('xslt-warning-banner').shadowRoot;"
            " [document.documentElement.nodeName, r.textContent.includes('CAP'), r.querySelectorAll('a').length]"
        ) == ["HTML", cap, 3 if cap else 2]
    assert set(server.hits) - {"/favicon.ico"} == set(requests)


def test_a_result_that_takes_its_frame_away_as_it_loads_reads_nothing_of_its_window(
    session: mitto.Session, server: _Server
):
    # Chrome 157's renderer crashes here. The Page goes on as Blink's code does: a window that its frame left has no
    # script state, so its createXSLTTransformModule is not read, and its document is not fully active, so the banner
    # goes in and does not show.
    server.serve("/doc.xml", "application/xml", _source(b"s.xsl", polyfill=False))
    server.serve(
        "/s.xsl",
        "application/xml",
        _sheet(
            b'<xsl:output method="html"/><xsl:template match="/"><html><head><script>'
            b"Object.defineProperty(window, 'createXSLTTransformModule', {get() { parent.getterCalled = true; }});"
            b"addEventListener('load', () => { parent.resultDocument = document; frameElement.remove(); });"
            b"</script></head><body><p>v</p></body></html></xsl:template>"
        ),
    )
    parent = server.serve("/frame.html", "text/html", b'<!DOCTYPE html><iframe src="doc.xml"></iframe>')
    with _open_page(session, parent) as page:
        assert page.evaluate(
            r"""(async () => {
              while (!window.resultDocument) await new Promise(resolve => setTimeout(resolve, 10));
              await new Promise(resolve => setTimeout(resolve, 100));
              const b = resultDocument.querySelector('xslt-warning-banner');
              return [document.querySelectorAll('iframe').length, !!window.getterCalled, b.parentNode.nodeName,
                b.matches(':popover-open')];
            })()""",
            timeout=_TIMEOUT_SECONDS,
        ) == [0, False, "BODY", False]


def test_the_banner_goes_in_once_the_commit_returns_before_a_script_that_the_parser_waits_for(
    session: mitto.Session, server: _Server
):
    # The parse waits for the script of the result's head, so the banner goes first in the document's element, and
    # the polyfill's createXSLTTransformModule that the script then defines comes too late.
    url = server.serve("/doc.xml", "application/xml", _source(b"s.xsl", polyfill=False))
    server.serve(
        "/s.xsl",
        "application/xml",
        _sheet(
            b'<xsl:output method="html"/><xsl:template match="/"><html><head><script src="g.js"></script></head>'
            b"<body><p>v</p></body></html></xsl:template>"
        ),
    )
    server.serve("/g.js", "text/javascript", b"window.createXSLTTransformModule = 1;")
    server.delays["/g.js"] = 0.5
    with _open_page(session, url) as page:
        assert page.evaluate(
            "const b = document.querySelector('xslt-warning-banner');"
            " [b.parentNode.nodeName, [...b.parentNode.childNodes].indexOf(b), b.matches(':popover-open'),"
            " window.createXSLTTransformModule]"
        ) == ["HTML", 0, True, 1]


def test_a_banner_whose_frame_goes_as_it_shows_does_not_show(session: mitto.Session, server: _Server):
    # A listener of its beforetoggle takes the result's frame away: the document is no longer fully active once the
    # event has run, so the banner stays hidden.
    server.serve("/doc.xml", "application/xml", _source(b"s.xsl", polyfill=False))
    server.serve(
        "/s.xsl",
        "application/xml",
        _sheet(
            b'<xsl:output method="html"/><xsl:template match="/"><html><head><script>'
            b"document.addEventListener('beforetoggle', () => { parent.toggled = (parent.toggled || 0) + 1;"
            b" parent.resultDocument = document; frameElement.remove(); }, true);"
            b"</script></head><body><p>v</p></body></html></xsl:template>"
        ),
    )
    parent = server.serve("/frame.html", "text/html", b'<!DOCTYPE html><iframe src="doc.xml"></iframe>')
    with _open_page(session, parent) as page:
        assert page.evaluate(
            r"""(async () => {
              while (!window.resultDocument) await new Promise(resolve => setTimeout(resolve, 10));
              await new Promise(resolve => setTimeout(resolve, 100));
              const b = resultDocument.querySelector('xslt-warning-banner');
              return [toggled, document.querySelectorAll('iframe').length, !!b, b.matches(':popover-open')];
            })()""",
            timeout=_TIMEOUT_SECONDS,
        ) == [1, 0, True, False]
