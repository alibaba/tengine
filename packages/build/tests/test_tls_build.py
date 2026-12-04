#!/usr/bin/env python3

# Exercise the real dependency builder with tiny archives and command stubs.
# No compiler, network access or third-party dependency build is required.

import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile
import unittest

ROOT = Path(os.environ.get("TENGINE_TEST_SOURCE_ROOT", Path(__file__).resolve().parents[3]))

STUB = '''#!/usr/bin/env python3
import os
from pathlib import Path
import sys
name = Path(sys.argv[0]).name
args = sys.argv[1:]
if name == "cmake" and args == ["--version"]:
    print("cmake version 3.25.1")
    sys.exit(0)
if name == "cc":
    print("gcc version 12")
    sys.exit(0)
if "-C" in args:
    os.chdir(args[args.index("-C") + 1])
with open(os.environ["COMMAND_LOG"], "a") as log:
    log.write(name + " " + " ".join(args) + "\\n")
if os.environ.get("FAIL_TARGET") in args:
    sys.exit(1)
if "build_libs" in args:
    Path("libssl.a").write_text("ssl")
    Path("libcrypto.a").write_text("crypto")
if "xquic" in args:
    Path("libxquic.so").write_text("xquic")
if "clean" in args:
    for lib in ("libssl.a", "libcrypto.a"):
        Path(lib).unlink(missing_ok=True)
'''


class TLSBuildTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        scripts = self.root / "packages/build"
        scripts.mkdir(parents=True)
        shutil.copy(ROOT / "packages/build/build-deps.sh", scripts)
        (scripts / "deps.env").write_text(
            'TENGINE_DEP_IDS="tongsuo xquic"\n'
            'dep_tongsuo="test/Tongsuo 8.5.0 Tongsuo-8.5.0 unused"\n'
            'dep_xquic="test/xquic v1.9.8 xquic-1.9.8 unused"\n')
        self.src = self.root / "dist/deps"
        self.src.mkdir(parents=True)
        self.work = self.root / "dist/deps-build"
        self.tls = self.work / "Tongsuo-8.5.0"
        self.xqc = self.work / "xquic-1.9.8/build"
        self.log = self.root / "commands.log"
        bindir = self.root / "bin"
        bindir.mkdir()
        for name in ("make", "cmake", "cc"):
            path = bindir / name
            path.write_text(STUB)
            path.chmod(0o755)
        # Prevent an installed cmake3 from bypassing the cmake stub.
        (bindir / "cmake3").write_text('#!/bin/sh\nexit 1\n')
        (bindir / "cmake3").chmod(0o755)
        self.env = dict(os.environ, PATH=f"{bindir}:{os.environ['PATH']}",
                        COMMAND_LOG=str(self.log), CC="cc", TENGINE_DEP_CFLAGS="")
        for name, tag, directory in (("tongsuo", "8.5.0", "Tongsuo-8.5.0"),
                                     ("xquic", "v1.9.8", "xquic-1.9.8")):
            tree = self.root / "archives" / directory
            tree.mkdir(parents=True)
            (tree / "LICENSE").write_text("test license\n")
            (tree / "include").mkdir()
            if name == "tongsuo":
                config = tree / "config"
                config.write_text('#!/bin/sh\nprintf "config %s\\n" "$*" >> "$COMMAND_LOG"\n')
                config.chmod(0o755)
            with tarfile.open(self.src / f"{name}-{tag}.tar.gz", "w:gz") as archive:
                archive.add(tree, arcname=directory)
        self.script = scripts / "build-deps.sh"

    def run_builder(self, *args, success=True):
        result = subprocess.run(["sh", str(self.script), "--without-lua", *args],
                                env=self.env, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=15)
        if success:
            self.assertEqual(result.returncode, 0, result.stdout)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout)
        return result.stdout

    def test_fresh_build_matches_tengine_tls_lock_abi(self):
        self.run_builder()
        commands = self.log.read_text()
        config = next(line.split() for line in commands.splitlines()
                      if line.startswith("config "))
        for flag in ("enable-ntls", "no-shared", "no-threads", "no-tests", "-fPIC"):
            self.assertIn(flag, config)
        self.assertIn("no-shared no-threads", (ROOT / "auto/lib/openssl/make").read_text())
        self.assertIn(f"-DSSL_LIB_PATH={self.tls}/libssl.a;{self.tls}/libcrypto.a", commands)
        self.assertTrue((self.tls / ".tengine-no-threads").is_file())
        self.assertTrue((self.xqc / ".tengine-no-threads").is_file())
        self.assertTrue((self.tls / ".tengine-cleaned").is_file())
        self.assertEqual((self.work / "staging/usr/lib/tengine/libxquic.so").read_text(), "xquic")

    def test_fixed_cache_is_reusable(self):
        self.run_builder()
        before = self.log.read_text()
        self.run_builder()
        self.assertEqual(before, self.log.read_text())

    def test_old_tls_archive_is_rejected(self):
        self.tls.mkdir(parents=True)
        (self.tls / "libssl.a").touch()
        self.assertIn("fresh --workdir", self.run_builder(success=False))

    def test_old_cleaned_tls_tree_is_rejected(self):
        self.tls.mkdir(parents=True)
        (self.tls / ".tengine-cleaned").touch()
        self.assertIn("fresh --workdir", self.run_builder(success=False))

    def test_old_xquic_library_is_rejected(self):
        self.run_builder()
        (self.xqc / ".tengine-no-threads").unlink(missing_ok=True)
        self.assertIn("xquic cache", self.run_builder(success=False))

    def test_failed_tls_build_is_not_marked_safe(self):
        self.env["FAIL_TARGET"] = "build_libs"
        self.run_builder(success=False)
        self.assertFalse((self.tls / ".tengine-no-threads").exists())

    def test_failed_xquic_build_is_not_marked_safe(self):
        self.env["FAIL_TARGET"] = "xquic"
        self.run_builder(success=False)
        self.assertFalse((self.xqc / ".tengine-no-threads").exists())

    def test_tls_only_build(self):
        self.run_builder("--without-xquic")
        self.assertNotIn("cmake ", self.log.read_text())
        self.assertIn("TENGINE_WITH_XQUIC=no", (self.work / "deps-env.sh").read_text())

    def test_xquic_without_tls_is_rejected(self):
        self.assertIn("cannot be combined", self.run_builder("--without-tongsuo", success=False))

    def test_relative_paths_and_custom_staging(self):
        staging = self.root / "staging"
        self.run_builder("--env-relative-to", str(self.root), "--staging", str(staging),
                         "--libdir", "/usr/lib64/tengine", "--jobs", "2")
        env = (self.work / "deps-env.sh").read_text()
        self.assertIn("TENGINE_TONGSUO_SRC=dist/deps-build/Tongsuo-8.5.0", env)
        self.assertIn("TENGINE_XQUIC_RPATH=/usr/lib64/tengine", env)
        self.assertTrue((staging / "usr/lib64/tengine/libxquic.so").is_file())


class TLSReleaseCoverageTest(unittest.TestCase):
    def read(self, path):
        return (ROOT / path).read_text()

    def full_source_example(self):
        doc = self.read("packages/build/README.en.md").split("#### Release Module Set\n", 1)[1]
        return next(block for block in re.findall(r"```sh\n(.*?)```", doc, re.S)
                    if "build-deps.sh" in block)

    def job(self, workflow, name):
        return re.search(rf"^  {name}:\n(.*?)(?=^  [\w-]+:|\Z)",
                         workflow, re.M | re.S).group(1)

    def test_all_release_targets_have_both_native_installations(self):
        result = subprocess.run(["sh", str(ROOT / "packages/build/build.sh"), "--print-matrix"],
                                check=True, capture_output=True, text=True, timeout=10)
        entries = json.loads(result.stdout)["include"]
        builder = self.read("packages/build/build.sh")
        targets = re.search(r'^ALL_TARGETS="([^"]+)"', builder, re.M).group(1).split()
        pairs = {(entry["target"], entry["arch"]) for entry in entries}
        self.assertEqual(len(entries), len(pairs))
        self.assertEqual(pairs, {(target, arch) for target in targets
                                for arch in ("x86_64", "aarch64")})
        for entry in entries:
            with self.subTest(**entry):
                mapping = re.search(rf'{entry["target"]}\)\s*echo "([^|]+)\|([^"]+)"', builder)
                self.assertIsNotNone(mapping)
                image, kind = mapping.groups()
                self.assertEqual(entry["image"], image)
                self.assertEqual(entry["kind"], "rpm" if kind == "sles" else kind)

    def test_matrix_action_rejects_extra_arguments_without_creating_output(self):
        with tempfile.TemporaryDirectory() as directory:
            outdir = Path(directory) / "unused"
            result = subprocess.run(["sh", str(ROOT / "packages/build/build.sh"),
                                     "--print-matrix", "--outdir", str(outdir)],
                                    capture_output=True, text=True, timeout=10)
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(outdir.exists())

    def test_every_recipe_consumes_the_shared_tls_builder(self):
        for path in ("packages/build/rpm/tengine.spec", "packages/build/deb/debian/rules",
                     "packages/build/apk/APKBUILD", "Dockerfile", "Dockerfile.alpine"):
            with self.subTest(path=path):
                recipe = self.read(path)
                self.assertIn("sh packages/build/build-deps.sh", recipe)
                self.assertIn("deps-env.sh", recipe)
                self.assertIn("packages/build/configure-args.sh --print-openssl-opt", recipe)
                self.assertNotIn("-DSSL_LIB_PATH", recipe)
                self.assertNotRegex(recipe, r"\./config\s.*no-shared")

    def test_package_release_requires_the_complete_handshake_matrix(self):
        workflow = self.read(".github/workflows/package.yml")
        matrix = "matrix: ${{ fromJSON(needs.prepare.outputs.matrix) }}"
        for name in ("package", "verify"):
            job = self.job(workflow, name)
            self.assertIn(matrix, job)
            self.assertNotIn("continue-on-error", job)
        verify = self.job(workflow, "verify")
        self.assertIn("needs: [prepare, package]", verify)
        self.assertIn("test_tls_repeated_handshakes.py", verify)
        self.assertIn("--image tengine-package-verify", verify)
        self.assertIn("zypper --non-interactive", verify)
        self.assertIn("yum -y install", verify)
        self.assertIn("archive.debian.org", verify)
        self.assertIn("needs: [package, verify]", self.job(workflow, "release"))
        prepare = self.job(workflow, "prepare")
        self.assertIn("packages/build/build.sh --print-matrix", prepare)
        self.assertIn("matrix: ${{ steps.matrix.outputs.value }}", prepare)

    def test_all_image_variants_are_checked_before_release_tags_move(self):
        workflow = self.read(".github/workflows/docker.yml")
        build = self.job(workflow, "build")
        self.assertIn("flavor: [debian, alpine]", build)
        self.assertIn("arch: [amd64, arm64]", build)
        pushed = build[build.index("- name: verify pushed digests before tagging"):
                       build.index("- name: record digests")]
        for step in ("push", "push_perl"):
            self.assertIn(f"steps.{step}.outputs.digest", pushed)
        local = build[build.index("- name: verify the local images"):]
        self.assertIn("verify-image.sh tengine-local:test\n", local)
        self.assertIn("verify-image.sh tengine-local:test-perl --variant perl", local)
        self.assertIn("HTTP3_PYTHON:", pushed)
        self.assertIn("HTTP3_PYTHON:", local)
        self.assertIn("needs: [meta, build]", self.job(workflow, "manifest"))
        verify = self.job(workflow, "verify")
        for dimension in ("flavor: [debian, alpine]", "arch: [amd64, arm64]",
                          "variant: [default, perl]"):
            self.assertIn(dimension, verify)
        self.assertIn("test_tls_repeated_handshakes.py", self.read(".github/scripts/verify-image.sh"))

    def test_source_handshake_jobs_pass_the_actual_lua_runtime_path(self):
        for path, job, lualib in (
                (".github/workflows/compiler-warnings.yml", "strict-release",
                 'lualib="$PWD/dist/deps-build/staging$TENGINE_LUALIB_DIR"'),
                (".github/workflows/test-ntls.yml", "build-and-test",
                 "lualib=/usr/local/lib/lua")):
            with self.subTest(path=path):
                config = self.job(self.read(path), job)
                self.assertIn(lualib, config)
                self.assertIn('test -f "$lualib/resty/core.lua"', config)
                self.assertIn('test -f "$lualib/resty/lrucache.lua"', config)
                self.assertIn('--lua-package-path "$lualib/?.lua;$lualib/?/init.lua;;"', config)
                self.assertIn("test_tls_repeated_handshakes_unit.py", config)
                self.assertNotIn("continue-on-error", config)

    def test_package_perl_config_keeps_the_required_lua_runtime_path(self):
        verify = self.job(self.read(".github/workflows/package.yml"), "verify")
        perl_config = verify[verify.index('mod=$(ls /usr/lib*/tengine/modules/'):
                             verify.index('/usr/sbin/tengine -t -c /tmp/perl.conf')]
        self.assertIn("lua_package_path", perl_config)
        self.assertIn("/usr/share/tengine/lualib/?.lua", perl_config)
        self.assertNotIn("lua_load_resty_core", perl_config)

    def test_package_install_shell_and_full_source_example_parse(self):
        workflow = self.read(".github/workflows/package.yml")
        verify = self.job(workflow, "verify")
        snippet = re.search(r"run: \|\n(.*?)\n      - name:", verify, re.S).group(1)
        # Check the outer shell and the script passed through docker sh -euc.
        inner = snippet[snippet.index("sh -euc '") + len("sh -euc '"):snippet.rindex("'")]
        for shell in (snippet, inner):
            shell = re.sub(r"\$\{\{.*?\}\}", "rpm", shell)
            result = subprocess.run(["sh", "-n"], input=shell, capture_output=True,
                                    text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stderr)
        source = self.full_source_example()
        self.assertIn('build_dir=$(mktemp -d', source)
        self.assertIn('objs_dir=$(mktemp -d "$PWD/objs-full.XXXXXX")', source)
        self.assertIn('--builddir="$objs_dir"', source)
        self.assertIn('"$objs_dir/nginx" -V', source)
        self.assertIn('LD_LIBRARY_PATH=', source)
        self.assertIn('export TENGINE_WITH_PERL=yes', source)
        self.assertIn('perl -MTime::Piece -MIPC::Cmd -MExtUtils::Embed -e 1', source)
        self.assertIn('--print-openssl-opt) ${TENGINE_DEP_CFLAGS:-}', source)
        result = subprocess.run(["sh", "-n"], input=source, capture_output=True,
                                text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_full_source_object_layout_matches_perl_xs_relative_paths(self):
        source = self.full_source_example()
        assignments = "\n".join(line for line in source.splitlines()
                                if re.match(r"(?:build_dir|objs_dir)=", line))
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            (root / "dist").mkdir()
            result = subprocess.run(["sh", "-ec", assignments +
                                     '\nprintf "%s\\n%s\\n" "$build_dir" "$objs_dir"'],
                                    cwd=root, check=True, capture_output=True,
                                    text=True, timeout=10)
            dependencies, objects = map(Path, result.stdout.splitlines())
            self.assertEqual(dependencies.parent, root / "dist")
            self.assertEqual(objects.parent, root)
            perl_dir = objects / "src/http/modules/perl"
            self.assertEqual((perl_dir / "../../../../../src/core/nginx.h").resolve(),
                             root / "src/core/nginx.h")
        for path in ("packages/build/README.md", "packages/build/README.en.md"):
            self.assertIn("`objs-full.*`", self.read(path))

    def test_root_readme_translation_preserves_commands_and_links(self):
        english = self.read("README.markdown")
        chinese = self.read("README.cn.markdown")

        def shell_blocks(doc):
            doc = re.sub(r"(?m)^> ?", "", doc)
            return re.findall(r"```bash\n(.*?)```", doc, re.S)

        blocks = shell_blocks(english)
        self.assertEqual(len(blocks), 3)
        self.assertEqual(shell_blocks(chinese), blocks)
        for block in blocks:
            result = subprocess.run(["sh", "-n"], input=block, capture_output=True,
                                    text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(re.findall(r"(?m)^(#{2,4}) ", chinese),
                         re.findall(r"(?m)^(#{2,4}) ", english))
        self.assertEqual(len(re.findall(r"(?m)^\* ", chinese)),
                         len(re.findall(r"(?m)^\* ", english)))
        baseline = re.search(r"(?m)^\* All features of (nginx-[\d.]+) are inherited, "
                             r"i\.e\., it is 100% compatible with nginx\.$", english)
        self.assertIsNotNone(baseline)
        self.assertIn(baseline.group(1), chinese)
        self.assertIn("[English](README.markdown)", chinese)
        self.assertIn("(README.cn.markdown)", english)
        for asset in re.findall(r'(?:href|src)="([^"]+)"', english):
            self.assertIn(asset, chinese)
        for target in re.findall(r"\]\(([^)\s]+)\)", chinese):
            if "://" not in target:
                self.assertTrue((ROOT / target.split("#", 1)[0]).is_file(), target)

    def test_english_guides_preserve_build_commands_and_parse(self):
        module = "modules/ngx_http_xquic_module/README"
        chinese = re.search(r"```shell\n(.*?)```", self.read(f"{module}.md"), re.S).group(1)
        english = re.search(r"```shell\n(.*?)```", self.read(f"{module}.en.md"), re.S).group(1)

        def commands(snippet):
            return [line.strip() for line in snippet.splitlines()
                    if line.strip() and not line.lstrip().startswith("#")]

        self.assertEqual(commands(chinese), commands(english))
        for path in (f"{module}.en.md", "packages/build/README.en.md"):
            with self.subTest(path=path):
                guide = self.read(path)
                self.assertIn("[\u7b80\u4f53\u4e2d\u6587](README.md)", guide)
                for snippet in re.findall(r"```(?:sh|shell|bash)\n(.*?)```", guide, re.S):
                    result = subprocess.run(["sh", "-n"], input=snippet,
                                            capture_output=True, text=True, timeout=10)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertNotRegex(snippet, r"[\u4e00-\u9fff]")
        build_guide = self.read("packages/build/README.en.md")
        for tag in re.findall(r'^dep_\w+="\S+ (\S+) \S+ \S+"$',
                              self.read("packages/build/deps.env"), re.M):
            self.assertIn(f"`{tag}`", build_guide)
        self.assertIn("TENGINE_WITH_PERL=yes", build_guide)
        self.assertIn("libperl-dev", build_guide)
        self.assertIn("TENGINE_DEP_CFLAGS", build_guide)
        self.assertIn("Time::Piece", build_guide)

    def test_rpm_tls_build_declares_split_perl_time_piece(self):
        spec = self.read("packages/build/rpm/tengine.spec")
        tls_requirements = spec.split("%if %{with tongsuo}", 1)[1].split(
            "# Only used when built --without tongsuo", 1)[0]
        self.assertIn("BuildRequires:  perl(Time::Piece)", tls_requirements)
        bootstrap = self.read("packages/build/build.sh")
        self.assertIn('"perl(IPC::Cmd)" "perl(lib)" "perl(Time::Piece)"', bootstrap)
        self.assertIn("perl-core perl-devel", bootstrap)

    def test_default_source_build_uses_system_ssl_without_xquic(self):
        result = subprocess.run(["sh", "-c", '. ./auto/options; '
                                 'printf "%s\\n" "$HTTP_SSL" "$OPENSSL" "$NGX_ADDONS" '
                                 '"$HTTP_LUA" "$XQUIC_INC" "$XQUIC_LIB"'],
                                cwd=ROOT, check=True, capture_output=True, text=True, timeout=10,
                                env={"PATH": os.environ["PATH"]})
        self.assertEqual(result.stdout.splitlines(), ["YES", "NONE", "", "NO", "", ""])
        self.assertIn('ngx_feature_libs="-lssl -lcrypto', self.read("auto/lib/openssl/conf"))
        self.assertNotIn("xquic", self.read("packages/debian/rules"))

    def test_manual_xquic_instructions_use_matching_tls_and_clean_objects(self):
        doc = self.read("modules/ngx_http_xquic_module/README.md")
        snippet = re.search(r"```shell\n(.*?)```", doc, re.S).group(1)
        self.assertIn("enable-ntls no-shared no-threads no-tests -fPIC", snippet)
        self.assertIn("make -C ../../Tongsuo-8.5.0 clean", snippet)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            bindir = root / "bin"
            bindir.mkdir()
            log = root / "commands.log"
            for name in ("wget", "tar", "git", "cmake", "make"):
                path = bindir / name
                path.write_text(STUB)
                path.chmod(0o755)
            for name in ("Tongsuo-8.5.0", "xquic-1.9.8", "tengine"):
                (root / name).mkdir()
            for name, command in (("Tongsuo-8.5.0/config", "tls-config"),
                                  ("tengine/configure", "tengine-config")):
                path = root / name
                path.write_text(f'#!/bin/sh\nprintf "{command} %s\\n" "$*" >> "$COMMAND_LOG"\n')
                path.chmod(0o755)
            result = subprocess.run(["sh", "-e"], input=snippet, cwd=root,
                                    env=dict(os.environ, PATH=f"{bindir}:{os.environ['PATH']}",
                                             COMMAND_LOG=str(log)),
                                    capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            commands = log.read_text()
            self.assertIn(f"-DSSL_LIB_PATH={root}/Tongsuo-8.5.0/libssl.a;"
                          f"{root}/Tongsuo-8.5.0/libcrypto.a", commands)
            self.assertLess(commands.index("make -C"), commands.index("tengine-config"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
