"""Tests of the notices that ports keep of their upstream files, and of the script that records and writes them.

CI has no checkout of Chromium, so the ports are checked against tools/upstream_notices.json, which the script reads
from one at the Engine Release.
"""

import re
import time
from pathlib import Path, PurePosixPath

import pytest

from tools import upstream_notices
from tools.upstream_notices import Notice, NoticeError, Record
from tools.workspace import upstream

CHROMIUM_LICENCE = (
    "Use of this source code is governed by a BSD-style license that can be",
    "found in the LICENSE file of Chromium's source tree.",
)

CHROMIUM_FILE = (
    "// Copyright 2014 The Chromium Authors\n"
    "// Use of this source code is governed by a BSD-style license that can be\n"
    "// found in the LICENSE file.\n"
    "\n"
    "#include <string>\n"
)

BSD_FILE = """/*
 * Copyright (C) 2010 Google Inc. All rights reserved.
 * Copyright (C) 2011 Apple Inc.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES ARE DISCLAIMED, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "a.h"
"""

BSD = Notice(
    ("Copyright (C) 2010 Google Inc. All rights reserved.", "Copyright (C) 2011 Apple Inc."),
    (
        "Redistribution and use in source and binary forms, with or without",
        "modification, are permitted provided that the following conditions",
        "are met:",
        "1. Redistributions of source code must retain the above copyright",
        "   notice, this list of conditions and the following disclaimer.",
        "",
        "THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS ``AS IS'' AND ANY",
        "EXPRESS OR IMPLIED WARRANTIES ARE DISCLAIMED, EVEN IF ADVISED OF THE",
        "POSSIBILITY OF SUCH DAMAGE.",
    ),
)

LGPL_FILE = """/*
    Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
              (C) 2001 Dirk Mueller (mueller@kde.org)

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Library General Public
    License as published by the Free Software Foundation; either
    version 2 of the License, or (at your option) any later version.

    You should have received a copy of the GNU Library General Public License
    along with this library; see the file COPYING.LIB.  If not, write to
    the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
    Boston, MA 02110-1301, USA.
*/
"""

LGPL = Notice(
    ("Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)", "          (C) 2001 Dirk Mueller (mueller@kde.org)"),
    (
        "This library is free software; you can redistribute it and/or",
        "modify it under the terms of the GNU Library General Public",
        "License as published by the Free Software Foundation; either",
        "version 2 of the License, or (at your option) any later version.",
        "",
        "You should have received a copy of the GNU Library General Public License",
        "along with this library; see the file COPYING.LIB.  If not, write to",
        "the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,",
        "Boston, MA 02110-1301, USA.",
    ),
)


def chromium(year: int) -> Notice:
    return Notice((f"Copyright {year} The Chromium Authors",), CHROMIUM_LICENCE)


def port(path: str, *names: str) -> upstream.PortFile:
    return upstream.PortFile(path=PurePosixPath(path), says_ported=False, upstream=names, malformed=())


def line_comments(*lines: str) -> str:
    return "".join(f"// {line}".rstrip() + "\n" for line in lines)


# A licence that ends as no known one does, as a block comment may hold it.
UNENDED_FILE = (
    "/*\n"
    " * Copyright (c) 2004 Someone\n"
    " *\n"
    " * Permission to use, copy, modify, and distribute this software for any\n"
    " * purpose with or without fee is hereby granted.\n"
    " */\n"
    "\n"
    "#include <a>\n"
)


# The repository.


def test_every_port_holds_the_notices_of_its_upstream_files() -> None:
    record = upstream_notices.parse_record(upstream_notices.RECORD.read_text(encoding="utf-8"))

    assert upstream_notices.problems(record, upstream.port_files()) == []


def test_the_record_was_read_at_a_build_of_the_engine_release() -> None:
    # A patch run moves the Engine Release to a later build of its branch without a checkout, and the diffs of the
    # upstream files that it reviews show any notice that the build changed.
    record = upstream_notices.parse_record(upstream_notices.RECORD.read_text(encoding="utf-8"))
    engine_release = upstream_notices.CHROMIUM_TAG.read_text(encoding="utf-8").strip()

    assert record.chromium.split(".")[:3] == engine_release.split(".")[:3]


def test_the_record_is_as_the_script_writes_it() -> None:
    text = upstream_notices.RECORD.read_text(encoding="utf-8")

    assert upstream_notices.render_record(upstream_notices.parse_record(text)) == text


def test_the_record_holds_each_licence_that_a_notice_names_and_no_other() -> None:
    record = upstream_notices.parse_record(upstream_notices.RECORD.read_text(encoding="utf-8"))
    ports = upstream_notices.sources(upstream.port_files())
    found = [notice for notices in record.notices.values() for notice in notices]
    for path in ports:
        found += upstream_notices.notices_in((upstream.REPO / path).read_text(encoding="utf-8"), path.suffix)

    named = {file for notice in found for file in upstream_notices.named_licence_files(notice.text)}

    assert sorted(record.licences) == sorted(named)


# Reading notices.


def test_chromium_notice_in_line_comments() -> None:
    notices = upstream_notices.notices_in(CHROMIUM_FILE, ".cc")

    assert notices == (
        Notice(
            ("Copyright 2014 The Chromium Authors",),
            ("Use of this source code is governed by a BSD-style license that can be", "found in the LICENSE file."),
        ),
    )


def test_a_notice_ends_before_the_start_of_a_block_comment_on_its_line() -> None:
    file = CHROMIUM_FILE.replace("LICENSE file.\n", "LICENSE file./*\n")

    assert upstream_notices.notices_in(file, ".cc") == upstream_notices.notices_in(CHROMIUM_FILE, ".cc")


def test_notice_in_a_block_comment_drops_the_stars() -> None:
    assert upstream_notices.notices_in(BSD_FILE, ".h") == (BSD,)


def test_notice_in_an_indented_block_comment_keeps_the_indent_within_it() -> None:
    assert upstream_notices.notices_in(LGPL_FILE, ".h") == (LGPL,)


def test_two_notices_one_after_the_other() -> None:
    text = LGPL_FILE + "\n" + BSD_FILE

    assert upstream_notices.notices_in(text, ".cc") == (LGPL, BSD)


def test_a_description_after_the_notice_is_not_part_of_it() -> None:
    text = CHROMIUM_FILE.replace("\n\n", "\n//\n// What this file does.\n\n", 1)

    assert upstream_notices.notices_in(text, ".cc") == upstream_notices.notices_in(CHROMIUM_FILE, ".cc")


def test_chromium_notice_on_the_line_of_its_copyright() -> None:
    text = (
        "// Copyright 2024 The Chromium Authors Use of this source code is governed by a\n"
        "// BSD-style license that can be found in the LICENSE file.\n"
    )

    assert upstream_notices.notices_in(text, ".h") == (
        Notice(
            ("Copyright 2024 The Chromium Authors",),
            ("Use of this source code is governed by a", "BSD-style license that can be found in the LICENSE file."),
        ),
    )


def test_a_choice_of_licences_ends_with_the_last_of_them() -> None:
    text = (
        "/*\n"
        " * Copyright (C) 2009 Google Inc. All rights reserved.\n"
        " *\n"
        " * This library is free software; you can redistribute it and/or\n"
        " * modify it under the terms of the GNU Lesser General Public\n"
        " * Boston, MA 02110-1301 USA\n"
        " *\n"
        " * Alternatively, the contents of this file may be used under the terms\n"
        " * of either the Mozilla Public License Version 1.1 or the GPL. If you do\n"
        " * not delete the provisions above, a recipient may use your version of\n"
        " * this file under any of the LGPL, the MPL or the GPL.\n"
        " */\n"
    )

    (notice,) = upstream_notices.notices_in(text, ".cc")

    assert notice.text[0] == "This library is free software; you can redistribute it and/or"
    assert notice.text[-1] == "this file under any of the LGPL, the MPL or the GPL."


def test_a_special_exception_goes_on_with_its_licence() -> None:
    text = (
        "// Copyright (C) 2002-2015, 2018-2021 Free Software Foundation, Inc.\n"
        "\n"
        "// This program is free software: you can redistribute it and/or modify\n"
        "// along with this program.  If not, see <https://www.gnu.org/licenses/>.\n"
        "\n"
        "// As a special exception, you may create a larger work that contains\n"
        "// Bison output files to be licensed under the GNU General Public\n"
        "// License without this special exception.\n"
        "\n"
        "// This special exception was added by the Free Software Foundation in\n"
        "// version 2.2 of Bison.\n"
        "\n"
        "// DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual.\n"
    )

    (notice,) = upstream_notices.notices_in(text, ".cc")

    assert notice.text[-1] == "version 2.2 of Bison."


def test_a_restriction_after_a_licence_goes_on_with_it() -> None:
    text = (
        "/**\n"
        " * Copyright (C) 2001-2002 Thomas Broyer, Charlie Bozeman and Daniel Veillard.\n"
        " *\n"
        " * Permission is hereby granted, free of charge, to any person obtaining a copy\n"
        " * NECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.\n"
        " *\n"
        " * Except as contained in this notice, the name of the authors shall not\n"
        " * ings in this Software without prior written authorization from him.\n"
        " */\n"
    )

    (notice,) = upstream_notices.notices_in(text, ".cc")

    assert notice.text[-1] == "ings in this Software without prior written authorization from him."


def test_portions_are_copyright_starts_a_notice_of_their_own() -> None:
    text = LGPL_FILE.replace(
        "*/\n",
        "\n    Portions are Copyright (C) 2002 Netscape Communications Corporation.\n"
        "    Other contributors: David Baron <dbaron@dbaron.org>\n\n"
        "    This library is free software; you can redistribute it and/or\n"
        "    Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301 USA\n"
        "*/\n",
    )

    notices = upstream_notices.notices_in(text, ".cc")

    assert notices[0] == LGPL
    assert notices[1].lines == (
        "Portions are Copyright (C) 2002 Netscape Communications Corporation.",
        "Other contributors: David Baron <dbaron@dbaron.org>",
    )


def test_a_paragraph_of_the_port_that_names_a_copyright_is_not_part_of_a_notice() -> None:
    text = (
        "// Copyright 2014 The Chromium Authors\n"
        "// Use of this source code is governed by a BSD-style license that can be\n"
        "// found in the LICENSE file.\n"
        "//\n"
        "// The hash below is rapidhash, Copyright 2024 Nicolas De Carli, under its\n"
        "// own license.\n"
    )

    (notice,) = upstream_notices.notices_in(text, ".cc")

    assert notice.text[-1] == "found in the LICENSE file."


def test_notice_of_a_json_file() -> None:
    assert upstream_notices.notices_in(CHROMIUM_FILE.replace("#include <string>", "[]"), ".json") == (
        upstream_notices.notices_in(CHROMIUM_FILE, ".cc")
    )


GRD_FILE = """<?xml version="1.0" encoding="UTF-8"?>

<!-- What the strings are for. -->

<!-- Some of these strings were taken from elsewhere, so we include the original license
below:

/*
 * Copyright (C) 2007 Apple Inc.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES ARE DISCLAIMED, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
-->

<grit>
  <messages>
    <message name="IDS_A">A</message>
<!--
# ***** BEGIN LICENSE BLOCK *****
# Version: MPL 1.1/GPL 2.0/LGPL 2.1
#
# The contents of this file are subject to the Mozilla Public License Version
# 1.1 (the "License").
#
# Portions created by the Initial Developer are Copyright (C) 2001
# the Initial Developer. All Rights Reserved.
#
# ***** END LICENSE BLOCK *****
-->
    <message name="IDS_B">B</message>
  </messages>
</grit>
"""


def test_notices_of_a_grit_file_are_in_any_of_its_comments() -> None:
    notices = upstream_notices.notices_in(GRD_FILE, ".grd")

    assert [notice.lines for notice in notices] == [
        ("Copyright (C) 2007 Apple Inc.  All rights reserved.",),
        ("***** BEGIN LICENSE BLOCK *****", "Version: MPL 1.1/GPL 2.0/LGPL 2.1"),
    ]
    assert notices[0].text == BSD.text
    assert notices[1].text[0] == "The contents of this file are subject to the Mozilla Public License Version"
    assert notices[1].text[-1] == "***** END LICENSE BLOCK *****"


def test_a_licence_block_reads_back_from_a_port() -> None:
    block = upstream_notices.notices_in(GRD_FILE, ".grd")[1]

    written = upstream_notices.with_notices("// What this file does.\n", ".cc", [block])

    assert upstream_notices.notices_in(written, ".cc") == (block,)


MARKDOWN_FILE = """# Extended attributes

Derived from: a page. Licensed under BSD:

*** aside
BSD License
Copyright (C) 2009 Apple Inc. All rights reserved.

Redistribution and use in source and binary forms, with or without modification, are permitted provided that the \
following conditions are met:

THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS “AS IS” AND ANY EXPRESS OR IMPLIED WARRANTIES ARE \
DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS BE LIABLE FOR ANY DAMAGES, EVEN IF ADVISED OF THE \
POSSIBILITY OF SUCH DAMAGE.
***
"""


def test_notice_of_a_markdown_file_is_anywhere_in_it() -> None:
    (notice,) = upstream_notices.notices_in(MARKDOWN_FILE, ".md")

    assert notice.lines == ("Copyright (C) 2009 Apple Inc. All rights reserved.",)
    assert len(notice.text) == 3
    assert notice.text[-1].endswith("EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.")


def test_a_notice_of_a_markdown_file_wraps_in_a_port_and_reads_back() -> None:
    (notice,) = upstream_notices.notices_in(MARKDOWN_FILE, ".md")

    written = upstream_notices.with_notices('"""What this module does."""\n', ".py", [notice])

    assert max(len(line) for line in written.splitlines()) <= 80
    (back,) = upstream_notices.notices_in(written, ".py")
    assert back.lines == notice.lines
    assert " ".join(back.text).split() == " ".join(notice.text).split()


TITLED = Notice(("rapidhash - Very fast hashing.", "Copyright (C) 2024 Nicolas De Carli"), BSD.text)
THEMED = Notice(
    ("This file is part of the theme implementation.", "", "Copyright (C) 2005 Apple Computer, Inc."), BSD.text
)


@pytest.mark.parametrize("titled", [TITLED, THEMED], ids=["title line", "title paragraph"])
def test_a_notice_after_another_may_start_with_a_title(titled: Notice) -> None:
    text = line_comments(*chromium(2014).lines, *CHROMIUM_LICENCE, "", *titled.lines, "", *titled.text, "", "What.")
    text += "\n#include <a>\n"

    assert upstream_notices.notices_in(text, ".cc") == (chromium(2014), titled)

    written = upstream_notices.with_notices(text, ".cc", [chromium(2015), titled])

    assert written.count(titled.lines[0]) == 1
    both = Notice((*chromium(2014).lines, *chromium(2015).lines), CHROMIUM_LICENCE)
    assert upstream_notices.notices_in(written, ".cc") == (both, titled)


def test_notice_of_a_python_file_after_its_shebang() -> None:
    text = (
        "#!/usr/bin/env python3\n"
        "# Copyright 2020 The Chromium Authors\n"
        "# Use of this source code is governed by a BSD-style license that can be\n"
        "# found in the LICENSE file.\n"
        '"""A script."""\n'
    )

    (notice,) = upstream_notices.notices_in(text, ".py")

    assert notice.lines == ("Copyright 2020 The Chromium Authors",)


def test_copyright_lines_without_a_licence_are_an_error() -> None:
    with pytest.raises(NoticeError, match="without a licence"):
        upstream_notices.notices_in("// Copyright 2020 Someone\n//\n// A description.\n", ".h")


def test_icu_s_notice_stands_between_two_copyrights_under_one_licence() -> None:
    text = (
        "// © 2016 and later: Unicode, Inc. and others.\n"
        "// License & terms of use: http://www.unicode.org/copyright.html\n"
        "/*\n"
        "********************************************************************************\n"
        "*   Copyright (C) 2005-2015, International Business Machines\n"
        "*   Corporation and others.  All Rights Reserved.\n"
        "********************************************************************************\n"
        "*\n"
        "* File WINTZ.CPP\n"
        "*/\n\nint a;\n"
    )
    terms = ("License & terms of use: http://www.unicode.org/copyright.html",)
    ibm = ("Copyright (C) 2005-2015, International Business Machines", "Corporation and others.  All Rights Reserved.")

    notices = upstream_notices.notices_in(text, ".cpp")
    written = upstream_notices.with_notices('"""A port."""\n', ".py", notices)

    assert notices == (Notice(("© 2016 and later: Unicode, Inc. and others.",), terms), Notice(ibm, terms))
    assert written == (
        "# © 2016 and later: Unicode, Inc. and others.\n"
        "# Copyright (C) 2005-2015, International Business Machines\n"
        "# Corporation and others.  All Rights Reserved.\n"
        "#\n"
        "# License & terms of use: http://www.unicode.org/copyright.html\n"
        '\n"""A port."""\n'
    )


def test_copyright_lines_need_a_licence_unless_they_are_the_second_under_icu_s() -> None:
    with pytest.raises(NoticeError, match="line 5: copyright lines without a licence"):
        upstream_notices.notices_in(CHROMIUM_FILE.partition("\n\n")[0] + "\n\n// Copyright 2020 Someone\n", ".h")
    icu = (
        "// © 2016 and later: Unicode, Inc. and others.\n"
        "// License & terms of use: http://www.unicode.org/copyright.html\n\n"
        "// Copyright (C) 2005-2015, International Business Machines\n\n"
    )
    with pytest.raises(NoticeError, match="line 6: copyright lines without a licence"):
        upstream_notices.notices_in(icu + "// Copyright 2020 Someone\n", ".h")
    with pytest.raises(NoticeError, match="line 4: copyright lines without a licence"):
        upstream_notices.notices_in(icu.rstrip() + "\n//\n// SPDX-License-Identifier: MIT\n", ".h")
    with pytest.raises(NoticeError, match="line 5: copyright lines without a licence"):
        upstream_notices.notices_in(icu.replace("// Copyright", "// SPDX-License-Identifier: MIT\n// Copyright"), ".h")


def test_a_later_comment_s_licence_is_not_that_of_the_copyright_lines_under_icu_s() -> None:
    icu = (
        "// © 2016 and later: Unicode, Inc. and others.\n"
        "// License & terms of use: http://www.unicode.org/copyright.html\n\n"
        "// Copyright (C) 2005-2015, International Business Machines\n\n"
    )
    terms = ("License & terms of use: http://www.unicode.org/copyright.html",)

    _, ibm, last = upstream_notices.notices_in(icu + CHROMIUM_FILE, ".h")

    assert ibm == Notice(("Copyright (C) 2005-2015, International Business Machines",), terms)
    assert last.lines == ("Copyright 2014 The Chromium Authors",)


def test_a_licence_after_another_goes_on_to_the_end_of_its_comment() -> None:
    terms = "License & terms of use: http://www.unicode.org/copyright.html"
    apache = "Licensed under the Apache License, Version 2.0"

    (notice,) = upstream_notices.notices_in(f"/* Copyright 2020 Someone\n * {terms}\n *\n * {apache}\n */\n", ".h")

    assert notice.text == (terms, "", apache)
    for following in ("", f"\n{CHROMIUM_FILE}"):
        with pytest.raises(NoticeError, match="line 4: a licence whose text does not end"):
            upstream_notices.notices_in(f"// Copyright 2020 Someone\n// {terms}\n//\n// {apache}\n{following}", ".h")


def test_a_licence_in_a_comment_of_its_own_is_not_the_one_before_it() -> None:
    apache = "Licensed under the Apache License, Version 2.0"
    chromium_s = CHROMIUM_FILE.partition("\n\n")[0]
    comments = f"{chromium_s}\n/* {apache} */\n"

    first = upstream_notices.notices_in(chromium_s, ".h")

    assert upstream_notices.notices_in(comments, ".h") == first
    assert upstream_notices.other_notices(comments, ".h", OWN) == (*first, Notice((), (apache,)))


def test_an_exception_in_a_comment_of_its_own_belongs_to_the_licence_before_it() -> None:
    exception = "As a special exception, you may link this code with other modules."
    chromium_s = CHROMIUM_FILE.partition("\n\n")[0]

    (notice,) = upstream_notices.notices_in(f"{chromium_s}\n/* {exception} */\n", ".h")

    assert notice.text[-1] == exception
    with pytest.raises(NoticeError, match="a licence whose text does not end"):
        upstream_notices.notices_in(f"{chromium_s}\n\n// {exception}\n", ".h")


def test_a_comment_for_a_documentation_tool_holds_a_notice() -> None:
    apache = "Licensed under the Apache License, Version 2.0"

    (notice,) = upstream_notices.notices_in(f"/*! Copyright 2025 Someone\n * {apache}\n */\n", ".h")

    assert notice.lines == ("Copyright 2025 Someone",)


def test_a_file_of_another_kind_holds_no_notice() -> None:
    assert upstream_notices.notices_in("# Copyright 2020 The Chromium Authors\n", ".json5x") == ()


# Reading the notices of other holders anywhere in a source file.

OWN = re.compile(r"The Chromium Authors|the V8 project authors", re.IGNORECASE)

MIT_TEXT = (
    "Permission is hereby granted, free of charge, to any person obtaining a copy",
    "of this software, to deal in the Software without restriction.",
    "",
    'THE SOFTWARE IS PROVIDED "AS IS". IN NO EVENT SHALL THE AUTHORS BE LIABLE, ARISING FROM, OUT OF OR IN',
    "CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.",
)


V8_OWN = Notice(("Copyright 2026 the V8 project authors. All rights reserved.",), CHROMIUM_LICENCE)


def test_a_notice_of_another_holder_is_read_after_the_file_s_own() -> None:
    text = (
        line_comments(*V8_OWN.lines, *V8_OWN.text)
        + "\n"
        + line_comments("Adapted from xsum.c.", "", "Copyright 2015 Radford M. Neal", "", *MIT_TEXT)
        + "\n#include <a>\n"
    )

    assert upstream_notices.other_notices(text, ".cc", OWN) == (
        V8_OWN,
        Notice(("Adapted from xsum.c.", "", "Copyright 2015 Radford M. Neal"), MIT_TEXT),
    )


def test_an_own_holder_s_notice_is_read_under_any_licence_for_the_caller_to_judge() -> None:
    text = line_comments("Copyright 2026 the V8 project authors. All rights reserved.", "", *MIT_TEXT) + "int a;\n"

    assert upstream_notices.other_notices(text, ".cc", OWN) == (
        Notice(("Copyright 2026 the V8 project authors. All rights reserved.",), MIT_TEXT),
    )


def test_a_licence_with_no_copyright_line_in_its_comment_is_a_notice() -> None:
    text = (
        line_comments(*V8_OWN.lines, *V8_OWN.text)
        + "\n"
        + line_comments("Based on the code of a project.", "", *MIT_TEXT)
        + "\nint a;\n"
    )

    assert upstream_notices.other_notices(text, ".cc", OWN) == (
        V8_OWN,
        Notice(("Based on the code of a project.",), MIT_TEXT),
    )


def test_a_licence_paragraphs_below_a_notice_in_one_comment_is_one_too() -> None:
    text = line_comments(*V8_OWN.lines, *V8_OWN.text, "", "Adapted from a project.", *MIT_TEXT) + "int a;\n"

    assert upstream_notices.other_notices(text, ".cc", OWN) == (V8_OWN, Notice(("Adapted from a project.",), MIT_TEXT))


def test_a_line_that_leads_to_a_licence_below_a_copyright_line_is_one_of_its_lines() -> None:
    text = line_comments("This code is licensed under the terms below.", "", "Copyright 2015 Someone", "", *MIT_TEXT)

    assert upstream_notices.other_notices(text + "int a;\n", ".cc", OWN) == (
        Notice(("This code is licensed under the terms below.", "", "Copyright 2015 Someone"), MIT_TEXT),
    )


def test_a_long_comment_reads_in_linear_time() -> None:
    text = line_comments(*V8_OWN.lines, *V8_OWN.text, *(["A line of a long description."] * 20000)) + "int a;\n"

    started = time.monotonic()
    assert upstream_notices.other_notices(text, ".cc", OWN) == (V8_OWN,)
    assert time.monotonic() - started < 2


def test_a_copyright_line_within_its_own_licence_s_lines_starts_no_notice() -> None:
    text = line_comments(CHROMIUM_LICENCE[0], V8_OWN.lines[0], "found in the LICENSE file.") + "\n#if A\n"

    assert upstream_notices.other_notices(text, ".cc", OWN) == ()


def test_a_notice_further_down_is_read_up_to_the_code_after_it() -> None:
    text = (
        line_comments("Copyright 2012 The Chromium Authors", *CHROMIUM_LICENCE)
        + "\nnamespace {\n// Based on ucnv_err.c.\n\n"
        + line_comments("Copyright (c) 1995-2006 IBM Corporation", "and others", "", "All rights reserved.", "")
        + "\n"
        + line_comments(*MIT_TEXT)
        + "\nint f();\n"
    )

    assert upstream_notices.other_notices(text, ".cc", OWN) == (
        chromium(2012),
        Notice(("Copyright (c) 1995-2006 IBM Corporation", "and others", "", "All rights reserved."), MIT_TEXT),
    )


def test_an_own_copyright_line_with_no_licence_after_it_starts_no_notice() -> None:
    text = (
        line_comments("Copyright 2022 The Chromium Authors", *CHROMIUM_LICENCE)
        + "\n"
        + line_comments(
            "Slightly adapted for inclusion in V8.", "Copyright 2025 the V8 project authors. All rights reserved."
        )
        + "\nint a; // (c) a case of the switch below\n"
        + line_comments("Cases:", "(a) one", "(c) the other")
        + "\nint b;\n"
    )

    assert upstream_notices.other_notices(text, ".cc", OWN) == (
        Notice(("Copyright 2022 The Chromium Authors",), CHROMIUM_LICENCE),
    )


def test_copyright_lines_of_another_holder_need_a_licence_before_the_code() -> None:
    text = line_comments("Copyright 2009 Someone") + "\nint a;\n" + line_comments(*MIT_TEXT)

    with pytest.raises(NoticeError, match="without a licence"):
        upstream_notices.other_notices(text, ".cc", OWN)


def test_a_licence_named_in_a_footnote_goes_on_to_the_footnote() -> None:
    text = line_comments(
        "Copyright (c) 2014 the Dart project authors.  Please see the AUTHORS file [1]",
        "for details. All rights reserved. Use of this source code is governed by a",
        "BSD-style license that can be found in the LICENSE file [2].",
        "",
        "[1] https://github.com/dart-lang/sdk/blob/master/AUTHORS",
        "[2] https://github.com/dart-lang/sdk/blob/master/LICENSE",
        "",
        "A description of the code below.",
    )

    assert upstream_notices.other_notices(text, ".cc", OWN) == (
        Notice(
            (
                "Copyright (c) 2014 the Dart project authors.  Please see the AUTHORS file [1]",
                "for details. All rights reserved.",
            ),
            (
                "Use of this source code is governed by a",
                "BSD-style license that can be found in the LICENSE file [2].",
                "",
                "[1] https://github.com/dart-lang/sdk/blob/master/AUTHORS",
                "[2] https://github.com/dart-lang/sdk/blob/master/LICENSE",
            ),
        ),
    )


@pytest.mark.parametrize(
    "licence",
    [
        (
            "Permission to use, copy, modify, and distribute this",
            "software is freely granted, provided that this notice",
            "is preserved.",
        ),
        (
            "Permission is hereby granted, free of charge.",
            "",
            "Except as contained in this notice, the name of a copyright holder",
            "shall not be used to promote the sale, use or other dealings in this",
            "Software without prior written authorization of the copyright holder.",
        ),
        (
            "Permission is hereby granted, without written agreement and without",
            "license or royalty fees, to use this software, provided that the",
            "following two paragraphs appear in all copies of this software.",
            "",
            "IN NO EVENT SHALL THE COPYRIGHT HOLDER BE LIABLE TO ANY PARTY, EVEN",
            "IF THE COPYRIGHT HOLDER HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH",
            "DAMAGE.",
            "",
            "THE COPYRIGHT HOLDER SPECIFICALLY DISCLAIMS ANY WARRANTIES, AND HAS NO",
            "OBLIGATION TO PROVIDE SUPPORT, UPDATES, ENHANCEMENTS, OR MODIFICATIONS.",
        ),
    ],
)
def test_fdlibm_s_ibm_s_and_harfbuzz_s_licences_end_as_they_do(licence: tuple[str, ...]) -> None:
    text = "/*\n" + "".join(f" * {line}".rstrip() + "\n" for line in ("Copyright (C) 1993 Someone", "", *licence))
    text += " *\n * The original code has been modified.\n * Copyright 2016 the V8 project authors.\n */\n"

    assert upstream_notices.other_notices(text, ".cc", OWN) == (Notice(("Copyright (C) 1993 Someone",), licence),)


def test_mozilla_s_licence_block_after_the_file_s_own_notice_is_one() -> None:
    block = "/* ***** BEGIN LICENSE BLOCK *****\n * Version: MPL 1.1\n *\n"
    block += " * The contents of this file are subject to the Mozilla Public License Version 1.1.\n"
    block += " *\n * ***** END LICENSE BLOCK ***** */\n"
    text = line_comments("Copyright 2012 The Chromium Authors", *CHROMIUM_LICENCE) + "\n" + block + "\n#include <a>\n"

    own, notice = upstream_notices.other_notices(text, ".cc", OWN)

    assert own == chromium(2012)
    assert [line.strip() for line in notice.lines] == ["***** BEGIN LICENSE BLOCK *****", "Version: MPL 1.1"]
    assert notice.text[0].startswith("The contents of this file are subject to the Mozilla Public License")


# Recording notices.


def chromium_src(tmp_path: Path, version: str) -> Path:
    major, minor, build, patch = version.split(".")
    src = tmp_path / "src"
    (src / "chrome").mkdir(parents=True)
    (src / "chrome" / "VERSION").write_text(f"MAJOR={major}\nMINOR={minor}\nBUILD={build}\nPATCH={patch}\n")
    return src


def add(src: Path, path: str, text: str) -> None:
    file = src / path
    file.parent.mkdir(parents=True, exist_ok=True)
    # Written as it is, so a "\r\n" stays one line break on Windows too.
    file.write_text(text, encoding="utf-8", newline="")


def engine_release() -> str:
    return upstream_notices.CHROMIUM_TAG.read_text(encoding="utf-8").strip()


def test_record_names_the_licence_file_each_notice_means(tmp_path: Path) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, "LICENSE", "Chromium\n")
    add(src, "v8/LICENSE", "V8\n")
    add(src, "net/a.cc", CHROMIUM_FILE)
    add(src, "v8/src/b.cc", CHROMIUM_FILE.replace("The Chromium Authors", "the V8 project authors"))

    record = upstream_notices.read_upstream(src, ["net/a.cc", "v8/src/b.cc"])

    assert record.chromium == engine_release()
    assert record.notices["net/a.cc"][0].text[-1] == "found in the LICENSE file of Chromium's source tree."
    assert record.notices["v8/src/b.cc"][0].text[-1] == "found in the file v8/LICENSE of Chromium's source tree."


def test_record_holds_no_notice_for_a_file_without_one(tmp_path: Path) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, "a/b.json5", "{}\n")

    assert upstream_notices.read_upstream(src, ["a/b.json5"]).notices == {"a/b.json5": ()}


def test_record_refuses_a_notice_that_a_port_could_not_hold(tmp_path: Path) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, "a/b.cc", UNENDED_FILE)

    with pytest.raises(
        NoticeError, match=r"a/b\.cc: its notice cannot go into a port: the notices would not read back"
    ):
        upstream_notices.read_upstream(src, ["a/b.cc"])


def test_record_names_a_licence_file_whose_reference_wraps(tmp_path: Path) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, "LICENSE", "Chromium\n")
    add(
        src,
        "net/a.cc",
        "// Copyright 2014 The Chromium Authors\n"
        "// Use of this source code is governed by a BSD-style license that can be found in the\n"
        "//     LICENSE file.\n",
    )

    (notice,) = upstream_notices.read_upstream(src, ["net/a.cc"]).notices["net/a.cc"]

    assert notice.text[-1].endswith("found in the LICENSE file of Chromium's source tree.")


def test_record_reads_an_inc_file(tmp_path: Path) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, "base/a.inc", CHROMIUM_FILE)

    assert upstream_notices.read_upstream(src, ["base/a.inc"]).notices["base/a.inc"] == (chromium(2014),)


def test_record_reads_a_rust_file(tmp_path: Path) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, "third_party/a/src/b.rs", CHROMIUM_FILE)

    assert upstream_notices.read_upstream(src, ["third_party/a/src/b.rs"]).notices["third_party/a/src/b.rs"] == (
        chromium(2014),
    )


@pytest.mark.parametrize(
    ("path", "text", "notices"),
    [
        ("a/b.h.tmpl", CHROMIUM_FILE, (chromium(2014),)),
        # As css_value_keywords.cc.tmpl starts.
        ("a/b.cc.tmpl", "%{\n" + CHROMIUM_FILE, (chromium(2014),)),
        # As style_builder_functions.tmpl starts, whose macros are of C++.
        ("a/b.tmpl", CHROMIUM_FILE + "{% macro apply() %}{% endmacro %}\n", (chromium(2014),)),
        # The licence has a line that starts with "copyright notice".
        (
            "a/b.h.tmpl",
            BSD_FILE.replace(" copyright\n *    notice,", "\n *    copyright notice,"),
            (
                Notice(
                    BSD.lines,
                    (
                        *BSD.text[:3],
                        "1. Redistributions of source code must retain the above",
                        "   copyright notice, this list of conditions and the following disclaimer.",
                        *BSD.text[5:],
                    ),
                ),
            ),
        ),
        # A macro writes the notice of what most templates make.
        ("a/b.cc.tmpl", "{% from 'templates/macros.tmpl' import license %}\n{{license()}}\n#include <a>\n", ()),
        ("a/macros.tmpl", "{% macro license() %}{% endmacro %}\n", ()),
    ],
)
def test_record_reads_a_template_as_the_kind_of_file_it_makes(
    tmp_path: Path, path: str, text: str, notices: tuple[Notice, ...]
) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, path, text)

    assert upstream_notices.read_upstream(src, [path]).notices[path] == notices


@pytest.mark.parametrize(
    ("path", "text", "error"),
    [
        ("a/b.txt", "Copyright 2020 Someone\n", "cannot read the notices of a .txt file"),
        ("a/b.h.tmpl", "{{license()}}\n// Copyright 2020 Someone\n", "holds no notice, but this one has a copyright"),
        ("a/b.h.tmpl", CHROMIUM_FILE + "{{x}}\n// Copyright 2020 Someone\n", "a copyright line outside the notice"),
        ("a/b.tmpl", "{# Copyright 2020 Someone #}\n", "holds no notice, but this one has a copyright line"),
        ("a/b.tmpl", "{# (c) 2020 Example Corp. #}\n", "holds no notice, but this one has a copyright line"),
        ("a/b.csv", '"Copyright 2020 Example Corp.",x\n', "holds no notice, but this one has a copyright line"),
    ],
)
def test_record_refuses_a_file_whose_notices_it_cannot_read(tmp_path: Path, path: str, text: str, error: str) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, path, text)

    with pytest.raises(NoticeError, match=error):
        upstream_notices.read_upstream(src, [path])


def test_record_refuses_a_checkout_at_another_version(tmp_path: Path) -> None:
    src = chromium_src(tmp_path, "1.0.0.0")

    with pytest.raises(NoticeError, match="but the Engine Release is"):
        upstream_notices.read_upstream(src, [])


def test_record_says_which_files_it_cannot_read(tmp_path: Path) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, "a/bad.h", "// Copyright 2020 Someone\n#include <a>\n")

    with pytest.raises(NoticeError) as error:
        upstream_notices.read_upstream(src, ["a/missing.h", "a/bad.h"])

    assert "a/missing.h is not a file" in str(error.value)
    assert "a/bad.h:line 1" in str(error.value)


def test_the_record_holds_each_licence_text_once() -> None:
    record = Record("1.2.3.4", {"a/b.cc": (chromium(2014),), "a/c.cc": (chromium(2015), BSD), "d/e.json5": ()})

    text = upstream_notices.render_record(record)

    assert text.count("found in the LICENSE file of Chromium's source tree.") == 1
    assert upstream_notices.parse_record(text) == record


def test_the_record_holds_the_licences_that_notices_name() -> None:
    record = Record("1", {"a/b.cc": (chromium(2014),)}, {"v8/LICENSE": ("V8's licence", "", "its end")})

    text = upstream_notices.render_record(record)

    assert '\n"licences":{\n"v8/LICENSE":["V8\'s licence","","its end"]\n}\n}\n' in text
    assert upstream_notices.parse_record(text) == record


@pytest.mark.parametrize(
    ("text", "files"),
    [
        (chromium(2014).text, ()),
        (BSD.text, ()),
        (
            (
                "Use of this source code is governed by a BSD-style license that can be found in the file v8/LICENSE",
                "of Chromium's source tree.",
            ),
            ("v8/LICENSE",),
        ),
        (
            (
                "under the terms of the GNU Library General Public License as published by the Free Software Foundation;",
                "either version 2 of the License, or (at your option) any later version. See the GNU Library General",
                "Public License for more details.",
            ),
            ("third_party/blink/renderer/core/LICENSE-LGPL-2",),
        ),
        (
            (
                "under the terms of the GNU Lesser General Public License (LGPL) version 2 as published by the Free",
                "Software Foundation. See the GNU General Public License for more details.",
            ),
            ("third_party/blink/renderer/core/LICENSE-LGPL-2",),
        ),
        (
            (
                "the GNU General Public License as published by the Free Software Foundation, either version 3 of the",
                "License, or (at your option) any later version. The GNU General Public License without this special",
                "exception. This special exception was added by the Free Software Foundation in version 2.2 of Bison.",
            ),
            ("third_party/rust-toolchain/share/doc/rustc/licenses/GPL-3.0-or-later.txt",),
        ),
        (
            (
                'subject to the Mozilla Public License Version 1.1 (the "License"). Alternatively, the contents of this',
                "file may be used under the terms of either of the GNU General Public License Version 2 or later (the",
                '"GPL"), or the GNU Lesser General Public License Version 2.1 or later (the "LGPL").',
            ),
            (
                "net/third_party/mozilla_security_manager/LICENSE",
                "third_party/rust-toolchain/share/doc/rustc/licenses/GPL-2.0-only.txt",
                "third_party/blink/renderer/core/LICENSE-LGPL-2.1",
            ),
        ),
        (("License & terms of use: http://www.unicode.org/copyright.html",), ("third_party/icu/LICENSE",)),
    ],
)
def test_a_notice_names_the_licences_it_does_not_hold(text: tuple[str, ...], files: tuple[str, ...]) -> None:
    assert upstream_notices.named_licence_files(text) == files


def test_a_notice_names_each_of_its_licences() -> None:
    icu = "License & terms of use: http://www.unicode.org/copyright.html"

    assert upstream_notices.named_licence_files((icu, "A special exception applies to the tables.")) == (
        "third_party/icu/LICENSE",
    )
    with pytest.raises(NoticeError, match=r"names the terms of use at https://example\.com/terms, whose text"):
        upstream_notices.named_licence_files((icu, "License & terms of use: https://example.com/terms"))


def test_a_comment_that_a_minifier_keeps_holds_a_notice() -> None:
    kept = BSD_FILE.replace("/*\n * ", "/*! ", 1)

    assert kept.startswith("/*! Copyright")
    assert upstream_notices.notices_in(kept, ".css") == (BSD,)
    assert upstream_notices.other_notices(kept, ".css", OWN) == (BSD,)


def test_a_style_sheet_s_comment_may_start_after_a_rule_or_another_comment() -> None:
    sheet = 'a[b="/* Copyright 2020 Nobody */"]{c:url(/*)}'

    assert upstream_notices.other_notices(BSD_FILE, ".css", OWN) == (BSD,)
    assert upstream_notices.other_notices(sheet + BSD_FILE.replace("/*\n * ", "/*! ", 1), ".css", OWN) == (BSD,)
    assert upstream_notices.other_notices("/* a */" + BSD_FILE, ".css", OWN) == (BSD,)
    assert upstream_notices.other_notices("/**/a{}" + BSD_FILE, ".css", OWN) == (BSD,)
    assert upstream_notices.other_notices(sheet, ".css", OWN) == ()


def test_a_style_sheet_s_comment_may_have_its_notice_in_one_line() -> None:
    bsd = (
        "Use of this source code is governed by a BSD-style license that can be found in the LICENSE file.",
        "Licensed under the Apache License, Version 2.0",
    )

    for licence in bsd:
        for holder in ("Copyright 2025 Example.", "Copyright 2025 The Chromium Authors"):
            notices = (Notice((holder,), (licence,)),)
            assert upstream_notices.other_notices(f"a{{}}/*! {holder} {licence} */b{{}}", ".css", OWN) == notices
            assert upstream_notices.notices_in(f"/*! {holder} {licence} */b{{}}", ".css") == notices


def test_an_empty_comment_ends_on_its_line() -> None:
    for empty in ("/**/", "/*!*/", "/***/"):
        assert upstream_notices.notices_in(f"{empty}\n{BSD_FILE}", ".css") == (BSD,)
        assert upstream_notices.other_notices(f"{empty}\n{BSD_FILE}", ".cc", OWN) == (BSD,)


def test_a_line_of_the_terms_of_use_alone_is_a_notice() -> None:
    terms = "License & terms of use: http://www.unicode.org/copyright.html"

    for suffix in (".css", ".cc"):
        assert upstream_notices.other_notices(f"/* {terms} */\n", suffix, OWN) == (Notice((), (terms,)),)


def test_a_licence_version_that_the_script_cannot_find_is_an_error() -> None:
    with pytest.raises(NoticeError, match="names the GNU General Public License version 4"):
        upstream_notices.named_licence_files(("under the GNU General Public License, version 4.",))
    with pytest.raises(NoticeError, match=r"names the terms of use at https://example\.com/terms, whose text"):
        upstream_notices.named_licence_files(("License & terms of use: https://example.com/terms",))


def test_chromium_s_licence_is_chromium_s_notice_pointing_to_its_licence_file() -> None:
    assert upstream_notices.chromium_licence(chromium(2014).text)
    assert upstream_notices.chromium_licence(
        ("Use of this source code is governed by a BSD-style license that can be", "found in the LICENSE file.")
    )
    assert not upstream_notices.chromium_licence(
        (
            "Use of this source code is governed by a BSD-style license that can be found in the file v8/LICENSE of",
            "Chromium's source tree.",
        )
    )
    assert not upstream_notices.chromium_licence(BSD.text)


def test_record_reads_the_licences_that_notices_name(tmp_path: Path) -> None:
    src = chromium_src(tmp_path, engine_release())
    add(src, "v8/LICENSE", "\r\nV8's licence  \r\n\r\nits end\n\n")

    assert upstream_notices.read_licences(src, ["v8/LICENSE"]) == {"v8/LICENSE": ("V8's licence", "", "its end")}
    with pytest.raises(NoticeError, match="third_party/skia/LICENSE, which holds a licence that a notice names"):
        upstream_notices.read_licences(src, ["third_party/skia/LICENSE"])


def test_a_notice_that_names_a_missing_text_is_an_error() -> None:
    text = '{"chromium":"1","texts":{},"upstream":{"a":{"b.cc":[["0000abcd","Copyright 2020 X"]]}}}'

    with pytest.raises(NoticeError, match="0000abcd"):
        upstream_notices.parse_record(text)


# Checking the ports.


def test_a_cc_file_beside_a_ported_header_takes_all_its_upstream_files_its_own_first() -> None:
    files = [
        port("native/a.h", "third_party/blink/a.h", "third_party/blink/a.cc", "third_party/blink/b.cc"),
        port("native/a.cc"),
        port("native/b.h", "net/x.h"),
        port("native/b.cc"),
        port("native/c.cc", "net/c.cc"),
        port("native/d.cc"),
    ]

    assert upstream_notices.sources(files) == {
        PurePosixPath("native/a.cc"): ("third_party/blink/a.cc", "third_party/blink/a.h", "third_party/blink/b.cc"),
        PurePosixPath("native/a.h"): ("third_party/blink/a.h", "third_party/blink/a.cc", "third_party/blink/b.cc"),
        PurePosixPath("native/b.cc"): ("net/x.h",),
        PurePosixPath("native/b.h"): ("net/x.h",),
        PurePosixPath("native/c.cc"): ("net/c.cc",),
    }


def check(tmp_path: Path, text: str, *notices: Notice) -> list[str]:
    (tmp_path / "a.cc").write_text(text, encoding="utf-8")
    record = Record("1", {"net/a.cc": notices})
    return upstream_notices.problems(record, [port("a.cc", "net/a.cc")], tmp_path)


def test_a_port_with_its_upstream_notice_passes(tmp_path: Path) -> None:
    text = "// Copyright 2014 The Chromium Authors\n// " + "\n// ".join(CHROMIUM_LICENCE) + "\n"

    assert check(tmp_path, text, chromium(2014)) == []


def test_a_port_without_a_copyright_line_of_its_upstream_file_fails(tmp_path: Path) -> None:
    text = "// Copyright 2015 The Chromium Authors\n// " + "\n// ".join(CHROMIUM_LICENCE) + "\n"

    assert check(tmp_path, text, chromium(2014)) == [
        "a.cc lacks the notice of net/a.cc: Copyright 2014 The Chromium Authors"
    ]


def test_a_port_without_the_licence_of_its_upstream_file_fails(tmp_path: Path) -> None:
    text = CHROMIUM_FILE

    assert check(tmp_path, text, chromium(2014)) == [
        "a.cc lacks the notice of net/a.cc: the licence that starts "
        "'Use of this source code is governed by a BSD-style license that can be'"
    ]


def test_a_copyright_line_may_wrap_otherwise_than_upstream(tmp_path: Path) -> None:
    notice = Notice(("Copyright (C) 2010 Julien Chaffraix <jchaffraix@webkit.org>  All right", "reserved."), BSD.text)
    text = BSD_FILE.replace(
        " * Copyright (C) 2011 Apple Inc.\n",
        " * Copyright (C) 2010 Julien Chaffraix <jchaffraix@webkit.org>\n * All right reserved.\n",
    )

    assert check(tmp_path, text, notice) == []


def test_a_copyright_line_may_wrap_onto_three_lines(tmp_path: Path) -> None:
    notice = Notice(("Copyright (C) 2010 Julien Chaffraix <jchaffraix@webkit.org>  All right reserved.",), BSD.text)
    text = BSD_FILE.replace(
        " * Copyright (C) 2011 Apple Inc.\n",
        " * Copyright (C) 2010 Julien Chaffraix\n * <jchaffraix@webkit.org>\n * All right reserved.\n",
    )

    assert check(tmp_path, text, notice) == []


def test_a_copyright_line_under_another_licence_does_not_count(tmp_path: Path) -> None:
    text = BSD_FILE.replace('\n#include "a.h"\n', LGPL_FILE)
    notice = Notice(("Copyright (C) 2010 Google Inc. All rights reserved.",), LGPL.text)

    assert check(tmp_path, text, notice) == [
        "a.cc lacks the notice of net/a.cc: Copyright (C) 2010 Google Inc. All rights reserved."
    ]


@pytest.mark.parametrize("gap", ["//\n", "\n"], ids=["same comment", "comment of its own"])
def test_a_port_whose_notices_follow_its_description_fails(tmp_path: Path, gap: str) -> None:
    notice = line_comments(*chromium(2014).lines, *CHROMIUM_LICENCE)
    text = "// What this file does.\n" + gap + "// Upstream: net/a.cc\n" + gap + notice

    (problem,) = check(tmp_path, text, chromium(2014))

    assert problem.startswith("a.cc: its notices do not start it: line ")


def test_a_port_whose_upstream_notice_follows_its_description_fails(tmp_path: Path) -> None:
    text = line_comments(
        *chromium(2014).lines,
        *CHROMIUM_LICENCE,
        "",
        "What this file does.",
        "Upstream: net/a.cc",
        "",
        *BSD.lines,
        "",
        *BSD.text,
    )

    assert check(tmp_path, text, chromium(2014), BSD) == [
        "a.cc: its notices do not start it: line 4: no upstream notice has the title 'What this file does.'"
    ]


def test_a_port_may_start_with_the_title_of_an_upstream_notice(tmp_path: Path) -> None:
    text = line_comments(*THEMED.lines, "", *THEMED.text) + "\n#include <a>\n"

    assert check(tmp_path, text, THEMED) == []


def test_a_copyright_line_counts_only_as_a_whole_line(tmp_path: Path) -> None:
    notice = Notice(("Copyright (C) 2010 Google Inc.",), BSD.text)

    assert check(tmp_path, BSD_FILE, notice) == ["a.cc lacks the notice of net/a.cc: Copyright (C) 2010 Google Inc."]


def test_a_port_whose_notices_cannot_be_read_fails(tmp_path: Path) -> None:
    text = "// Copyright 2020 Someone\n// Redistribution and use is permitted.\n// What this file does.\n"

    assert check(tmp_path, text) == [
        "a.cc: its notices cannot be read: line 2: a licence whose text does not end as known ones do"
    ]


def test_an_upstream_file_that_the_record_lacks_fails(tmp_path: Path) -> None:
    (tmp_path / "a.cc").write_text(CHROMIUM_FILE, encoding="utf-8")
    record = Record("1", {"net/old.cc": ()})

    assert upstream_notices.problems(record, [port("a.cc", "net/a.cc")], tmp_path) == [
        "a.cc names net/a.cc, whose notice the record does not hold",
        "the record holds net/old.cc, which no port names",
    ]


# Writing the notices.


def test_compose_shares_a_licence_text_and_a_copyright_line() -> None:
    block = upstream_notices.compose([chromium(2014), BSD, chromium(2015), chromium(2014)])

    assert block == [
        "Copyright 2014 The Chromium Authors",
        "Copyright 2015 The Chromium Authors",
        *CHROMIUM_LICENCE,
        "",
        *BSD.lines,
        "",
        *BSD.text,
    ]


def test_notices_go_first_and_apart_from_a_comment_that_follows() -> None:
    text = "// What this file does.\n//\n// Upstream: net/a.cc\n\n#include <a>\n"

    assert upstream_notices.with_notices(text, ".cc", [chromium(2014)]) == (
        "// Copyright 2014 The Chromium Authors\n"
        "// Use of this source code is governed by a BSD-style license that can be\n"
        "// found in the LICENSE file of Chromium's source tree.\n"
        "//\n" + text
    )


def test_notices_go_first_and_apart_from_code_that_follows() -> None:
    text = '"""A module."""\n'

    assert upstream_notices.with_notices(text, ".py", [chromium(2014)]) == (
        "# Copyright 2014 The Chromium Authors\n"
        "# Use of this source code is governed by a BSD-style license that can be\n"
        "# found in the LICENSE file of Chromium's source tree.\n"
        "\n" + text
    )


def test_notices_go_after_a_shebang() -> None:
    text = "#!/usr/bin/env python3\n# A script.\n"

    written = upstream_notices.with_notices(text, ".py", [chromium(2014)])

    assert written.startswith("#!/usr/bin/env python3\n# Copyright 2014 The Chromium Authors\n")
    assert written.endswith("#\n# A script.\n")


def test_the_notices_of_a_port_keep_its_own_lines() -> None:
    written = upstream_notices.with_notices(BSD_FILE, ".h", [LGPL, chromium(2014)])

    assert upstream_notices.notices_in(written, ".h") == (
        BSD,
        LGPL,
        chromium(2014),
    )
    assert written.endswith('of Chromium\'s source tree.\n\n#include "a.h"\n')


def test_an_own_notice_that_only_words_its_licence_file_otherwise_goes() -> None:
    written = upstream_notices.with_notices(CHROMIUM_FILE, ".cc", [chromium(2014)])

    assert upstream_notices.notices_in(written, ".cc") == (chromium(2014),)


def test_an_own_copyright_line_that_upstream_lacks_stays() -> None:
    written = upstream_notices.with_notices(CHROMIUM_FILE, ".cc", [chromium(2026)])

    assert upstream_notices.notices_in(written, ".cc") == (
        Notice(("Copyright 2014 The Chromium Authors", "Copyright 2026 The Chromium Authors"), CHROMIUM_LICENCE),
    )


def test_an_own_licence_that_shares_a_copyright_line_with_another_stays() -> None:
    upstream = Notice(BSD.lines, LGPL.text)

    written = upstream_notices.with_notices(BSD_FILE, ".h", [upstream])

    assert upstream_notices.notices_in(written, ".h") == (BSD, upstream)


def test_an_own_notice_of_v8_takes_the_wording_of_its_licence_file_from_upstream() -> None:
    own = CHROMIUM_FILE.replace("The Chromium Authors", "the V8 project authors")
    upstream = Notice(
        ("Copyright 2014 the V8 project authors",),
        (CHROMIUM_LICENCE[0], "found in the file v8/LICENSE of Chromium's source tree."),
    )

    written = upstream_notices.with_notices(own, ".cc", [upstream])

    assert upstream_notices.notices_in(written, ".cc") == (upstream,)


def test_an_own_notice_that_names_its_licence_file_keeps_it() -> None:
    own = Notice(
        ("Copyright 2014 Google Inc.",),
        (CHROMIUM_LICENCE[0], "found in the file skia/LICENSE of Chromium's source tree."),
    )
    upstream = Notice(
        own.lines, (CHROMIUM_LICENCE[0], "found in the file skia/skcms/LICENSE of Chromium's source tree.")
    )
    text = upstream_notices.with_notices("#include <a>\n", ".cc", [own])

    written = upstream_notices.with_notices(text, ".cc", [upstream])

    assert upstream_notices.notices_in(written, ".cc") == (own, upstream)


@pytest.mark.parametrize(
    ("end", "code"),
    [
        (" */\n", " */ int a;\n"),
        (" */\n", " */ int a; /* note */\n"),
        (" * POSSIBILITY OF SUCH DAMAGE.\n */\n", " // POSSIBILITY OF SUCH DAMAGE. */ int a;\n"),
    ],
)
def test_code_after_the_comment_of_the_notices_is_not_dropped(end: str, code: str) -> None:
    text = BSD_FILE.replace(end, code, 1)

    with pytest.raises(NoticeError, match="code follows the comment"):
        upstream_notices.with_notices(text, ".h", [chromium(2014)])


def test_an_own_notice_with_a_title_no_upstream_notice_has_is_not_replaced() -> None:
    text = line_comments("My project.", "Copyright 2020 Me", "", *BSD.text) + "\n#include <a>\n"

    with pytest.raises(NoticeError, match=r"no upstream notice has the title 'My project\.'"):
        upstream_notices.with_notices(text, ".cc", [chromium(2014)])


def test_code_after_the_comment_of_an_earlier_notice_ends_the_notices() -> None:
    text = BSD_FILE.replace(' */\n\n#include "a.h"\n', " */ int a;\n" + LGPL_FILE)

    assert upstream_notices.notices_in(text, ".h") == (BSD,)
    with pytest.raises(NoticeError, match="code follows the comment"):
        upstream_notices.with_notices(text, ".h", [LGPL])


def test_an_own_notice_that_would_not_read_back_is_refused() -> None:
    with pytest.raises(NoticeError, match="would not read back from line comments"):
        upstream_notices.with_notices(UNENDED_FILE, ".cc", [chromium(2014)])


def test_a_long_line_of_a_notice_wraps() -> None:
    notice = Notice(
        ("Copyright 2018 Google Inc.",),
        (
            "Use of this source code is governed by a BSD-style license that can be",
            "found in the file third_party/skia/modules/skcms/LICENSE of Chromium's source tree.",
        ),
    )

    written = upstream_notices.with_notices("#include <a>\n", ".cc", [notice])

    assert max(map(len, written.splitlines())) <= 80
    assert "// found in the file third_party/skia/modules/skcms/LICENSE of Chromium's source\n// tree.\n" in written
    assert upstream_notices.notices_in(written + "// What this file does.\n", ".cc")[0].text[-1] == "tree."


def test_notices_in_line_comments_read_back_where_their_text_ends() -> None:
    # Upstream, these texts end with their block comments. In a port's line comments, a description follows them.
    bsd = Notice(
        ("Copyright (c) 2013, Opera Software ASA. All rights reserved.",),
        (
            "Redistribution and use in source and binary forms, with or without",
            "modification, are permitted.",
            "",
            "THIS SOFTWARE IS PROVIDED AS IS. IN NO EVENT SHALL THE",
            "COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DAMAGES, EVEN IF ADVISED",
            "OF THE POSSIBILITY OF SUCH DAMAGE.",
        ),
    )
    lgpl = Notice(
        ("Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)",),
        (
            "This library is free software; you can redistribute it and/or",
            "modify it under the terms of the GNU Lesser General Public",
            "License along with this library; if not, write to the Free Software",
            "Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,",
            "MA 02110-1301 USA",
        ),
    )

    written = upstream_notices.with_notices("// What this file does.\n", ".h", [bsd, lgpl])

    assert upstream_notices.notices_in(written, ".h") == (bsd, lgpl)


def test_notices_that_do_not_start_the_file_are_not_replaced() -> None:
    with pytest.raises(NoticeError, match="do not start the file"):
        upstream_notices.with_notices("// What this file does.\n\n" + BSD_FILE, ".h", [chromium(2014)])


def test_notices_whose_comment_goes_on_are_not_replaced() -> None:
    text = BSD_FILE.replace(" */\n", " *\n * What this file does.\n */\n", 1)

    with pytest.raises(NoticeError, match="goes on after them"):
        upstream_notices.with_notices(text, ".h", [chromium(2014)])


def test_a_notice_line_that_ends_in_a_backslash_is_refused() -> None:
    notice = Notice(("Copyright 2020 A \\",), CHROMIUM_LICENCE)

    with pytest.raises(NoticeError, match="backslash"):
        upstream_notices.with_notices("int a;\n", ".cc", [notice])


def test_write_puts_the_notices_into_the_ports_that_lack_them(tmp_path: Path) -> None:
    (tmp_path / "a.h").write_text("#include <a>\n", encoding="utf-8")
    (tmp_path / "b.h").write_text(CHROMIUM_FILE.replace("LICENSE file.", "LICENSE file of Chromium's source tree."))
    record = Record("1", {"net/a.h": (chromium(2014),)})
    files = [port("a.h", "net/a.h"), port("b.h", "net/a.h")]

    assert upstream_notices.write(record, files, tmp_path) == [PurePosixPath("a.h")]
    assert upstream_notices.problems(record, files, tmp_path) == []
    assert upstream_notices.write(record, files, tmp_path) == []


def test_write_refuses_a_port_whose_notices_do_not_start_it_though_it_lacks_none(tmp_path: Path) -> None:
    text = line_comments(
        *chromium(2014).lines, *CHROMIUM_LICENCE, "", "What this file does.", "", *BSD.lines, "", *BSD.text
    )
    (tmp_path / "a.h").write_text(text, encoding="utf-8")
    record = Record("1", {"net/a.h": (chromium(2014), BSD)})

    with pytest.raises(NoticeError, match="no upstream notice has the title"):
        upstream_notices.write(record, [port("a.h", "net/a.h")], tmp_path)
    assert (tmp_path / "a.h").read_text(encoding="utf-8") == text


def test_write_refuses_an_upstream_file_that_the_record_lacks(tmp_path: Path) -> None:
    (tmp_path / "a.h").write_text("#include <a>\n", encoding="utf-8")

    with pytest.raises(NoticeError, match="whose notice the record does not hold"):
        upstream_notices.write(Record("1", {}), [port("a.h", "net/a.h")], tmp_path)
