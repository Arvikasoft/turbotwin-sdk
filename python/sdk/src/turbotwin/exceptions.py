"""Shared exception hierarchy for the `turbotwin` package.

Every error the package raises deliberately (as opposed to a bug) is a
`TurbotwinError`, so callers can do a single `except turbotwin.TurbotwinError`
if they don't care about the distinction between auth/transport/codec
failures.
"""
from __future__ import annotations


class TurbotwinError(Exception):
    """Base class for all deliberate errors raised by `turbotwin`."""
