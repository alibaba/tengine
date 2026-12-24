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
        "proc": ROOT / "src/proc/ngx_proc.c",
        "connection": ROOT / "src/core/ngx_connection.c",
        "xquic_mod": ROOT / "modules/ngx_http_xquic_module/ngx_http_xquic_module.c",
        "xquic_http": ROOT / "modules/ngx_http_xquic_module/ngx_http_xquic.c",
        "v3_stream": ROOT / "modules/ngx_http_xquic_module/ngx_http_v3_stream.c",
        "xquic": ROOT / "modules/ngx_http_xquic_module/ngx_xquic.c",
        "xquic_recv": ROOT / "modules/ngx_http_xquic_module/ngx_xquic_recv.c",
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
            r"^static void\nngx_xquic_prereload_worker_processes\(",
        ),
        extract_function(
            sources["process_cycle"],
            r"^static void\nngx_channel_handler\(",
        ),
        extract_function(
            sources["proc"],
            r"^static void\nngx_procs_channel_handler\(",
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
            r"^static char \*\nngx_http_xquic_check_intercom_paths\(",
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
            r"^void[ \t]*\nngx_http_v3_conn_handshake_finished\(",
        ),
        extract_function(
            sources["xquic_http"],
            r"^void\nngx_http_xquic_close_connection\(",
        ),
        extract_function(
            sources["xquic_http"],
            r"^void\nngx_http_v3_check_idle_and_exit\(",
        ),
        extract_function(
            sources["xquic_http"],
            r"^static void\nngx_http_xquic_read_handler\(",
        ),
        extract_function(
            sources["v3_stream"],
            r"^static ngx_http_v3_stream_t \*\nngx_http_v3_create_stream\(",
        ),
        extract_function(
            sources["xquic"],
            r"^ngx_int_t\nngx_xquic_intercom_packet_dispatch\(",
        ),
        extract_function(
            sources["xquic_recv"],
            r"^void\nngx_xquic_recv_from_reload_intercom\(",
        ),
        extract_function(
            sources["intercom"],
            r"^static ngx_int_t\nngx_xquic_intercom_set_sun_path\(",
        ),
        extract_function(
            sources["intercom"],
            r"^void\nngx_xquic_close_listening\(",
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
            *extra_cflags,
            "-Wno-unused-parameter",
            "-Werror",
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


def check_master_worker_wiring(sources):
    master_fn = extract_function(
        sources["process_cycle"],
        r"^void\nngx_master_process_cycle\(",
    )
    worker_fn = extract_function(
        sources["process_cycle"],
        r"^static void\nngx_worker_process_cycle\(",
    )
    matches = re.findall(
        r"ngx_xquic_prereload_worker_processes\(cycle\);\s*"
        r"ngx_xquic_reload_flag\s*=\s*1;\s*#endif\s*"
        r"ngx_start_worker_processes\(cycle,\s*ccf->worker_processes,\s*"
        r"NGX_PROCESS_JUST_RESPAWN\);\s*#if \(T_NGX_XQUIC\)\s*"
        r"ngx_xquic_reload_flag\s*=\s*0;",
        master_fn,
        re.DOTALL,
    )
    just_respawns = re.findall(
        r"ngx_start_worker_processes\(cycle,\s*ccf->worker_processes,\s*"
        r"NGX_PROCESS_JUST_RESPAWN\);",
        master_fn,
        re.DOTALL,
    )
    if not just_respawns or len(matches) != len(just_respawns):
        raise AssertionError(
            "every master reload path must prereload workers and bracket spawn with ngx_xquic_reload_flag"
        )
    if "ngx_signal_value(NGX_SHUTDOWN_SIGNAL)" not in master_fn:
        raise AssertionError("master must keep standard NGX_SHUTDOWN_SIGNAL for old processes")
    if "ngx_xquic_add_reload_intercom_socket_event();" not in worker_fn:
        raise AssertionError("worker cycle must invoke ngx_xquic_add_reload_intercom_socket_event()")
    if "c->read->handler = ngx_http_xquic_read_handler;" not in sources["xquic_http"]:
        raise AssertionError("xquic connection must install ngx_http_xquic_read_handler")
    init_conf_fn = extract_function(
        sources["xquic_mod"],
        r"^static char \*\nngx_http_xquic_init_main_conf\(",
    )
    if "ngx_http_xquic_check_intercom_paths(cf, qmcf)" not in init_conf_fn:
        raise AssertionError(
            "ngx_http_xquic_init_main_conf must invoke ngx_http_xquic_check_intercom_paths()"
        )
    master_init_fn = extract_function(
        sources["intercom"],
        r"^ngx_int_t[ \t]*\nngx_xquic_intercom_master_init_ctx\(",
    )
    if not re.search(
        r"g_intercom_ctx\s*&&\s*\(\s*g_intercom_ctx->reload_socket_path\.len",
        master_init_fn,
    ):
        raise AssertionError(
            "ngx_xquic_intercom_master_init_ctx must preserve bound reload_socket_path as fallback"
        )
    fallback_m = re.search(
        r"if\s*\(\s*g_intercom_ctx\s*&&\s*\(\s*g_intercom_ctx->reload_socket_path\.len.*?ctx->reload_socket_path\.len",
        master_init_fn,
        re.DOTALL,
    )
    if not fallback_m or "return NGX_ERROR" in fallback_m.group(0):
        raise AssertionError(
            "init_module fallback must not return NGX_ERROR on reload path mismatch (would exit(1) master)"
        )
    raw_sun_copies = re.findall(r"ngx_memcpy\([^;]*sun_path", sources["intercom"])
    if len(raw_sun_copies) != 1:
        raise AssertionError(
            "all sun_path writes in ngx_xquic_intercom.c must go through ngx_xquic_intercom_set_sun_path"
        )


class TestXquicReloadUnit(unittest.TestCase):
    def test_production_functions(self):
        """Production reload functions compile cleanly and pass all checks."""
        sources = load_production_sources()
        inc = build_extracted_inc(sources)
        res = compile_and_run(inc)
        self.assertEqual(res.returncode, 0, res.stdout)
        self.assertIn("all xquic reload unit tests passed", res.stdout)

    def test_master_worker_reload_wiring(self):
        """Master prereload/reload_flag wiring and single-hunk omission checks."""
        sources = load_production_sources()
        check_master_worker_wiring(sources)

        wiring_omissions = [
            (
                "master omits ngx_xquic_prereload_worker_processes",
                "process_cycle",
                "            ngx_xquic_prereload_worker_processes(cycle);\n"
                "            ngx_xquic_reload_flag = 1;",
                "            ngx_xquic_reload_flag = 1;",
            ),
            (
                "master omits ngx_xquic_reload_flag = 0 reset",
                "process_cycle",
                "            ngx_xquic_reload_flag = 0;\n#endif\n"
                "            ngx_start_cache_manager_processes(cycle, 1);",
                "#endif\n            ngx_start_cache_manager_processes(cycle, 1);",
            ),
            (
                "worker omits ngx_xquic_add_reload_intercom_socket_event call",
                "process_cycle",
                "            ngx_xquic_add_reload_intercom_socket_event();",
                "            /* omitted */",
            ),
            (
                "init_main_conf omits ngx_http_xquic_check_intercom_paths call",
                "xquic_mod",
                "    if (ngx_http_xquic_check_intercom_paths(cf, qmcf) != NGX_CONF_OK) {\n"
                "        return NGX_CONF_ERROR;\n"
                "    }",
                "    /* omitted */",
            ),
            (
                "master_init_ctx returns fatal NGX_ERROR on reload path mismatch",
                "intercom",
                "        ngx_log_error(NGX_LOG_ERR, cycle->log, 0,\n"
                "                      \"|xquic|xquic_intercom_reload_socket_path changed across \"\n"
                "                      \"reload, keeping existing path|before:%V, after:%V|\",\n"
                "                      &g_intercom_ctx->reload_socket_path,\n"
                "                      &qmcf->intercom_reload_socket_path);",
                "        ngx_log_error(NGX_LOG_EMERG, cycle->log, 0, \"changed\");\n"
                "        return NGX_ERROR;",
            ),
        ]
        for label, key, old, new in wiring_omissions:
            with self.subTest(omission=label):
                mutated = dict(sources)
                self.assertIn(old, mutated[key], "target missing for: %s" % label)
                mutated[key] = mutated[key].replace(old, new, 1)
                with self.assertRaises(AssertionError):
                    check_master_worker_wiring(mutated)

    def test_patch_omission_controls(self):
        """Reverting each fix hunk individually must fail the C unit suite."""
        base_sources = load_production_sources()
        omissions = [
            (
                "NGX_CMD_XQUIC_PRERELOAD omits ngx_xquic_read_reload_queue_flag",
                "process_cycle",
                "        case NGX_CMD_XQUIC_PRERELOAD:\n"
                "            if (ngx_process == NGX_PROCESS_WORKER) {\n"
                "                ngx_xquic_read_reload_queue_flag = 1;\n"
                "            }\n"
                "            break;",
                "        case NGX_CMD_XQUIC_PRERELOAD:\n"
                "            break;",
            ),
            (
                "NGX_CMD_XQUIC_PRERELOAD does not guard NGX_PROCESS_WORKER",
                "process_cycle",
                "            if (ngx_process == NGX_PROCESS_WORKER) {\n"
                "                ngx_xquic_read_reload_queue_flag = 1;\n"
                "            }",
                "            ngx_xquic_read_reload_queue_flag = 1;",
            ),
            (
                "ngx_xquic_prereload_worker_processes marks exiting=1 prematurely",
                "process_cycle",
                "         * startup window do not overflow net.unix.max_dgram_qlen.\n"
                "         */\n"
                "        ngx_write_channel(ngx_processes[i].channel[0],\n"
                "                          &ch, sizeof(ngx_channel_t), cycle->log);",
                "         * startup window do not overflow net.unix.max_dgram_qlen.\n"
                "         */\n"
                "        ngx_write_channel(ngx_processes[i].channel[0],\n"
                "                          &ch, sizeof(ngx_channel_t), cycle->log);\n"
                "        ngx_processes[i].exiting = 1;",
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
                "ngx_close_listening_sockets passes NGX_CLOSE_EVENT on retained xquic fd",
                "connection",
                "                        ngx_del_event(c->read, NGX_READ_EVENT, 0);",
                "                        ngx_del_event(c->read, NGX_READ_EVENT, NGX_CLOSE_EVENT);",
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
                "    if (c->close && (c->error || c->idle)) {\n"
                "        c->read->handler = ngx_http_empty_handler;\n"
                "        ngx_http_xquic_close_connection(c);\n"
                "    }",
                "    (void) c;",
            ),
            (
                "ngx_http_v3_check_idle_and_exit omits exiting post close",
                "xquic_http",
                "    if (ngx_exiting && !h3c->closing) {",
                "    if (0 && ngx_exiting && !h3c->closing) {",
            ),
            (
                "ngx_xquic_recv_from_reload_intercom omits cross-generation PID check",
                "xquic_recv",
                "        if (ngx_xquic_get_worker_id_pid_from_cid(packet, &worker_id, &pid)\n"
                "            == NGX_OK\n"
                "            && pid != ((uint32_t) ngx_pid & 0x3fffff))",
                "        if (0 && ngx_xquic_get_worker_id_pid_from_cid(packet, &worker_id, &pid)\n"
                "            == NGX_OK && pid != (uint32_t) ngx_pid)",
            ),
            (
                "ngx_xquic_prereload_worker_processes omits exited check",
                "process_cycle",
                "            || ngx_processes[i].exiting\n"
                "            || ngx_processes[i].exited\n",
                "            || ngx_processes[i].exiting\n",
            ),
            (
                "ngx_xquic_intercom_set_sun_path allows off-by-one sun_path overflow",
                "intercom",
                "    if (len == 0 || len >= sizeof(addr->sun_path)) {",
                "    if (len == 0 || len > sizeof(addr->sun_path)) {",
            ),
            (
                "ngx_http_v3_create_stream omits fc->close = 0 reset",
                "v3_stream",
                "    fc->idle = 0;\n"
                "    fc->close = 0;",
                "    fc->idle = 0;",
            ),
            (
                "ngx_http_v3_create_stream omits clearing transient h3c->connection->close",
                "v3_stream",
                "        if (!h3c->connection->error) {",
                "        if (0 && !h3c->connection->error) {",
            ),
            (
                "ngx_http_xquic_check_intercom_paths omits sun_path length check",
                "xquic_mod",
                "    if (qmcf->intercom_reload_socket_path.len == 0\n"
                "        || qmcf->intercom_reload_socket_path.len + NGX_INT32_LEN + 1\n"
                "           >= sizeof(((struct sockaddr_un *) 0)->sun_path))",
                "    if (0)",
            ),
            (
                "ngx_http_xquic_check_intercom_paths omits reload path change check",
                "xquic_mod",
                "    if (cf->cycle->old_cycle && !ngx_is_init_cycle(cf->cycle->old_cycle)) {",
                "    if (0 && cf->cycle->old_cycle && !ngx_is_init_cycle(cf->cycle->old_cycle)) {",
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
