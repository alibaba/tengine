<h1 align="center" style="border-bottom: none">
    <br>Tengine
</h1>

<p align="center">Visit <a href="https://tengine.taobao.org" target="_blank">tengine.taobao.org</a> for the full documentation, examples and guides.</p>

<div align="center">

English | [简体中文](README.cn.markdown)

[![GitHub license](https://img.shields.io/github/license/alibaba/tengine.svg)](https://github.com/alibaba/tengine/blob/master/LICENSE)
[![GitHub stars](https://img.shields.io/github/stars/alibaba/tengine.svg)](https://github.com/alibaba/tengine/stargazers)
[![Contributions welcome](https://img.shields.io/badge/contributions-welcome-orange.svg)](https://github.com/alibaba/tengine/issues/new/choose)
[![Build Status](https://github.com/alibaba/tengine/actions/workflows/ci.yml/badge.svg)](https://github.com/alibaba/tengine/actions/workflows/ci.yml)

</div>


## Introduction
Tengine is a high-performance web server and reverse proxy originally developed by [Taobao](https://en.wikipedia.org/wiki/Taobao), the largest e-commerce website in Asia. It offers HTTP/3, Kubernetes Ingress support, zero-downtime dynamic configuration, active upstream health checks, and NTLS/TLCP (SM2/SM3/SM4), while remaining 100% compatible with [nginx](https://nginx.org). Tengine has proven to be very stable and efficient on some of the top 100 websites in the world, including [taobao.com](https://www.taobao.com) and [tmall.com](https://www.tmall.com).

Tengine has been an open-source project since November 2011. It is being actively developed by the Tengine team, whose core members are from Taobao, Sogou and other Internet companies. Tengine is a community effort and everyone is encouraged to [get involved](https://github.com/alibaba/tengine).

## Features
* All features of nginx-1.31.10 are inherited, i.e., it is 100% compatible with nginx.
* Dynamically configure the servers, locations and upstreams without reloading or restarting worker processes with [tengine-ingress](https://github.com/alibaba/tengine-ingress), the Kubernetes Ingress controller for Tengine.
* HTTP/3 support (QUIC v1 and draft-29) with [xquic](https://github.com/alibaba/xquic), including connection management and multiplexing for lower latency and higher resilience to packet loss on unstable networks.
* High-speed UDP transmission with kernel-bypass.
* Dynamically configure different TLS protocols for different server names with [tengine-ingress](https://github.com/alibaba/tengine-ingress).
* Dynamically configure timeout settings, SSL redirects, CORS and whether robots are allowed at the server and location levels with [tengine-ingress](https://github.com/alibaba/tengine-ingress).
* Dynamically configure HTTP routing based on multiple values of a specific header, cookie or query parameter with [tengine-ingress](https://github.com/alibaba/tengine-ingress).
* Dynamically configure weighted HTTP routing across multiple upstreams with [tengine-ingress](https://github.com/alibaba/tengine-ingress).
* Dynamically configure HTTP routing based on modulo operation for a specific header, cookie or query parameter with [tengine-ingress](https://github.com/alibaba/tengine-ingress).
* Dynamically configure HTTP routing to add or append custom headers or add query parameters to HTTP requests sent to upstreams with [tengine-ingress](https://github.com/alibaba/tengine-ingress).
* Dynamically configure HTTP routing to add custom headers to HTTP responses sent to clients with [tengine-ingress](https://github.com/alibaba/tengine-ingress).
* Dynamically configure failover to a backup upstream or redirects based on response status codes with [tengine-ingress](https://github.com/alibaba/tengine-ingress).
* Support the CONNECT HTTP method for forward proxying.
* Support asynchronous OpenSSL, using hardware such as QAT for HTTPS acceleration.
* NTLS/TLCP (dual-certificate TLS, GM/T 0024) support with the Chinese SM2/SM3/SM4 algorithms via [Tongsuo](https://github.com/Tongsuo-Project/Tongsuo).
* Zstandard (zstd) response compression, and serving pre-compressed static files.
* Enhanced operations monitoring, such as asynchronous log & rollback, DNS caching, memory usage, etc.
* Fine-grained timing statistics variables for the request and for each stage of the upstream interaction.
* Support `server_name` in the stream module.
* More load balancing methods, including consistent hashing, `least_time`, upstream `sticky` session affinity, Tengine session persistence, and a weighted round-robin with O(1) time and O(n) memory.
* Input body filter support. It's quite handy to write Web Application Firewalls using this mechanism.
* Dynamic scripting language (Lua) support, which is very efficient and makes it easy to extend core functionalities.
* Limits retries for upstream servers (proxy, memcached, fastcgi, scgi, uwsgi).
* Includes a mechanism to support standalone processes.
* Protects the server in case system load or memory use goes too high.
* Multiple CSS or JavaScript requests can be combined into one request to reduce download time.
* Removes unnecessary whitespace and comments to reduce page size.
* Active health checks of upstream servers can be performed, for both HTTP and stream (L4) upstreams.
* The number of worker processes and CPU affinities can be set automatically.
* The limit_req module is enhanced with whitelist support and more conditions are allowed in a single location.
* Enhanced diagnostic information makes it easier to troubleshoot errors.
* More user-friendly command lines, e.g., showing all compiled-in modules and supported directives.
* Expiration times can be specified for certain MIME types.
* Optionally accepts HTTP traffic on TLS listeners.
* Supports debugging of HTTP connection usage.
* Appends content to the response body.
* HTTP/2 proxying to upstream servers when built with `--with-http_v2_module`.
* HTTP 103 Early Hints, SSL certificate caching, and response trailer forwarding.
* Predicate locations and conditional early request-body reads with `client_body_early_read`.
* ...

Feature availability depends on the build options. Tengine uses xquic for HTTP/3,
not nginx's native QUIC implementation. The Control API, `ngx_http_json_module`
and `ngx_http_tunnel_module` are opt-in; zstd and GeoIP are also opt-in in the
packaging helper. The Control API uses `-L` because Tengine already uses `-l`
to list directives. See [CHANGES.te](CHANGES.te) ([中文](CHANGES.cn)) for the
3.2.0 features, security fixes and upgrade-related behavior changes.

## Installation

### Container image

Multi-arch (amd64 + arm64) images with the full feature set -- Tongsuo (NTLS), xquic (QUIC/HTTP-3) and Lua -- are published on every release:

```bash
docker pull ghcr.io/alibaba/tengine:latest  # Debian based
docker pull ghcr.io/alibaba/tengine:alpine  # Alpine based, smaller

docker run --rm -p 8080:80 ghcr.io/alibaba/tengine:latest
```

The rolling aliases `latest` and `alpine` are updated only when final images
are published. Use `3.2.0` / `3.2.0-alpine` to pin a published final release,
or the explicit RC tag for a release candidate. A draft verification build
does not publish images or move rolling aliases.

The server runs as `/usr/sbin/tengine` with `/etc/tengine/tengine.conf`; drop your own server blocks into `/etc/tengine/conf.d/`.

### Distribution packages

Every release ships `.rpm`, `.deb` and `.apk` packages for the mainstream distributions (RHEL/Rocky/Alma/Anolis/openEuler/SLES, Debian/Ubuntu, Alpine) on both x86_64 and aarch64, attached to the [release page](https://github.com/alibaba/tengine/releases):

```bash
dnf install https://github.com/alibaba/tengine/releases/download/3.2.0/tengine-3.2.0-<ts>.el9.x86_64.rpm
```

These packages install alongside a distribution nginx without conflicting. See the [packaging guide](packages/build/README.en.md) ([中文](packages/build/README.md)) for the exact feature set, how to build them yourself, and how the container images are produced.

### From source
Download the [source archive](https://tengine.taobao.org/download/tengine.tar.gz) or check out the latest source code from [GitHub](https://github.com/alibaba/tengine).

For a basic source installation, use the three commands below. By default,
`./configure` enables HTTP SSL and detects the system OpenSSL library; it does
not automatically build Tongsuo, include `ngx_http_xquic_module`, or enable
HTTP/3 or Lua. It requires a compiler and the OpenSSL, PCRE (PCRE2 or PCRE1)
and zlib development dependencies. For example,
on Debian/Ubuntu, install them with:

```bash
sudo apt-get update
sudo apt-get install build-essential libssl-dev libpcre2-dev zlib1g-dev
```

Run the following commands from the source root:

```bash
./configure
make
sudo make install
```

By default, Tengine is installed under `/usr/local/tengine`. The executable, configuration and log files use Tengine-specific names, as do the `.rpm`/`.deb`/`.apk` packages and container images:

| | Default path |
|---|---|
| binary | `/usr/local/tengine/sbin/tengine` |
| configuration | `/usr/local/tengine/conf/tengine.conf` |
| pid file | `/usr/local/tengine/logs/tengine.pid` |
| error log | `/usr/local/tengine/logs/error.log` |
| access log | `/usr/local/tengine/logs/access.log` |
| dynamic modules | `/usr/local/tengine/modules` |

Use `--prefix` to specify the installation directory, or `--sbin-path`, `--conf-path`, `--pid-path`, `--error-log-path` and `--http-log-path` to set individual file paths.
Run `./configure --help` for the full list of configuration options.

> **Upgrading from 3.1.0 or earlier.** Those releases installed to
> _/usr/local/nginx_ as `sbin/nginx` driven by `conf/nginx.conf`. Because
> 3.2.0 writes to different paths, `make install` does not replace that
> install -- the old binary stays on disk and keeps serving traffic, and
> running it still reports the old version, which easily reads as "the
> upgrade did not take effect". After switching over, stop and remove the old
> install, and update any systemd unit, init script or log rotation config
> still pointing at the old paths. `configure` prints a warning when it finds
> an install at `/usr/local/nginx/sbin/nginx`.
>
> To keep the previous layout instead, pass the old paths explicitly:
>
> ```bash
> ./configure --prefix=/usr/local/nginx \
>     --sbin-path=/usr/local/nginx/sbin/nginx \
>     --conf-path=/usr/local/nginx/conf/nginx.conf \
>     --pid-path=/usr/local/nginx/logs/nginx.pid
> ```

#### Compatibility and upgrade notes

The updated core defaults to TLSv1.2/TLSv1.3 with modern TLS libraries and
`proxy_http_version 1.1`. The removed `ssl on` directive must be replaced with
`listen ... ssl`; HTTP/2 server push is no longer supported. The
`working_directory` path is resolved relative to the prefix and validated
while parsing the configuration. Packages use Tengine's upstream keepalive
module, so do not assume nginx's new implicit upstream keepalive behavior.

XQUIC listeners require explicitly configured certificates and keys that are
readable by the worker user; relative certificate paths are resolved against
the configuration directory. With Tongsuo 8.5.0, legacy NTLS certificates
without the required `keyUsage` extension need an explicit policy decision.
`ssl_force_ntls` belongs only in the default server of every SSL listen address
it serves. See the [NTLS guide](modules/ngx_tongsuo_ntls/README.md) for the
server-side switch, SNI behavior and the separate proxy-side SSL_CONF setting.

#### Full-feature source build

To build the default release module set on Linux, including Tongsuo/NTLS,
xquic/HTTP-3, Lua and the Perl dynamic module, you also need CMake >= 3.5,
a C++ compiler, Perl and its development library, and curl. On Debian/Ubuntu,
in addition to the basic build dependencies above, run
`sudo apt-get install cmake perl libperl-dev curl ca-certificates`.
On RPM-based systems, Perl core modules may be split into separate packages:
install providers of `perl(Time::Piece)`, `perl(IPC::Cmd)` and
`perl(ExtUtils::Embed)`, as well as `perl-devel`. A Perl interpreter alone is not
sufficient for Tongsuo 8.5.0 or the embedded Perl module.

Use the shared packaging helper scripts from the source root, in a path without
whitespace, and create separate dependency and object directories for each build:

```bash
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

Keep `objs_dir` directly under the source root. The Perl XS build uses fixed
relative paths and does not support an object directory nested under `dist`
or outside the source tree.

Perl is explicitly enabled here because `configure-args.sh` defaults it to `no`,
while release recipes and image builders enable it. Default images omit the Perl
module payload; Perl image variants and separate module packages supply it.
zstd and GeoIP remain opt-in. On musl-based Linux (Alpine), set
`export TENGINE_WITH_BACKTRACE=no` before `./configure`, as the package recipe does.

`--with-cc-opt="-Wno-error"` only affects Tengine. With a newer compiler (for
example GCC 15 or Clang 21), set `export TENGINE_DEP_CFLAGS="-std=gnu17 -Wno-error"`
before running `build-deps.sh` to pass compatibility flags to Tongsuo and xquic.
The example also forwards these flags through `--with-openssl-opt` to Tengine's
second Tongsuo build; the helper does not forward them automatically.

This example only builds and checks the binary. It uses the system packages'
FHS paths rather than the default prefix layout shown above. A complete
installation also requires deploying the private libraries and Lua runtime from
`staging`, creating the `tengine` account and setting up runtime directories.
For installation, use `build.sh auto` as described in the
[packaging guide](packages/build/README.en.md) to build a native package, then
install it with your distribution's package manager.

Dependency versions are pinned in [deps.env](packages/build/deps.env). xquic
uses Tongsuo's static libraries, and Tengine builds the same Tongsuo source tree
for its own TLS library. Both TLS copies must use the same version and
`no-threads` configuration. The helper scripts build the xquic copy with
`enable-ntls no-shared no-threads no-tests -fPIC`; Tengine's TLS build also uses
`no-threads`. Keep these settings when building the dependencies manually.
`--with-threads` enables Tengine's thread pools and is independent of Tongsuo's
thread configuration. See [TLS Build Safety](packages/build/README.en.md#tls-build-safety)
in the packaging guide for details.

## Documentation
Visit the [Tengine homepage](https://tengine.taobao.org/) and the
[documentation](https://tengine.taobao.org/documentation.html) for more information.

## Contact
[https://github.com/alibaba/tengine/issues](https://github.com/alibaba/tengine/issues)

DingTalk user group: 23394285

## License

[BSD-2-Clause License](https://github.com/alibaba/tengine/blob/master/LICENSE)

## Star History

<p align="center">
  <a href="https://star-history.com/#alibaba/tengine&Date">
    <img src="https://api.star-history.com/svg?repos=alibaba/tengine&type=Date" alt="Star History Chart" width="600">
  </a>
</p>

<h1 align="center" style="border-bottom: none">
    <a href="https://tengine.taobao.org" target="_blank"><img alt="Tengine" src="/docs/image/tengine-logo.png" width="294"></a>
</h1>
