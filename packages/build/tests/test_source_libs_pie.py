#!/usr/bin/env python3

# Regression and unit tests ensuring every --with-<lib>=<dir> source-built
# static archive produces position-independent code and links cleanly into a
# PIE executable.

import os
from pathlib import Path
import platform
import re
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(os.environ.get("TENGINE_TEST_SOURCE_ROOT", Path(__file__).resolve().parents[3]))

# Generous subprocess timeouts (matching the other C-toolchain unit tests) so
# transient CI runner VM pauses or cold disk/toolchain loads do not flake a
# single compile/archive/link step while still bounding a genuine hang.
CONFIGURE_TIMEOUT = 120
TOOLCHAIN_TIMEOUT = 60
RUN_TIMEOUT = 30

# Every library directory under auto/lib/ that carries a `make` file. Adding a
# new source-built dependency under auto/lib/<name>/make intentionally fails
# test_all_source_library_make_rules_are_accounted_for until it is covered here.
EXPECTED_SOURCE_LIB_MAKE_DIRS = {
    "jemalloc",
    "libatomic",
    "openssl",
    "pcre",
    "perl",
    "zlib",
}

# Non-trivial C translation unit referencing both a hidden mutable array and
# local read-only string data. On x86_64 ELF, compiling this with -fno-pic
# emits R_X86_64_32S and R_X86_64_32 relocations that the linker rejects when
# producing a PIE (-pie) executable.
LIB_C_TEMPLATE = """\
__attribute__((visibility("hidden"))) int {prefix}_hidden_tab[4] = {{1, 2, 3, 4}};
static const char {prefix}_label[] = "{prefix}-pie-check";

__attribute__((noinline))
const char *
{prefix}_probe(int idx)
{{
    {prefix}_hidden_tab[idx & 3] += 1;
    return {prefix}_label + ({prefix}_hidden_tab[0] & 1);
}}
"""


def write_executable(path: Path, content: str) -> None:
    path.write_text(content)
    path.chmod(0o755)


class SourceLibsPIETest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.work = Path(self.temp.name).resolve()
        self.cc = os.environ.get("CC", "cc")

    def make_source_tree_view(self, name: str = "tengine") -> Path:
        tree = self.work / name
        tree.mkdir()
        for entry in ("configure", "auto", "src", "conf", "html", "man"):
            (tree / entry).symlink_to(ROOT / entry)
        return tree

    def create_synthetic_pcre(self, name: str, is_pcre2: bool) -> Path:
        lib_dir = self.work / name
        (lib_dir / "src").mkdir(parents=True)
        if is_pcre2:
            (lib_dir / "src/pcre2.h.generic").write_text("/* pcre2 generic */\n")
            header_target = "src/pcre2.h"
            la_target = "libpcre2-8.la"
            archive_rel = ".libs/libpcre2-8.a"
            prefix = "pcre2_stub"
        else:
            header_target = "pcre.h"
            la_target = "libpcre.la"
            archive_rel = ".libs/libpcre.a"
            prefix = "pcre1_stub"

        (lib_dir / "lib.c").write_text(LIB_C_TEMPLATE.format(prefix=prefix))
        write_executable(
            lib_dir / "configure",
            f"""#!/bin/sh
set -eu
pic_flag="-fno-pic"
for arg in "$@"; do
    if [ "$arg" = "--with-pic" ]; then
        pic_flag="-fPIC"
    fi
done
case " ${{CFLAGS:-}} " in
    *" -fPIC "*|*" -fPIE "*) pic_flag="-fPIC" ;;
esac
mkdir -p .libs src
printf '/* generated */\\n' > {header_target}
cat <<EOF > Makefile
CC = ${{CC:-cc}}
CFLAGS = ${{CFLAGS:-}} $pic_flag
{la_target}: {archive_rel}
{archive_rel}: lib.c
\tmkdir -p .libs
\t\\$(CC) \\$(CFLAGS) -c lib.c -o .libs/lib.o
\tar rcs {archive_rel} .libs/lib.o
distclean:
\trm -rf .libs {header_target} Makefile
EOF
""",
        )
        return lib_dir

    def create_synthetic_zlib(self, name: str = "zlib-src") -> Path:
        lib_dir = self.work / name
        lib_dir.mkdir()
        (lib_dir / "zlib.h").write_text("/* zlib stub */\n")
        (lib_dir / "lib.c").write_text(LIB_C_TEMPLATE.format(prefix="zlib_stub"))
        # Mirror upstream zlib: a placeholder Makefile with a distclean target
        # is shipped in the unpacked source directory because auto/lib/zlib/make
        # runs `$(MAKE) distclean` unconditionally before `./configure`.
        (lib_dir / "Makefile.in").write_text("distclean:\n\t@true\n")
        (lib_dir / "Makefile").write_text("distclean:\n\t@true\n")
        write_executable(
            lib_dir / "configure",
            """#!/bin/sh
set -eu
pic_flag="-fno-pic"
case " ${CFLAGS:-} " in
    *" -fPIC "*|*" -fPIE "*) pic_flag="" ;;
esac
cat <<EOF > Makefile
CC = ${CC:-cc}
CFLAGS = ${CFLAGS:-} $pic_flag
libz.a: lib.c
\t\\$(CC) \\$(CFLAGS) -c lib.c -o lib.o
\tar rcs libz.a lib.o
distclean:
\trm -f lib.o libz.a
\tcp Makefile.in Makefile
EOF
""",
        )
        return lib_dir

    def create_synthetic_openssl(self, name: str = "openssl-src") -> Path:
        lib_dir = self.work / name
        lib_dir.mkdir()
        (lib_dir / "ssl.c").write_text(LIB_C_TEMPLATE.format(prefix="ssl_stub"))
        (lib_dir / "crypto.c").write_text(LIB_C_TEMPLATE.format(prefix="crypto_stub"))
        write_executable(
            lib_dir / "config",
            f"""#!/bin/sh
set -eu
prefix=""
pic_flag="-fno-pic"
for arg in "$@"; do
    case "$arg" in
        --prefix=*) prefix=${{arg#--prefix=}} ;;
        -fPIC|-fPIE) pic_flag="$arg" ;;
    esac
done
cat <<EOF > Makefile
CC = {self.cc}
CFLAGS = -O2 $pic_flag
PREFIX = $prefix
LIBDIR = lib
all: libssl.a libcrypto.a
libssl.a: ssl.c
\t\\$(CC) \\$(CFLAGS) -c ssl.c -o ssl.o
\tar rcs libssl.a ssl.o
libcrypto.a: crypto.c
\t\\$(CC) \\$(CFLAGS) -c crypto.c -o crypto.o
\tar rcs libcrypto.a crypto.o
install_sw: libssl.a libcrypto.a
\tmkdir -p "\\$(PREFIX)/include/openssl" "\\$(PREFIX)/\\$(LIBDIR)"
\tprintf '/* ssl.h */\\n' > "\\$(PREFIX)/include/openssl/ssl.h"
\tcp libssl.a libcrypto.a "\\$(PREFIX)/\\$(LIBDIR)/"
clean:
\trm -f ssl.o crypto.o libssl.a libcrypto.a
EOF
""",
        )
        return lib_dir

    def create_synthetic_jemalloc(self, name: str = "jemalloc-src") -> Path:
        lib_dir = self.work / name
        lib_dir.mkdir()
        (lib_dir / "jemalloc.c").write_text(LIB_C_TEMPLATE.format(prefix="jemalloc_stub"))
        # Mirror real jemalloc: lib/libjemalloc.a compiles plain .o (non-PIC
        # unless EXTRA_CFLAGS carries -fPIC), while lib/libjemalloc_pic.a
        # compiles .pic.o with PIC_CFLAGS (-fPIC -DPIC) plus EXTRA_CFLAGS.
        write_executable(
            lib_dir / "configure",
            """#!/bin/sh
set -eu
nonpic_flag="-fno-pic"
case " ${EXTRA_CFLAGS:-} " in
    *" -fPIC "*|*" -fPIE "*) nonpic_flag="" ;;
esac
printf '%s\\n' "${EXTRA_CFLAGS:-}" > extra_cflags.recorded
cat <<EOF > Makefile
CC = ${CC:-cc}
CFLAGS = -O3 ${EXTRA_CFLAGS:-}
PIC_CFLAGS = -fPIC -DPIC
all: lib/libjemalloc.a lib/libjemalloc_pic.a
build_lib_static: lib/libjemalloc.a lib/libjemalloc_pic.a
lib/libjemalloc.a: jemalloc.c
\tmkdir -p lib
\t\\$(CC) \\$(CFLAGS) $nonpic_flag -c jemalloc.c -o jemalloc.o
\tar rcs lib/libjemalloc.a jemalloc.o
lib/libjemalloc_pic.a: jemalloc.c
\tmkdir -p lib
\t\\$(CC) \\$(CFLAGS) \\$(PIC_CFLAGS) -c jemalloc.c -o jemalloc.pic.o
\tar rcs lib/libjemalloc_pic.a jemalloc.pic.o
distclean:
\trm -rf lib jemalloc.o jemalloc.pic.o Makefile
EOF
""",
        )
        return lib_dir

    def create_synthetic_libatomic(self, name: str = "libatomic-src") -> Path:
        lib_dir = self.work / name
        (lib_dir / "src").mkdir(parents=True)
        (lib_dir / "src/atomic_ops.c").write_text(LIB_C_TEMPLATE.format(prefix="atomic_stub"))
        # Mirror modern libtool-based libatomic_ops >= 7.4: the static archive
        # in the build tree lives under src/.libs/libatomic_ops.a (not
        # src/libatomic_ops.a), and `make install` populates $prefix/include
        # and $libdir/libatomic_ops.a.
        write_executable(
            lib_dir / "configure",
            """#!/bin/sh
set -eu
prefix=""
libdir=""
for arg in "$@"; do
    case "$arg" in
        --prefix=*) prefix=${arg#--prefix=} ;;
        --libdir=*) libdir=${arg#--libdir=} ;;
    esac
done
[ -n "$libdir" ] || libdir="$prefix/lib"
pic_flag="-fno-pic"
case " ${CFLAGS:-} " in
    *" -fPIC "*|*" -fPIE "*) pic_flag="" ;;
esac
cat <<EOF > Makefile
CC = ${CC:-cc}
CFLAGS = ${CFLAGS:-} $pic_flag
PREFIX = $prefix
LIBDIR = $libdir
all: src/.libs/libatomic_ops.a
src/.libs/libatomic_ops.a: src/atomic_ops.c
\tmkdir -p src/.libs
\t\\$(CC) \\$(CFLAGS) -c src/atomic_ops.c -o src/.libs/atomic_ops.o
\tar rcs src/.libs/libatomic_ops.a src/.libs/atomic_ops.o
install: src/.libs/libatomic_ops.a
\tmkdir -p "\\$(PREFIX)/include" "\\$(LIBDIR)"
\tprintf '/* atomic_ops.h */\\n' > "\\$(PREFIX)/include/atomic_ops.h"
\tcp src/.libs/libatomic_ops.a "\\$(LIBDIR)/libatomic_ops.a"
distclean:
\trm -rf src/.libs Makefile
EOF
""",
        )
        return lib_dir

    def run_cmd(
        self,
        cmd: list[str],
        *,
        timeout: int,
        cwd: Path | None = None,
        env: dict[str, str] | None = None,
    ) -> subprocess.CompletedProcess[str]:
        try:
            return subprocess.run(
                cmd,
                cwd=cwd,
                env=env,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                timeout=timeout,
            )
        except subprocess.TimeoutExpired as exc:
            output = exc.output
            if isinstance(output, bytes):
                output = output.decode("utf-8", errors="replace")
            detail = f"\noutput:\n{output}" if output else ""
            self.fail(f"command timed out after {timeout}s: {cmd}{detail}")

    def run_configure(self, tree: Path, args: list[str], extra_env: dict[str, str] | None = None) -> str:
        env = dict(os.environ, CC=self.cc)
        if extra_env:
            env.update(extra_env)
        else:
            env.pop("CFLAGS", None)
        result = self.run_cmd(
            ["./configure", *args],
            cwd=tree,
            env=env,
            timeout=CONFIGURE_TIMEOUT,
        )
        self.assertEqual(result.returncode, 0, result.stdout)
        return (tree / "objs/Makefile").read_text()

    def test_all_source_library_make_rules_are_accounted_for(self):
        discovered = {path.parent.name for path in (ROOT / "auto/lib").glob("*/make")}
        self.assertEqual(discovered, EXPECTED_SOURCE_LIB_MAKE_DIRS)

    def test_libatomic_system_probe_uses_ao_t_for_gcc14_pointer_type_safety(self):
        conf = (ROOT / "auto/lib/libatomic/conf").read_text()
        self.assertIn('ngx_feature_test="AO_t  n = 0;', conf)
        self.assertNotIn('ngx_feature_test="long  n = 0;', conf)

    def test_configure_emits_pic_build_rules_for_all_source_libraries(self):
        tree = self.make_source_tree_view()
        pcre2 = self.create_synthetic_pcre("pcre2", is_pcre2=True)
        zlib = self.create_synthetic_zlib()
        openssl = self.create_synthetic_openssl()
        jemalloc = self.create_synthetic_jemalloc()
        libatomic = self.create_synthetic_libatomic()

        makefile = self.run_configure(
            tree,
            [
                "--with-http_ssl_module",
                f"--with-pcre={pcre2}",
                f"--with-zlib={zlib}",
                f"--with-openssl={openssl}",
                f"--with-jemalloc={jemalloc}",
                "--with-jemalloc-opt=-DJEMALLOC_EXTRA_TEST=1",
                f"--with-libatomic={libatomic}",
            ],
        )

        # PCRE2: libtool --with-pic + static archive under .libs/
        self.assertIn(f"{pcre2}/.libs/libpcre2-8.a", makefile)
        self.assertRegex(
            makefile,
            rf"cd {re.escape(str(pcre2))} \\\n(?:\t.*\\\n)*\t\./configure --disable-shared --with-pic",
        )

        # zlib: -fPIC injected into ZLIB_OPT / CFLAGS
        self.assertIn(f"{zlib}/libz.a", makefile)
        self.assertRegex(
            makefile,
            rf"cd {re.escape(str(zlib))} \\\n(?:\t.*\\\n)*\t&& CFLAGS=\"-fPIC [^\"]*\" CC=\"\$\(CC\)\" \\\n\t\t\./configure",
        )

        # OpenSSL: explicit -fPIC alongside no-shared no-threads
        self.assertIn(f"{openssl}/.openssl/lib/libssl.a", makefile)
        self.assertIn(f"{openssl}/.openssl/lib/libcrypto.a", makefile)
        self.assertIn(
            f"./config --prefix={openssl}/.openssl no-shared no-threads -fPIC",
            makefile,
        )

        # jemalloc: links libjemalloc_pic.a (never non-PIC libjemalloc.a) and
        # forwards -fPIC + --with-jemalloc-opt via EXTRA_CFLAGS
        self.assertIn(f"{jemalloc}/lib/libjemalloc_pic.a", makefile)
        self.assertNotIn(f"{jemalloc}/lib/libjemalloc.a", makefile)
        self.assertIn(
            'CC="$(CC)" EXTRA_CFLAGS="-fPIC -DJEMALLOC_EXTRA_TEST=1"',
            makefile,
        )
        self.assertIn("$(MAKE) lib/libjemalloc_pic.a", makefile)

        # libatomic_ops: installs into build/ with -fPIC and registers header
        # dependency in CORE_DEPS before compiling core objects
        self.assertIn(f"{libatomic}/build/include/atomic_ops.h", makefile)
        self.assertIn(f"{libatomic}/build/lib/libatomic_ops.a", makefile)
        self.assertNotIn(f"{libatomic}/src/libatomic_ops.a", makefile)
        self.assertIn('CC="$(CC)" CFLAGS="-O2 -fPIC"', makefile)
        self.assertIn(
            f"./configure --prefix={libatomic}/build --libdir={libatomic}/build/lib",
            makefile,
        )

    def test_pcre1_source_directory_enables_pic(self):
        tree = self.make_source_tree_view("tengine-pcre1")
        pcre1 = self.create_synthetic_pcre("pcre1", is_pcre2=False)
        makefile = self.run_configure(
            tree,
            [
                "--without-http",
                f"--with-pcre={pcre1}",
            ],
        )
        self.assertIn(f"{pcre1}/.libs/libpcre.a", makefile)
        self.assertRegex(
            makefile,
            rf"cd {re.escape(str(pcre1))} \\\n(?:\t.*\\\n)*\t\./configure --disable-shared --with-pic",
        )

    def test_preset_environment_cflags_preserves_pic_across_source_libraries(self):
        tree = self.make_source_tree_view("tengine-env-cflags")
        pcre2 = self.create_synthetic_pcre("pcre2-env", is_pcre2=True)
        zlib = self.create_synthetic_zlib("zlib-env")
        openssl = self.create_synthetic_openssl("openssl-env")
        jemalloc = self.create_synthetic_jemalloc("jemalloc-env")
        libatomic = self.create_synthetic_libatomic("libatomic-env")

        makefile = self.run_configure(
            tree,
            [
                "--with-http_ssl_module",
                f"--with-pcre={pcre2}",
                f"--with-zlib={zlib}",
                f"--with-openssl={openssl}",
                f"--with-jemalloc={jemalloc}",
                f"--with-libatomic={libatomic}",
            ],
            extra_env={"CFLAGS": "-O2 -g"},
        )

        self.assertIn("./configure --disable-shared --with-pic", makefile)
        self.assertIn('CFLAGS="-fPIC "', makefile)
        self.assertIn("no-shared no-threads -fPIC", makefile)
        self.assertIn('EXTRA_CFLAGS="-fPIC"', makefile)
        self.assertIn(f"{jemalloc}/lib/libjemalloc_pic.a", makefile)
        self.assertIn('CFLAGS="-O2 -fPIC"', makefile)

    def test_generated_makefile_rules_build_pic_archives_and_link_into_pie(self):
        # First, on x86_64 Linux ELF, verify the negative control: compiling
        # LIB_C_TEMPLATE with -fno-pic and linking with -pie MUST fail with a
        # relocation error, proving the test payload catches missing PIC flags.
        is_linux = sys.platform.startswith("linux")
        pie_compile_flags = ["-fPIE"] if is_linux else []
        pie_link_flags = ["-pie"] if is_linux else ["-Wl,-pie"]

        if is_linux and platform.machine() in ("x86_64", "amd64"):
            bad_c = self.work / "nonpic_control.c"
            bad_o = self.work / "nonpic_control.o"
            bad_a = self.work / "libnonpic_control.a"
            bad_main = self.work / "nonpic_main.c"
            bad_bin = self.work / "nonpic_main"
            bad_c.write_text(LIB_C_TEMPLATE.format(prefix="nonpic_ctrl"))
            bad_main.write_text(
                "extern const char *nonpic_ctrl_probe(int);\n"
                "int main(void) { return nonpic_ctrl_probe(1)[0] == 0; }\n"
            )
            compile_res = self.run_cmd(
                [self.cc, "-O2", "-fno-pic", "-c", str(bad_c), "-o", str(bad_o)],
                timeout=TOOLCHAIN_TIMEOUT,
            )
            self.assertEqual(compile_res.returncode, 0, compile_res.stdout)
            ar_res = self.run_cmd(
                ["ar", "rcs", str(bad_a), str(bad_o)],
                timeout=TOOLCHAIN_TIMEOUT,
            )
            self.assertEqual(ar_res.returncode, 0, ar_res.stdout)
            neg = self.run_cmd(
                [self.cc, *pie_compile_flags, str(bad_main), str(bad_a), *pie_link_flags, "-o", str(bad_bin)],
                timeout=TOOLCHAIN_TIMEOUT,
            )
            self.assertNotEqual(
                neg.returncode,
                0,
                "negative control: -fno-pic static archive unexpectedly linked into -pie binary",
            )

        # Configure Tengine with all source-built libraries and drive the exact
        # objs/Makefile targets Tengine generated.
        tree = self.make_source_tree_view("tengine-pie-link")
        pcre2 = self.create_synthetic_pcre("pcre2-link", is_pcre2=True)
        zlib = self.create_synthetic_zlib("zlib-link")
        openssl = self.create_synthetic_openssl("openssl-link")
        jemalloc = self.create_synthetic_jemalloc("jemalloc-link")
        libatomic = self.create_synthetic_libatomic("libatomic-link")

        self.run_configure(
            tree,
            [
                "--with-http_ssl_module",
                f"--with-pcre={pcre2}",
                f"--with-zlib={zlib}",
                f"--with-openssl={openssl}",
                f"--with-jemalloc={jemalloc}",
                "--with-jemalloc-opt=-O3",
                f"--with-libatomic={libatomic}",
            ],
        )

        # Also exercise the PCRE1 rule via a second configured tree.
        tree_pcre1 = self.make_source_tree_view("tengine-pcre1-link")
        pcre1 = self.create_synthetic_pcre("pcre1-link", is_pcre2=False)
        self.run_configure(
            tree_pcre1,
            [
                "--without-http",
                f"--with-pcre={pcre1}",
            ],
        )

        targets = [
            (tree, f"{pcre2}/.libs/libpcre2-8.a"),
            (tree, f"{zlib}/libz.a"),
            (tree, f"{openssl}/.openssl/include/openssl/ssl.h"),
            (tree, f"{jemalloc}/lib/libjemalloc_pic.a"),
            (tree, f"{libatomic}/build/include/atomic_ops.h"),
            (tree_pcre1, f"{pcre1}/.libs/libpcre.a"),
        ]
        for build_tree, target in targets:
            res = self.run_cmd(
                ["make", "-f", "objs/Makefile", target],
                cwd=build_tree,
                env=dict(os.environ, CC=self.cc),
                timeout=TOOLCHAIN_TIMEOUT,
            )
            self.assertEqual(res.returncode, 0, f"failed building {target}:\n{res.stdout}")

        self.assertEqual(
            (jemalloc / "extra_cflags.recorded").read_text().strip(),
            "-fPIC -O3",
        )

        archives = [
            pcre2 / ".libs/libpcre2-8.a",
            pcre1 / ".libs/libpcre.a",
            zlib / "libz.a",
            openssl / ".openssl/lib/libssl.a",
            openssl / ".openssl/lib/libcrypto.a",
            jemalloc / "lib/libjemalloc_pic.a",
            libatomic / "build/lib/libatomic_ops.a",
        ]
        for archive in archives:
            self.assertTrue(archive.is_file(), f"missing built archive: {archive}")

        # Link every built static archive together into a real PIE binary and
        # run it.
        driver_c = self.work / "pie_driver.c"
        driver_bin = self.work / "pie_driver"
        prefixes = (
            "pcre2_stub",
            "pcre1_stub",
            "zlib_stub",
            "ssl_stub",
            "crypto_stub",
            "jemalloc_stub",
            "atomic_stub",
        )
        decls = "\n".join(f"extern const char *{p}_probe(int);" for p in prefixes)
        calls = "\n    ".join(f"if (!{p}_probe(0)[0]) return 1;" for p in prefixes)
        driver_c.write_text(f"{decls}\nint main(void) {{\n    {calls}\n    return 0;\n}}\n")

        link = self.run_cmd(
            [
                self.cc,
                *pie_compile_flags,
                str(driver_c),
                *(str(a) for a in archives),
                *pie_link_flags,
                "-o",
                str(driver_bin),
            ],
            timeout=TOOLCHAIN_TIMEOUT,
        )
        self.assertEqual(link.returncode, 0, f"PIE link failed:\n{link.stdout}")

        run = self.run_cmd([str(driver_bin)], timeout=RUN_TIMEOUT)
        self.assertEqual(run.returncode, 0, run.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
