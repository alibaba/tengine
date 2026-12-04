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

Feature availability depends on build options. See the [build guide](packages/build/README.en.md#feature-set-and-third-party-dependencies) for the default modules in official packages and images.

* All features of nginx-1.31.10 are inherited, i.e., it is 100% compatible with nginx.
* Dynamically configure the servers, locations and upstreams without reloading or restarting worker processes with [tengine-ingress](https://github.com/alibaba/tengine-ingress), the Kubernetes Ingress controller for Tengine.
* HTTP/3 support (QUIC v1 and draft-29) uses [xquic](https://github.com/alibaba/xquic), not nginx's native QUIC stack. Connection management and multiplexing help reduce latency and improve resilience to packet loss on unstable networks.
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

## Installation

### Container image

Official multi-arch images (amd64 and arm64) include Tongsuo (NTLS), xquic (HTTP/3), and Lua by default:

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

Download the [source archive](https://tengine.taobao.org/download/tengine.tar.gz)
or check out the source from [GitHub](https://github.com/alibaba/tengine).
For a basic build, install a C compiler, make, and the OpenSSL, PCRE2 (or PCRE1),
and zlib development packages, then run from the source root:

```bash
./configure
make
sudo make install
```

The default prefix is `/usr/local/tengine`. This build uses system OpenSSL and
does not include NTLS, HTTP/3, or Lua. See the [basic source build guide](packages/build/README.en.md#basic-source-build)
for dependency installation and path options.

#### Compatibility and upgrade notes

**Upgrading a source installation from 3.1.0 or earlier:** the default prefix
changed from `/usr/local/nginx` to `/usr/local/tengine`. `make install` does not
replace the old installation, so the old binary may still be serving traffic.
See [legacy installation paths](packages/build/README.en.md#legacy-source-installation-paths)
for migration steps and how to keep the old layout.

See [CHANGES.te](CHANGES.te) ([中文](CHANGES.cn)) for behavior changes and security
fixes, and the [XQUIC certificate](modules/ngx_http_xquic_module/README.en.md#certificate-configuration-required)
and [NTLS](modules/ngx_tongsuo_ntls/README.md) guides for configuration requirements.

#### Full-feature source build

The [release module set build guide](packages/build/README.en.md#release-module-set)
shows how to build and verify Tengine on Linux with Tongsuo/NTLS, xquic/HTTP/3,
Lua, and the Perl dynamic module. It does not install Tengine. For a complete
installation, [build a native package](packages/build/README.en.md#native-builds)
from source and install it with your package manager.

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
