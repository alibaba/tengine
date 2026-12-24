#!/usr/bin/env python3
"""
Unit test driver and per-omission negative controls for HTTP/3 (xquic)
graceful reload over kernel UDP.

Extracts the real production functions from Tengine sources into a temporary
directory, compiles them with test_xquic_reload_unit.c under -Werror, and
verifies both the fixed code and that reverting each fix hunk individually
breaks the suite.
"""

import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]


def extract_function(source, signature_pattern):
    match = re.search(signature_pattern, source, re.MULTILINE)
    if not match:
        raise AssertionError(
            "could not locate function matching: %s" % signature_pattern
        )
    start = match.start()
    brace = source.index("{", match.end() - 1)
    depth = 0
    in_line_comment = False
    in_block_comment = False
    in_string = False
    in_char = False
    i = brace
    n = len(source)
    while i < n:
        ch = source[i]
        nxt = source[i + 1] if i + 1 < n else ""
        if in_line_comment:
            if ch == "\n":
                in_line_comment = False
        elif in_block_comment:
            if ch == "*" and nxt == "/":
                in_block_comment = False
                i += 1
        elif in_string:
            if ch == "\\":
                i += 1
            elif ch == '"':
                in_string = False
        elif in_char:
            if ch == "\\":
                i += 1
            elif ch == "'":
                in_char = False
        else:
            if ch == "/" and nxt == "/":
                in_line_comment = True
                i += 1
            elif ch == "/" and nxt == "*":
                in_block_comment = True
                i += 1
            elif ch == '"':
                in_string = True
            elif ch == "'":
                in_char = True
            elif ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    return source[start : i + 1]
        i += 1
    raise AssertionError("unterminated function body: %s" % signature_pattern)


def load_production_sources():
    paths = {
        "process_cycle": ROOT / "src/os/unix/ngx_process_cycle.c",
        "process": ROOT / "src/os/unix/ngx_process.c",
        "connection": ROOT / "src/core/ngx_connection.c",
        "xquic_mod": ROOT / "modules/ngx_http_xquic_module/ngx_http_xquic_module.c",
        "xquic_http": ROOT / "modules/ngx_http_xquic_module/ngx_http_xquic.c",
        "intercom": ROOT / "modules/ngx_http_xquic_module/ngx_xquic_intercom.c",
    }
    return {k: p.read_text(encoding="utf-8") for k, p in paths.items()}


def strip_inactive_dyreload(source):
    return re.sub(
        r"#if \(T_DYRELOAD\).*?#else\n(.*?)#endif\n",
        r"\1",
        source,
        flags=re.DOTALL,
    )


def build_extracted_inc(sources):
    xquic_mod = strip_inactive_dyreload(sources["xquic_mod"])
    chunks = [
        extract_function(
            sources["process_cycle"],
            r"^static void\nngx_signal_worker_processes\(",
        ),
        extract_function(
            sources["process_cycle"],
            r"^static void\nngx_channel_handler\(",
        ),
        extract_function(
            sources["process"],
            r"^static void\nngx_signal_handler\(",
        ),
        extract_function(
            sources["connection"],
            r"^void\nngx_close_listening_sockets\(",
        ),
        extract_function(
            xquic_mod,
            r"^static ngx_int_t\nngx_http_xquic_module_init\(",
        ),
        extract_function(
            xquic_mod,
            r"^void\nngx_http_xquic_close_reuseport_fd\(",
        ),
        extract_function(
            sources["xquic_http"],
            r"^void\nngx_http_xquic_close_connection\(",
        ),
        extract_function(
            sources["xquic_http"],
            r"^static void\nngx_http_xquic_read_handler\(",
        ),
        extract_function(
            sources["intercom"],
            r"^ngx_int_t\nngx_xquic_intercom_worker_init_ctx\(",
        ),
        extract_function(
            sources["intercom"],
            r"^void\nngx_xquic_intercom_exit\(",
        ),
        extract_function(
            sources["intercom"],
            r"^void[ \t]*\nngx_xquic_add_reload_intercom_socket_event\(",
        ),
    ]
    return "\n\n".join(chunks) + "\n"


def compile_and_run(inc_content):
    cc = os.environ.get("CC", "cc")
    extra_cflags = os.environ.get("CFLAGS", "").split()
    with tempfile.TemporaryDirectory(prefix="xquic_reload_unit_") as tmp:
        build = Path(tmp)
        (build / "xquic_reload_functions.inc").write_text(
            inc_content, encoding="utf-8"
        )
        cmd = [
            cc,
            "-std=gnu99",
            "-Wall",
            "-Wextra",
            "-Wno-unused-parameter",
            "-Werror",
            *extra_cflags,
            "-I",
            str(build),
            str(HERE / "test_xquic_reload_unit.c"),
            "-o",
            str(build / "unit"),
        ]
        comp = subprocess.run(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            encoding="utf-8",
            timeout=60,
        )
        if comp.returncode != 0:
            raise AssertionError(
                "compile failed (rc=%d):\n%s" % (comp.returncode, comp.stdout)
            )
        return subprocess.run(
            [str(build / "unit")],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            encoding="utf-8",
            timeout=60,
        )


class TestXquicReloadUnit(unittest.TestCase):
    def test_production_functions(self):
        """Production reload functions compile cleanly and pass all checks."""
        sources = load_production_sources()
        inc = build_extracted_inc(sources)
        res = compile_and_run(inc)
        self.assertEqual(res.returncode, 0, res.stdout)
        self.assertIn("all xquic reload unit tests passed", res.stdout)

    def test_master_reload_flag_lifecycle(self):
        """Master sets ngx_xquic_reload_flag around reload spawn and resets it."""
        sources = load_production_sources()
        master_fn = extract_function(
            sources["process_cycle"],
            r"^void\nngx_master_process_cycle\(",
        )
        worker_fn = extract_function(
            sources["process_cycle"],
            r"^static void\nngx_worker_process_cycle\(",
        )
        self.assertRegex(
            master_fn,
            re.compile(
                r"ngx_xquic_reload_flag\s*=\s*1;.*?"
                r"ngx_start_worker_processes\(cycle,\s*ccf->worker_processes,\s*"
                r"NGX_PROCESS_JUST_RESPAWN\);.*?"
                r"ngx_xquic_reload_flag\s*=\s*0;",
                re.DOTALL,
            ),
        )
        self.assertIn(
            "ngx_signal_value(NGX_RECONFIGURE_SIGNAL)",
            master_fn,
        )
        self.assertIn(
            "ngx_xquic_add_reload_intercom_socket_event();",
            worker_fn,
        )
        self.assertIn(
            "c->read->handler = ngx_http_xquic_read_handler;",
            sources["xquic_http"],
        )

    def test_patch_omission_controls(self):
        """Reverting each fix hunk individually must fail the C unit suite."""
        base_sources = load_production_sources()
        omissions = [
            (
                "NGX_CMD_RECONF omits ngx_xquic_read_reload_queue_flag",
                "process_cycle",
                "        case NGX_CMD_RECONF:\n"
                "            ngx_quit = 1;\n"
                "            ngx_reconfigure = 1;\n"
                "            ngx_xquic_read_reload_queue_flag = 1;\n"
                "            break;",
                "        case NGX_CMD_RECONF:\n"
                "            ngx_quit = 1;\n"
                "            ngx_reconfigure = 1;\n"
                "            break;",
            ),
            (
                "ngx_signal_worker_processes omits NGX_RECONFIGURE_SIGNAL mapping",
                "process_cycle",
                "    case ngx_signal_value(NGX_RECONFIGURE_SIGNAL):\n"
                "        ch.command = NGX_CMD_RECONF;\n"
                "        break;",
                "    case ngx_signal_value(NGX_RECONFIGURE_SIGNAL):\n"
                "        ch.command = 0;\n"
                "        break;",
            ),
            (
                "worker NGX_RECONFIGURE_SIGNAL fallback omitted",
                "process",
                "        case ngx_signal_value(NGX_RECONFIGURE_SIGNAL):\n"
                "            ngx_quit = 1;\n"
                "            ngx_reconfigure = 1;\n"
                "            ngx_xquic_read_reload_queue_flag = 1;\n"
                '            action = ", shutting down for reload";\n'
                "            break;",
                "        case ngx_signal_value(NGX_RECONFIGURE_SIGNAL):\n"
                '            action = ", ignoring";\n'
                "            break;",
            ),
            (
                "ngx_test_config guard omitted in ngx_http_xquic_module_init",
                "xquic_mod",
                "    if (ngx_test_config) {\n"
                "        /* do not unlink/rebind reload sockets of a running instance */\n"
                "        return NGX_OK;\n"
                "    }",
                "    if (0 && ngx_test_config) {\n"
                "        return NGX_OK;\n"
                "    }",
            ),
            (
                "xquic_ls restricted to reuseport-only listeners",
                "intercom",
                "if (ls[i].xquic && (!ls[i].reuseport || ls[i].worker == ngx_worker))",
                "if (ls[i].reuseport && ls[i].xquic && ls[i].worker == ngx_worker)",
            ),
            (
                "ngx_close_listening_sockets closes non-reuseport xquic fd",
                "connection",
                "            if (ngx_process == NGX_PROCESS_WORKER\n"
                "                && (!ls[i].reuseport || ls[i].worker == ngx_worker))",
                "            if (ls[i].reuseport\n"
                "                && ngx_process == NGX_PROCESS_WORKER\n"
                "                && ls[i].worker == ngx_worker)",
            ),
            (
                "ngx_xquic_intercom_exit skips reload_conn event deletion",
                "intercom",
                "            if (g_intercom_ctx->reload_conn->read\n"
                "                && g_intercom_ctx->reload_conn->read->active)\n"
                "            {\n"
                "                ngx_del_event(g_intercom_ctx->reload_conn->read,\n"
                "                              NGX_READ_EVENT, 0);\n"
                "            }",
                "            /* omitted reload_conn event deletion */",
            ),
            (
                "ngx_http_xquic_read_handler ignores c->close on shutdown timeout",
                "xquic_http",
                "    if (c->close) {\n"
                "        c->read->handler = ngx_http_empty_handler;\n"
                "        ngx_http_xquic_close_connection(c);\n"
                "    }",
                "    (void) c;",
            ),
        ]

        for label, key, old, new in omissions:
            with self.subTest(omission=label):
                mutated = dict(base_sources)
                self.assertIn(old, mutated[key], "target snippet missing for: %s" % label)
                mutated[key] = mutated[key].replace(old, new, 1)
                inc = build_extracted_inc(mutated)
                res = compile_and_run(inc)
                self.assertNotEqual(
                    res.returncode,
                    0,
                    "omission '%s' unexpectedly passed unit tests:\n%s"
                    % (label, res.stdout),
                )


if __name__ == "__main__":
    unittest.main()
