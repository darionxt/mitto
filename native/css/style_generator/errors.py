"""What the generator raises when Blink's CSS data holds something it does not handle."""

__all__ = ["UnhandledError"]


class UnhandledError(Exception):
    """Blink's CSS data holds a parameter or a value that the generator does not handle.

    The message names it and the file it is in, so that a new Engine Release whose data brings something new stops the
    build with it, rather than getting tables that are wrong.
    """
