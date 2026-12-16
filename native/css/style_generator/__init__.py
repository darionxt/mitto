"""The Runtime's style generator: reads Blink's CSS data with Blink's own model of it, and writes the tables of style.

docs/runtime.md says how it works. It runs on the build's own Python, which is 3.11 in the Engine Release's tree, so
it uses nothing newer.

Each file it writes comes from a writer: a module with OUTPUTS, the names of the files it writes, and write(), which
takes the StyleModel of model.py and gives the text of each of those files by name. main.py lists the writers, and
native/css/BUILD.gn lists the files that GN expects of them.
"""
