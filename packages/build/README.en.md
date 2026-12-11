# Tengine Packages and Container Images

English | [简体中文](README.md)

Build native Tengine packages and container images from the current source tree.
All platforms and images share the configure argument generator
([configure-args.sh](configure-args.sh)), keeping the default core module set and
FHS layout consistent. Platform differences, such as disabling backtrace on
Alpine and using `lib64` for RPM, are described below. All release recipes and
image builders explicitly enable the Perl dynamic module, but its payload is
distributed only in a separate module package or a Perl image variant.

**The full feature set is enabled by default:** Tongsuo (NTLS/TLCP), xquic
(QUIC/HTTP-3), and LuaJIT with the resty runtime libraries are included, with
versions pinned in [deps.env](deps.env). These pinned dependencies are built from
source for every build; see [Feature Set and Third-Party Dependencies](#feature-set-and-third-party-dependencies).

## Package Names and Contents

| Item | Value |
|---|---|
| Package name | `tengine` |
| Binary | `/usr/sbin/tengine` |
| Main configuration | `/etc/tengine/tengine.conf` (`include /etc/tengine/conf.d/*.conf`) |
| Logs | `/var/log/tengine/{access,error}.log` |
| PID | `/run/tengine.pid` |
| Dynamic modules | `<libdir>/tengine/modules` |
| Temporary directories | `/var/cache/tengine/*` |
| Runtime account | `tengine:tengine` (created automatically during installation) |
| Service management | systemd `tengine.service`; OpenRC `/etc/init.d/tengine` on Alpine |

The binary name and configuration paths do not overlap with nginx, so these
packages can **coexist** with the distribution's nginx package.

Example artifact names:

```
tengine-3.2.1-20260604232239.el9.x86_64.rpm
tengine-3.2.1-20260604232239.el9.aarch64.rpm
tengine_3.2.1-20260604232239~bookworm_amd64.deb
tengine-3.2.1_p20260604232239-r0.apk
```

Each target also produces two kinds of subpackages:

| Subpackage | rpm | deb | apk |
|---|---|---|---|
| Perl module | `tengine-module-perl` | `tengine-module-perl` | `tengine-mod-perl` |
| Debug symbols | `tengine-debuginfo`<br>`tengine-debugsource` | `tengine-dbgsym`<br>(`.ddeb` on Ubuntu) | `tengine-dbg` |

`ngx_http_perl_module` is packaged separately so the main package does not depend
on libperl. It is dynamic and **not loaded by default**; add `load_module` to the
main configuration to enable it. Debug packages are collected into a separate
release directory; see [collect-release.sh](collect-release.sh).

The version (`3.2.1`) is read automatically from `TENGINE_VERSION` in
`src/core/nginx.h`. The release is a build timestamp, which can be fixed with
`--timestamp`.

DEB versions include a `~<codename>` suffix (`~bookworm`, `~noble`, etc.). Without
it, the six Debian/Ubuntu targets would produce identically named files, which
would overwrite one another in a flat release directory; `apt` could not
distinguish the builds either. A version containing `~` sorts before the same
version without the suffix, following Debian conventions.

During release collection, [collect-release.sh](collect-release.sh) replaces `~`
with `.` in DEB **filenames**. GitHub performs the same replacement when uploading
release assets. Without normalizing first, the names in `SHA256SUMS` would differ
from the downloaded filenames: `sha256sum -c` would fail for every DEB, or silently
skip them with `--ignore-missing`. The package's internal `Version:` field retains
`~`, so `apt` version ordering is unaffected.

APK filenames lack an architecture suffix; [collect-release.sh](collect-release.sh)
adds `.x86_64` or `.aarch64` at release time.

## Usage

### Container Builds (Recommended)

The host only needs docker or podman:

```sh
packages/build/build.sh docker el9          # Rocky 9
packages/build/build.sh docker ubuntu2404   # Ubuntu 24.04
packages/build/build.sh docker alpine324    # Alpine 3.24
packages/build/build.sh docker all          # All targets
```

Supported targets:

| Target | Image | Artifact |
|---|---|---|
| `el7` | `centos:7` (automatically switches to vault repositories) | rpm |
| `el8` | `rockylinux:8` | rpm |
| `el9` | `rockylinux:9` | rpm |
| `el10` | `almalinux:10` | rpm |
| `fedora` | `fedora:latest` | rpm |
| `anolis8` / `anolis23` | `openanolis/anolisos:8.8` / `:23` | rpm |
| `openeuler2203` / `openeuler2403` | `openeuler/openeuler:22.03-lts-sp4` / `:24.03-lts` | rpm |
| `sles15` / `sles16` | `registry.suse.com/bci/bci-base:15.6` / `:16.0` | rpm |
| `debian11` / `debian12` / `debian13` | `debian:11` / `:12` / `:13` | deb |
| `ubuntu2204` / `ubuntu2404` / `ubuntu2604` | `ubuntu:22.04` / `:24.04` / `:26.04` | deb |
| `alpine321` / `alpine322` / `alpine323` / `alpine324` | `alpine:3.21` / `:3.22` / `:3.23` / `:3.24` | apk |

APK packages are tied to the musl version and library sonames used during the
build. Unlike RPM/DEB packages, they cannot simply be moved to a newer release.
Each Alpine version therefore has its own target, covering 3.21 through 3.24,
matching the nginx official package coverage.

The same spec supports all RHEL/SUSE-derived distributions. Adding a target only
requires an image mapping in `docker_image()` in [build.sh](build.sh). For a system
without a public container image, build natively on that system:

```sh
# Alibaba Cloud Linux 2: produces ...-20260604232239.el7u2.x86_64.rpm
packages/build/build.sh rpm --dist .el7u2
```

Cross-architecture builds require binfmt/QEMU:

```sh
packages/build/build.sh docker el9 --platform linux/arm64
```

### CI/CD

[.github/workflows/package.yml](../../.github/workflows/package.yml) does **not**
run on ordinary pushes or pull requests. Each target builds Tongsuo twice, xquic,
LuaJIT, and Tengine, so running all 40 jobs is expensive. It runs only on:

- Tags matching `[0-9]+.[0-9]+.[0-9]+*` or `tengine-*` (also publishes a Release).
- Manual `workflow_dispatch`, optionally with `dist_tag`, such as `.el7u2`.

The matrix contains 20 targets × 2 architectures = 40 jobs, each with
`timeout-minutes: 150`. `aarch64` uses native `ubuntu-24.04-arm` runners; QEMU would
make a build 5–10 times slower. `fedora` is not in the matrix; use
`build.sh docker fedora` when needed.

Fedora is deliberately excluded: nginx's official package support list does not
include it, and `fedora:latest` is a rolling tag that changes major version every
six months. The resulting `%dist` (such as `.fc43`) would drift and weaken build
reproducibility. A release also reaches EOL after roughly 13 months. The target
is for ad hoc local validation, not permanent CI coverage.

The matrix covers nginx's official package distribution list (RHEL 8/9/10,
Debian 11/12/13, Ubuntu 22.04/24.04/26.04, SLES 15 SP6+/16, and Alpine 3.21–3.24),
all on both architectures. It additionally includes `el7`, `anolis8`, `anolis23`,
`openeuler2203`, `openeuler2403`, and aarch64 for SLES 15, where nginx only ships
x86_64. Anolis and openEuler are important Tengine user platforms, so each has two
LTS targets.

> openEuler images have an empty `%dist`, which would produce identical RPM
> names for the two targets. `build.sh` assigns `.oe2203` and `.oe2403` through
> `target_dist` in `run_docker_target`. Anolis images already supply `%dist`,
> producing names such as `tengine-3.2.1-<ts>.an8.x86_64.rpm`.

> openEuler repositories default to metalinks at `mirrors.openeuler.org`, which
> return mirrors in China. Downloads on GitHub runners can fall to a few kB/s;
> librepo abandons mirrors after “Operation too slow” or truncated HTTP/2
> streams, eventually failing on large packages such as CMake (about 30 MB).
> Bootstrap rewrites repository URLs, including `gpgkey`, to the Huawei Cloud
> mirror of the same tree over a CDN, and comments out `metalink` so it cannot
> override `baseurl`. DNF is limited to one simultaneous download because an
> HTTP/2 stream reset can disrupt the whole parallel batch. RPM-family bootstrap
> installs use `retry_install` with four attempts and exponential backoff starting
> at 10 seconds; downloaded packages remain cached between attempts.

No target or architecture uses `continue-on-error`: any build or acceptance test
failure prevents publication. CentOS 7 repository rewriting preserves the
original `/altarch/` paths, and both builds and installation tests use archives.

**`el7` + `x86_64` is not exempt from validation.** The full feature set was
previously built with GCC 4.8.5 and pinned Tongsuo 8.4.0 (OpenSSL 3.0.3 baseline);
xquic's `-std=gnu11` and `-Werror` also worked. Tongsuo 8.5.0 raises the baseline
to OpenSSL 3.5.4. The current full source workflow has now passed build and runtime
checks on AliOS 7.2 with GCC 4.8.5; this does not replace acceptance of the CentOS 7
package job. CMake still needs extra preparation: EL7 packages 2.8, while `cmake3` is normally
available only from the also-EOL EPEL 7, whose metalinks no longer work. Bootstrap
therefore fetches Kitware's static tarball, requiring only glibc 2.17, which EL7
provides. `build.sh` detects that this CMake is not RPM-owned and disables the
corresponding spec `BuildRequires` via `external_cmake`.

> On an EL7 system with complete repositories, `build.sh rpm --dist .el7u2` is
> sufficient. A previous test produced a 4.9 MB full-feature package with static
> Tongsuo, bundled `libxquic.so` and `libluajit`, and loadable `resty.core`.

The initial `prepare` job fixes a timestamp shared by the entire run and invokes
`build.sh --print-matrix` to generate the matrix from `ALL_TARGETS` and
`docker_image()`. It runs [fetch-deps.sh](fetch-deps.sh) once to download, verify,
and upload the dependency sources. All 40 build jobs consume the same artifact,
ensuring byte-identical sources across the matrix.

The `package` and `verify` jobs consume exactly the same matrix. All 40
combinations are installed and tested in matching distribution containers,
not just a few representative distributions. Validation covers private libdirs,
Perl subpackages, and glibc/musl. New release targets automatically enter both
build and verification. Each combination checks:

- `/usr/sbin/tengine` and `/etc/tengine/tengine.conf` exist.
- `tengine -V` lists `ngx_tongsuo_ntls`, `ngx_http_xquic_module`,
  `ngx_http_lua_module`, and `enable-ntls`, a Tongsuo-specific configure option.
- The banner matches the dependency baseline pinned by the checkout, using
  [check-pinned-versions.sh](../../.github/scripts/check-pinned-versions.sh).
- Configure arguments contain no absolute dependency build paths. Configure
  records arguments verbatim, so such paths, including the builder's home
  directory, would be printed permanently by `-V` on installed systems.
  `build-deps.sh --env-relative-to` keeps these arguments relative.
- `tengine -t` succeeds.
- `ngx_http_perl_module.so` from `tengine-module-perl` (RPM/DEB) or
  `tengine-mod-perl` (APK) loads with `load_module` and a `perl_set` directive.
  Missing or misplaced XS objects surface only when configuration parsing
  creates the interpreter. The module path varies with libdir (`lib64` on RHEL,
  `lib` on DEB/APK), so verification uses a glob.
- The installed binary and bundled `libxquic.so` complete 64 fresh HTTP/3 and
  64 HTTPS connections, alternating RSA/EC certificates and SNI, and all four
  `reuseport` workers respond. No retries or protocol fallback are allowed.
  Timeouts, certificate errors, worker exits, or incomplete worker coverage
  prevent publication. An independent `aioquic==1.2.0` client runs on the runner;
  no compiler or client dependencies are installed into the tested package.

The banner has no distinctive Tongsuo version string: `OPENSSL_VERSION_TEXT`
contains the underlying OpenSSL version, and nginx does not print
`TONGSUO_VERSION_TEXT`.

> Successful `tengine -V` execution also verifies that the dynamic linker finds
> the bundled `libxquic.so` and `libluajit` through rpath. Successful `tengine -t`
> verifies that `resty.core`, required during startup, resolves through
> `lua_package_path`.

The feature assertions verify that the expected modules are present.
[check-pinned-versions.sh](../../.github/scripts/check-pinned-versions.sh) verifies
that the artifacts actually come from the pinned checkout. A reverted `deps.env`,
a stale buildx layer, or assembly from the wrong tree fails before publication.
Both release paths share this script: `verify` checks out the source and mounts
it read-only as `/src` in the container; [verify-image.sh](../../.github/scripts/verify-image.sh)
calls it after the module and `enable-ntls` assertions but before Perl payload
checks. Both use the checkout corresponding to the tested artifact.

The script reads the `tengine -V` banner from stdin and compares it against:

- `TENGINE_VERSION` and `NGINX_VERSION` from `src/core/nginx.h`. These identify the
  source tree, not the release tag, so RC builds also report `3.2.1`.
- The third field of each Tongsuo/xquic entry in `packages/build/deps.env`, which
  is the tarball's top-level directory name. Configure records paths such as
  `--with-openssl=../deps-build/Tongsuo-8.5.0`, so matching this directory matches
  the build source without editing the checker after upgrades. The trust chain
  starts with `fetch-deps.sh` validating the tarball SHA256, whose top-level
  directory is that third field; `build-deps.sh` then points configure to it.

LuaJIT is excluded from this comparison because its paths enter through
`--with-cc-opt`/`--with-ld-opt`, assembled by distribution recipes, without a stable
banner path.

The checker uses `set -eu` and plain text without escape sequences, so it also
runs under Alpine's BusyBox `sh`. Setup errors, such as an empty banner, missing
`nginx.h`/`deps.env`, or insufficient fields, fail immediately. Version mismatches
are all reported before exiting, exposing all drift in one CI run.

### Release Publication (Tag-Triggered)

The `release` job depends on all builds and verification succeeding. On tags it
downloads all 40 package artifacts, flattens them with
[collect-release.sh](collect-release.sh), and uploads **Release assets** through
`softprops/action-gh-release`.

Unlike workflow artifacts, which expire after 90 days and require login, Release
assets are **permanent and anonymously downloadable**.

- Stable releases and prereleases both upload assets. Tags containing `-rc`,
  `-beta`, `-alpha`, or `-pre` (case-insensitive) are marked as GitHub prereleases.
- `collect-release.sh` resolves three collision classes: adding architecture
  suffixes to APKs, deduplicating identical `.src.rpm` files across architectures
  by SHA256, and prefixing other collisions with `<target>-`. It never silently
  overwrites files and fails if a collision cannot be resolved.
- It also generates `SHA256SUMS`. Release notes include `dnf install <url>`,
  `apt install ./x.deb`, `docker pull`, and checksum examples.

## Docker Images

Two bases × two variants, all multi-arch (amd64 + arm64), published to ghcr.io:

| Dockerfile | Base | Variant | Image tags |
|---|---|---|---|
| [Dockerfile](../../Dockerfile) | `debian:13` → `debian:13-slim` | Default | `3.2.1`, `3.2`, `3`, `latest`, `3.2.1-trixie`, `3.2-trixie`, `3-trixie`, `trixie` |
| Same | Same | `--target perl` | Each tag above with `-perl`; floating aliases are `perl` / `trixie-perl` |
| [Dockerfile.alpine](../../Dockerfile.alpine) | `alpine:3.24` | Default | `3.2.1-alpine`, `3.2-alpine`, `3-alpine`, `alpine`, `3.2.1-alpine3.24`, `3.2-alpine3.24`, `3-alpine3.24`, `alpine3.24` |
| Same | Same | `--target perl` | Also with `-perl`: `3.2.1-alpine-perl`, `alpine-perl`, `3.2.1-alpine3.24-perl`, `alpine3.24-perl` |

Bases match the official nginx images (trixie and the latest Alpine), as does the
tag structure: full version, minor/major series, floating aliases, distribution
suffixes, and variant suffixes. The Perl aliases are `perl` / `alpine-perl`, not
`latest-perl`. [.github/scripts/image-tags.sh](../../.github/scripts/image-tags.sh)
generates the tag list centrally and derives distribution suffixes from each
Dockerfile's `BASE_IMAGE`, so changing the base updates the tags automatically.
For Debian, add a version-to-codename entry when necessary.

Prerelease tags such as `3.2.1-rc1` publish only versioned tags such as
`3.2.1-rc1` and `3.2.1-rc1-trixie`; they never move `latest`, `3.2`, or `3`.

Local builds:

```sh
docker build -t tengine .                                   # Default
docker build -t tengine:perl --target perl .                 # With Perl module
docker build -f Dockerfile.alpine -t tengine:alpine .
docker run --rm -p 8080:80 tengine
```

Both Dockerfiles use multi-stage builds. The builder runs `fetch-deps.sh` and
`build-deps.sh` for the three major dependencies, then builds Tengine. Runtime
stages keep only the installation tree and necessary runtime libraries, including
`libstdc++` for xquic. Configure arguments come from `configure-args.sh`, matching
the default package module set subject to platform differences. Logs link to
`/dev/stdout` and `/dev/stderr`; `STOPSIGNAL SIGQUIT` enables graceful shutdown;
ports `80`, `443`, and `443/udp` are exposed (HTTP/3 uses UDP).

### The Perl Variant Adds a Layer, Not a Second Build

`ngx_http_perl_module` is **always compiled as a dynamic module** in the image
builder. Its `ngx_http_perl_module.so` and `nginx.pm` payload is then moved to
`/out-perl`, which the default runtime does not copy. The `--target perl` stage
inherits from the default image (`FROM runtime`), installs the Perl runtime
package, and copies the payload. The variant therefore costs a small additional
layer, not another lengthy Tongsuo/xquic build. Both variants share builder layers
in buildx.

- **The default image's `tengine -V` also lists
  `--with-http_perl_module=dynamic`, even though the `.so` is absent.** This
  matches nginx's official slim image behavior: one build feeds multiple
  variants. To check whether an image actually contains Perl, test for
  `/usr/lib/tengine/modules/ngx_http_perl_module.so`. `verify-image.sh` checks
  this and also verifies that the default image does **not** contain it.
- Perl variants preconfigure `load_module` at the top of `tengine.conf`, working
  out of the box. Official nginx Perl images leave loading to the user.
  This also makes the stage's `tengine -t` genuinely validate module loading.
- `nginx.pm` is installed in `/usr/lib/tengine/perl` through
  `--with-perl_modules_path`, compiled into the interpreter's `@INC`;
  `use nginx;` needs no additional configuration.
- RPM/DEB/APK split the module into a **separate subpackage** (`tengine-module-perl`
  for RPM/DEB, `tengine-mod-perl` for APK), so the main package does not pull in
  libperl. Each recipe explicitly enables it: the RPM spec uses
  `%bcond_without perl`, while `debian/rules` and `APKBUILD` export
  `TENGINE_WITH_PERL=yes`. `configure-args.sh` still defaults to `no`, leaving
  plain helper-based source builds unchanged. The module is dynamic and not
  loaded by default; add `load_module` in the main context. The `verify` job
  loads it on an installed system.

[docker.yml](../../.github/workflows/docker.yml) handles publication with the same
triggers as packaging: version or `tengine-*` tags, and manual
`workflow_dispatch` (build-only by default).

- Each flavor/architecture builds on a native runner and pushes **by digest**.
  `manifest` combines the digests into multi-arch tags with
  `docker buildx imagetools create`; no architecture-specific tags remain.
- Both variants build sequentially in the **same job** (`--target default`, then
  `--target perl`), rather than separate matrix entries. The second build reuses
  builder layers already present on the runner. Separate jobs would import all
  layers from GHA cache and compete to write the same cache scope. Digests are
  named `<variant>-<architecture>` in one artifact, selected by prefix later.
- **RC releases never move floating aliases** such as `latest`, `alpine`, `3.2`,
  or `3`; their versioned tags remain permanently available in ghcr.
- All eight Debian/Alpine × amd64/arm64 × default/Perl images run HTTP/3 and HTTPS
  handshake regression tests. Publication verifies untagged digests first;
  `manifest` updates version and floating tags only after success. Manual
  build-only runs test local images. The `verify` job also pulls published tags
  and runs [verify-image.sh](../../.github/scripts/verify-image.sh), asserting the
  three modules, Tongsuo, the pinned baseline, `tengine -t`, HTTP access, and Lua
  (`require "resty.core"` and `cjson`) to validate `lua_package_path`/`cpath`.
  `--variant perl` additionally requests a Perl handler returning
  `$nginx::VERSION`, proving `nginx.pm` resolves through the compiled `@INC`.

### One-Time Manual Setup

GHCR packages are **private after their first push**; make them public once so
external users can download them:

`https://github.com/<owner>?tab=packages` → `tengine` → Package settings →
Change visibility → **Public**

Release assets in public repositories are anonymously downloadable without this
step. Signing keys are another one-time setup, described below. Without them,
CI still builds and publishes unsigned artifacts.

## Package Signing

The three formats have different trust models, so two independent keys are used:

| Format | Signed content | Key | Signing step |
|---|---|---|---|
| rpm | Package body (stored in header) | GPG | Release job, **before checksums** |
| apk | Package body | abuild **RSA** (not GPG) | Package job, during abuild |
| deb | — | — | Not signed |

**DEBs are deliberately not individually signed.** `dpkg-sig` is obsolete;
Debian's trust model signs a repository's `Release` file, requiring a package
repository. Until one exists, the checksum signatures below cover DEB assets.

`SHA256SUMS` and `SHA256SUMS.debug` each receive a detached GPG signature (`.asc`),
providing a common verification path for all three formats.

### Generate and Configure Keys (Once)

GPG key for RPM bodies and checksums:

```sh
gpg --batch --gen-key <<'EOF'
Key-Type: RSA
Key-Length: 4096
Name-Real: Tengine Packaging
Name-Email: tengine@taobao.net
Expire-Date: 0
Passphrase: <replace-with-your-passphrase>
EOF

gpg --armor --export-secret-keys tengine@taobao.net   # -> secret GPG_PRIVATE_KEY
gpg --list-keys --with-colons tengine@taobao.net \
    | awk -F: '$1=="pub"{print $5}'                  # -> variable GPG_KEY_ID
```

abuild RSA key for APK:

```sh
openssl genrsa -out tengine-packaging.rsa 4096        # -> secret APK_PRIVKEY
```

Configure these in Settings → Secrets and variables → Actions:

| Name | Type | Content |
|---|---|---|
| `GPG_PRIVATE_KEY` | secret | Full ASCII-armored private key exported above |
| `GPG_PASSPHRASE` | secret | GPG passphrase (omit for an unencrypted key) |
| `GPG_KEY_ID` | variable | Long key ID; optional if the keyring contains only one key |
| `APK_PRIVKEY` | secret | Full contents of `tengine-packaging.rsa` |

> Do not arbitrarily rename `tengine-packaging.rsa`: abuild records its basename
> in the APK, and `apk` uses that name to find the public key in `/etc/apk/keys/`.
> Renaming requires updating CI and installation instructions together.

Both public keys are automatically published as release assets:
`tengine-packaging-key.asc` and `tengine-packaging.rsa.pub`.

### Local Signing Tests

When `GPG_PRIVATE_KEY` is unset, **every `sign-release.sh` subcommand is a no-op
returning 0**, allowing forks without keys to build normally. To test locally:

```sh
export GPG_PRIVATE_KEY="$(gpg --armor --export-secret-keys tengine@taobao.net)"
export GPG_PASSPHRASE=...
packages/build/sign-release.sh rpms dist          # Sign every RPM in the directory
packages/build/sign-release.sh detach dist/SHA256SUMS
packages/build/sign-release.sh pubkey /tmp/key.asc
```

For APK, pass a private key to `build.sh`:

```sh
TENGINE_APK_PRIVKEY=$PWD/tengine-packaging.rsa packages/build/build.sh apk
```

Without a supplied key, `build.sh` still signs with a newly generated disposable
key. This provides no established trust; installation requires `--allow-untrusted`.

### Native Builds

```sh
packages/build/build.sh auto     # Select from /etc/os-release
packages/build/build.sh rpm      # Requires rpm-build
packages/build/build.sh deb      # Requires build-essential and debhelper
packages/build/build.sh apk      # Requires alpine-sdk
```

In addition to packaging tools, native builds need **CMake ≥ 3.5, a C++ compiler,
Perl, and curl** for xquic configuration/linking, Tongsuo Configure, and dependency
downloads. The first build downloads roughly 17 MB of dependency sources to
`dist/deps/`; subsequent builds reuse SHA256-verified archives and can run offline.

### Source Build on Linux

#### Basic Source Build

By default, `./configure` enables HTTP SSL with system OpenSSL; it does not
build Tongsuo/NTLS, xquic/HTTP-3, or Lua. On a standard Linux system, install a
C compiler, make, and the OpenSSL, PCRE2 (or PCRE1), and zlib development packages.
For example, on Debian/Ubuntu:

```sh
sudo apt-get update
sudo apt-get install build-essential libssl-dev libpcre2-dev zlib1g-dev
```

Run these commands from the source root:

```sh
./configure
make
sudo make install
```

`configure` generates a root wrapper Makefile, so `make` forwards to the
build directory without requiring `-f objs/Makefile`.

| Item | Default path |
|---|---|
| Binary | `/usr/local/tengine/sbin/tengine` |
| Configuration | `/usr/local/tengine/conf/tengine.conf` |
| PID file | `/usr/local/tengine/logs/tengine.pid` |
| Error log | `/usr/local/tengine/logs/error.log` |
| Access log | `/usr/local/tengine/logs/access.log` |
| Dynamic modules | `/usr/local/tengine/modules` |

Use `--prefix` to change the installation directory. Use `--sbin-path`,
`--conf-path`, `--pid-path`, `--error-log-path`, `--http-log-path`, or
`--modules-path` to set individual paths. Run `./configure --help` for the full
list of options. If upgrading a source installation from 3.1.0 or earlier,
see [Legacy Source Installation Paths](#legacy-source-installation-paths).

#### Release Module Set

To build the default release module set on Linux, including Tongsuo/NTLS,
xquic/HTTP-3, Lua, and the Perl dynamic module, you also need CMake ≥ 3.5,
a C++ compiler, Perl and its development library, curl, and CA certificates.
For example, on Debian/Ubuntu:

```sh
sudo apt-get update
sudo apt-get install build-essential libssl-dev libpcre2-dev zlib1g-dev \
    cmake perl libperl-dev curl ca-certificates
```

The example explicitly exports `TENGINE_WITH_PERL=yes` to build the Perl dynamic
module enabled by default in release recipes. The interpreter alone is not enough
to link it; install the development library (`libperl-dev` on Debian/Ubuntu).
The configure helper itself defaults Perl to disabled. zstd and GeoIP remain
disabled, matching default release recipes. RPM systems may also split Perl core
modules: Tongsuo 8.5.0 needs `Time::Piece` and `IPC::Cmd`, and the embedded Perl
module needs `ExtUtils::Embed`. Install their `perl(...)` providers and
`perl-devel` (or the complete `perl-core` set on EL7).

On Alpine/musl, export `TENGINE_WITH_BACKTRACE=no` before `./configure`.
If a newer compiler (such as GCC 15 or Clang 21) needs compatibility flags,
export `TENGINE_DEP_CFLAGS="-std=gnu17 -Wno-error"` before running the example.
The dependency helper applies these flags to Tongsuo and xquic, and the example
passes them to Tengine's second Tongsuo build through `--with-openssl-opt`.
The environment variable alone does not affect the second build;
`--with-cc-opt="-Wno-error"` only affects Tengine.

Run the following commands from the source root, using paths without whitespace.
Keep the `objs-full.*` directory directly under the source root: the Perl XS build
uses fixed relative paths and does not work if the directory is under `dist` or
outside the source tree.

```sh
perl -MTime::Piece -MIPC::Cmd -MExtUtils::Embed -e 1
packages/build/fetch-deps.sh --outdir dist/deps
build_dir=$(mktemp -d "$PWD/dist/tengine-tls.XXXXXX")
objs_dir=$(mktemp -d "$PWD/objs-full.XXXXXX")
packages/build/build-deps.sh --workdir "$build_dir" \
    --libdir /usr/lib/tengine --env-relative-to "$PWD"
. "$build_dir/deps-env.sh"
export TENGINE_WITH_PERL=yes
./configure $(sh packages/build/configure-args.sh) \
    --builddir="$objs_dir" \
    --with-cc-opt="-Wno-error" \
    --with-ld-opt="$(sh packages/build/configure-args.sh --print-ld-opt)" \
    --with-openssl-opt="$(sh packages/build/configure-args.sh --print-openssl-opt) ${TENGINE_DEP_CFLAGS:-}"
make
LD_LIBRARY_PATH="$TENGINE_XQUIC_LIB:$LUAJIT_LIB${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
    "$objs_dir/nginx" -V
```

The example builds and checks an uninstalled binary using the package layout,
not the default source prefix. `make install` does not deploy the private
libraries or Lua runtime from `staging`, create the `tengine` account, or set up
runtime directories. For a complete installation, use `packages/build/build.sh auto`
to [build a native package](#native-builds), then install it with your package manager.
See [TLS Build Safety](#tls-build-safety) before building Tongsuo and xquic manually.

#### Legacy Source Installation Paths

Tengine 3.2.0 changed the default source installation prefix from `/usr/local/nginx`
to `/usr/local/tengine` and renamed the executable, configuration, and PID file.
`make install` does not replace a source installation in the old layout; the old
binary may still be serving traffic.

If any binary, configuration, or PID path is left at its default, `configure`
checks the prefix set by a non-empty `--prefix`, or `/usr/local/nginx` if
`--prefix` is omitted. It warns if `sbin/nginx` is executable or
`conf/nginx.conf` is a regular file under that prefix.

Before switching, check which binary and configuration are in use and update
any systemd unit, init script, or log rotation configuration still pointing to
the old paths. Retire the old installation after verifying the switch.

To keep the previous layout, pass the old paths explicitly:

```sh
./configure --prefix=/usr/local/nginx \
    --sbin-path=/usr/local/nginx/sbin/nginx \
    --conf-path=/usr/local/nginx/conf/nginx.conf \
    --pid-path=/usr/local/nginx/logs/nginx.pid
```

#### Linux Validation

Both source build workflows were verified on AliOS 7.2 x86_64 with GCC 4.8.5 and
CMake 3.27.9. The basic build used system OpenSSL 1.0.2k; the full build used
pinned Tongsuo 8.5.0, xquic v1.9.8, and LuaJIT, with the Perl dynamic module
explicitly enabled. Both passed compilation, `DESTDIR` staging installation,
`-V`, configuration checks, and HTTP/HTTPS requests. The full build also passed
pinned-version checks, Lua/resty.core/cjson and Perl requests, and 64 fresh HTTP/3
plus 64 fresh HTTPS connections covering RSA/EC, SNI, and all four workers.

Verification used an unprivileged account with additional Perl modules extracted
to an isolated directory; root-level system installation was not performed.
Runtime tests used localhost high ports and custom configurations. Full-build
runtime checks used a user/mount namespace with private `/dev/shm`, avoiding the
host's xquic reload sockets. Dependency archives were preloaded and SHA256-checked,
so first-time network downloads were not covered. This does not certify every
distribution, newer compiler, or native package matrix combination.

### Common Options

```sh
# Vendor dist tag: produces ...-20260604232239.el7u2.x86_64.rpm
packages/build/build.sh rpm --dist .el7u2

# Fixed timestamp: consistent release across architectures
packages/build/build.sh docker all --timestamp 20260604232239

# Extra modules (Tongsuo, xquic, and Lua are already enabled)
packages/build/build.sh rpm --with zstd --with geoip
```

## Feature Set and Third-Party Dependencies

**Enabled by default:** http_ssl, http_v2, realip, addition, auth_request, dav, flv,
gunzip, gzip_static, mp4, random_index, secure_link, stub_status, sub, mail (+ssl),
stream (+ssl/realip/ssl_preread/sni), threads, file-aio, pcre-jit, and the Tengine
modules backtrace, debug_pool/timer/conn, concat, footer_filter, proxy_connect,
reqstat, slice, sysguard, trim_filter, upstream_check, upstream_consistent_hash,
upstream_dynamic, upstream_dyups, upstream_iwrr, upstream_keepalive (Tengine
implementation), upstream_session_sticky, upstream_vnswrr, user_agent,
multi_upstream, slab_stat, **plus these three major capabilities:**

| Capability | Module | Source-built dependency |
|---|---|---|
| NTLS/TLCP | `ngx_tongsuo_ntls` | Tongsuo, linked statically |
| QUIC/HTTP-3 | `ngx_http_xquic_module` | xquic + Tongsuo |
| Lua scripting | `ngx_http_lua_module` | LuaJIT + resty runtime libraries |

Release recipes also compile the Perl dynamic module by default, but the main
package and default image omit its payload; see the separate Perl packages and
image variants above. zstd and GeoIP are optional, not part of the default set.

### Dependency Versions

All versions are pinned in [deps.env](deps.env). Update the pins there and run
`packages/build/fetch-deps.sh --print-checksums` to refresh SHA256 values.

| Dependency | Version | Notes |
|---|---|---|
| Tongsuo | `8.5.0` | OpenSSL 3.5.4 baseline; `enable-ntls no-shared no-threads no-tests -fPIC` |
| xquic | `v1.9.9` | CMake `-DSSL_TYPE=babassl`; requires CMake ≥ 3.5 |
| luajit2 | `v2.1-20260724` | OpenResty fork; `CFLAGS=-fPIC` |
| lua-resty-core | `v0.1.32` | **Required**; Tengine cannot start without it |
| lua-resty-lrucache | `v0.15` | Dependency of resty.core |
| lua-cjson | `2.1.0.19` | C module `cjson.so` |
| lua-resty-string / lock / dns / http | `v0.19` / `v0.09` / `v0.23` / `v0.18.0` | Common runtime libraries |

[fetch-deps.sh](fetch-deps.sh) downloads and verifies sources;
[build-deps.sh](build-deps.sh) compiles and stages them. The order matches
[test-ntls.yml](../../.github/workflows/test-ntls.yml): LuaJIT → Tongsuo → xquic
(using Tongsuo's static libraries) → `make clean`, then pass the same Tongsuo
source tree to Tengine's `--with-openssl` for a second build.

### TLS Build Safety

Packages and images share [build-deps.sh](build-deps.sh) with the
[source build for the release module set](#release-module-set).
The Tongsuo options are:

```sh
./config enable-ntls no-shared no-threads no-tests -fPIC
make -j4 build_libs
```

For manual builds, run these commands in the Tongsuo source directory and use the
resulting `libssl.a` and `libcrypto.a` to build xquic. Then run `make clean`, pass
the same source tree to Tengine with `--with-openssl`, and use
`--with-openssl-opt="--api=1.1.1 enable-ntls no-tests"`. Tengine and xquic must use
the same TLS version and thread configuration.

**Do not omit `no-threads`** from the Tongsuo build used by xquic.
`auto/lib/openssl/make` builds Tengine's TLS library with `no-threads`; a lock ABI
mismatch can **hang HTTP/3 handshakes and block HTTPS in the same worker**.
`--with-threads` controls Tengine's thread pools, not Tongsuo's threading, and
does not need to be disabled.

### Package Layout

```
<libdir>/tengine/libxquic.so            Bundled; rpath points here
<libdir>/tengine/libluajit-5.1.so.*
<libdir>/tengine/lualib/cjson.so        lua_package_cpath
/usr/share/tengine/lualib/**.lua       lua_package_path
/usr/share/tengine/licenses/          Upstream dependency licenses
```

`tengine.conf` configures `lua_package_path` and `lua_package_cpath`.
`conf.d/default.conf` ends with commented HTTP/3 and NTLS server examples,
disabled because both require certificates and would otherwise fail `tengine -t`.

### Consequences of Static Tongsuo Linking

Packages and images **no longer use system OpenSSL**: NTLS requires
`--with-openssl`, as enforced by [ngx_tongsuo_ntls/config](../../modules/ngx_tongsuo_ntls/config).
Distribution OpenSSL security updates therefore **do not update this package**;
rebuild and republish when Tongsuo issues a security advisory.

### Optional Features

```sh
# Extra modules
packages/build/build.sh rpm --with zstd --with geoip

# Disable heavy dependencies for build troubleshooting (incomplete feature set)
packages/build/build.sh rpm --without xquic
packages/build/build.sh rpm --without tongsuo --without xquic
packages/build/build.sh rpm --without lua
```

**Not included:** modules such as `mod_dubbo`, `mod_xudp`, and
`ngx_ingress_module`, which require additional infrastructure. Build them with a
separate configure workflow.

## Platform Differences

- **musl (Alpine):** `ngx_backtrace_module` requires `backtrace()` from
  `execinfo.h`, unavailable in musl; its config aborts configure, so Alpine
  builds disable this module.
- **Toolchains:** the full feature set additionally requires CMake ≥ 3.5 for
  xquic, a C++ compiler for linking libstdc++, and Perl for Tongsuo Configure.
  All recipes' BuildRequires/Build-Depends/makedepends and `build.sh` container
  bootstrap include these tools.
- **-Werror:** the source tree adds `-Werror` ([auto/cc/gcc](../../auto/cc/gcc)).
  Distribution hardening flags and newer GCC versions can expose additional
  diagnostics. All three recipes and both Dockerfiles override with
  `--with-cc-opt="... -Wno-error"`.
- **xquic rpath:** [ngx_http_xquic_module/config](../../modules/ngx_http_xquic_module/config)
  records the literal `--with-xquic-lib` value in `-Wl,-rpath=`. Packaging uses a
  different installation directory, so `--with-xquic-rpath=` separates the two;
  it defaults to `--with-xquic-lib` for ordinary source builds.
- **PCRE:** EL9+, Fedora 33+, and openSUSE Leap 15.5+ use pcre2-devel; older
  releases use pcre-devel.
- **libdir:** RPM uses `%{_libdir}` (`/usr/lib64` on x86_64), while DEB/APK use
  `/usr/lib`. Recipes replace `@TENGINE_LIBDIR@` in `tengine.conf` at installation.
- **Private library dependency generation:** `libxquic.so` and `libluajit` are
  package-private. RPM uses `__provides_exclude_from` and `__requires_exclude`;
  DEB combines `dh_shlibdeps -l... --ignore-missing-info` with `dh_makeshlibs -X`.
  Otherwise installation can fail because no provider for `libxquic.so` is found.

## File Reference

```
packages/build/
├── README.md             Chinese guide
├── README.en.md          English guide
├── build.sh              Unified POSIX sh entry point; bootstraps in containers
├── configure-args.sh     Shared configure arguments and filesystem layout
│                         (--print-ld-opt / --print-openssl-opt preserve spaces)
├── deps.env              Pinned repositories, versions, and SHA256 values
├── fetch-deps.sh         Download and verify sources; --print-checksums for upgrades
├── build-deps.sh         Build dependencies and resty libraries; emit deps-env.sh
├── collect-release.sh    Flatten artifacts into Release directories and SHA256SUMS
│                         (debug symbols go to <outdir>-debug and SHA256SUMS.debug)
├── sign-release.sh       GPG: RPM bodies, detached checksum signatures, public keys
│                         (all no-op without GPG_PRIVATE_KEY; forks still build)
├── conf/
│   ├── tengine.conf      Main config: FHS paths and Lua package paths
│   ├── conf.d/default.conf   Commented HTTP/3 and NTLS examples
│   ├── tengine.service   systemd unit
│   ├── tengine.openrc    Alpine OpenRC script
│   └── tengine.logrotate
├── rpm/tengine.spec      Shared RHEL/SLES spec
├── deb/debian/           Debian/Ubuntu packaging
└── apk/APKBUILD          Alpine package

Repository root:
├── Dockerfile            Multi-stage Debian-slim image
├── Dockerfile.alpine     Multi-stage Alpine image
└── .github/
    ├── scripts/
    │   ├── check-pinned-versions.sh   Compare banner against nginx.h and deps.env
    │   ├── image-tags.sh              Generate tags from Dockerfile bases
    │   └── verify-image.sh            Image smoke tests, Lua, and pinned baseline
    └── workflows/
        ├── package.yml   Package matrix and Release uploads
        └── docker.yml    Image builds and ghcr publication
```

> `packages/debian/` is legacy DEB packaging with a binary named `nginx`, unrelated
> to this directory.
