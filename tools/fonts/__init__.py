"""The numbers that a Page measures text with, taken from Windows' fonts.

A Page has no font file of Windows. It measures text from numbers in mitto's own format, which this package takes from
the fonts of a Windows machine, from DirectWrite and from Chrome on that machine, and writes into native/fonts/data. Only
names, versions, hashes and numbers leave the machine: never a font's outlines, its hints or any table's bytes.

    python -m tools.fonts collect OUT       on the Windows machine: reads its fonts, DirectWrite and Chrome into OUT
    python -m tools.fonts write IN DATA     anywhere: writes what `collect` read into IN as the data in DATA
    python -m tools.fonts diff OLD NEW      anywhere: says what differs between two folders of data, face by face
    python -m tools.fonts sample OUT        anywhere: writes the test font of our own and its numbers into OUT

docs/releasing.md says when the release routine runs them, and docs/persona.md which fonts a Machine claims.
"""
