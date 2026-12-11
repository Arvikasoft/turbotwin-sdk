"""turbotwin.cli — the `turbotwin` console entry point.

Today this only has a `login` subcommand. Everything else in the package is a
library API (`turbotwin.connect()` and friends).
"""
from __future__ import annotations

import argparse
import sys
from typing import Optional, Sequence

from . import auth


def _cmd_login(args: argparse.Namespace) -> int:
    try:
        creds = auth.login(client_id=args.client_id, organization_id=args.org)
    except auth.AuthError as e:
        print(f"Login failed: {e}", file=sys.stderr)
        return 1
    auth.print_login_summary(creds)
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="turbotwin", description="TurboTwin Python SDK command line.")
    subparsers = parser.add_subparsers(dest="command")

    login_parser = subparsers.add_parser(
        "login",
        help="Browser PKCE login; saves ~/.turbotwin/python-credentials.json.",
    )
    login_parser.add_argument("--org", dest="org", default=None, help="WorkOS organization_id to pre-select.")
    login_parser.add_argument(
        "--client-id",
        dest="client_id",
        default=None,
        help="WorkOS client id for the Python SDK's public client (else TT_PY_CLIENT_ID env var).",
    )
    login_parser.set_defaults(func=_cmd_login)

    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if not getattr(args, "command", None):
        parser.print_help()
        return 1
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
