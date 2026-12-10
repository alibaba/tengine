# ngx_http_xquic_module

English | [简体中文](README.md)

Tengine's ngx_http_xquic_module enables server-side QUIC/HTTP3 listeners.

* [Build](#build)
* [Certificate Configuration (Required)](#certificate-configuration-required)
* [Configuration and Startup](#configuration-and-startup)
* [HTTP3 in Browsers](#http3-in-browsers)
* [Troubleshooting Startup Failures](#troubleshooting-startup-failures)

# Build

ngx_http_xquic_module depends on these libraries:

* Tongsuo: https://github.com/Tongsuo-Project/Tongsuo
* xquic: https://github.com/alibaba/xquic

## XQUIC Version Compatibility

Compatibility between Tengine and XQUIC primarily depends on public C APIs for
CIDs and default connection settings. The API ranges below identify generations
with matching function signatures. Recommended versions have passed Tengine
build and HTTP/3 integration tests. Unlisted combinations are not guaranteed.

| Tengine version | Key&nbsp;XQUIC&nbsp;API&nbsp;range | Recommended&nbsp;and&nbsp;tested&nbsp;XQUIC | Notes |
| --- | --- | --- | --- |
| 3.1.0 | Before v1.8.0 | v1.6.0 | Uses legacy CID and connection-settings APIs without an `xqc_engine_t` argument; incompatible with v1.8.0 and later. |
| 3.2.0 | v1.8.0 through v1.9.8 | v1.9.8 | Engine-scoped CID and connection-settings APIs. |
| 3.2.1 | v1.8.0 through v1.9.9 | v1.9.9 | Engine-scoped CID and connection-settings APIs; pinned in [`deps.env`](../../packages/build/deps.env). |

XQUIC v1.8.0 changed APIs including `xqc_scid_str`, `xqc_dcid_str`, and
`xqc_server_set_conn_settings` to accept `xqc_engine_t`, marking the compatibility
boundary between the two generations. Prefer the recommended combinations for
release builds; API compatibility does not guarantee full runtime compatibility
for an untested combination.

```shell
# Download Tongsuo 8.5.0 for this example
wget -c "https://github.com/Tongsuo-Project/Tongsuo/archive/refs/tags/8.5.0.tar.gz"
tar -xf 8.5.0.tar.gz

# Download xquic 1.9.9, compatible with the current Tengine API and tested
wget -c "https://github.com/alibaba/xquic/archive/refs/tags/v1.9.9.tar.gz"
tar -xf v1.9.9.tar.gz

# Get Tengine (3.0.0 or later); this example checks out master
# A specific release may also be used, subject to the compatibility table above
git clone git@github.com:alibaba/tengine.git

# Build Tongsuo with the same lock ABI as auto/lib/openssl/make
# Its archives are embedded in libxquic.so, so -fPIC is also required
cd Tongsuo-8.5.0
./config --prefix=/usr/local/babassl enable-ntls no-shared no-threads no-tests -fPIC
make build_libs
export SSL_TYPE_STR="babassl"
export SSL_PATH_STR="${PWD}"
export SSL_INC_PATH_STR="${PWD}/include"
export SSL_LIB_PATH_STR="${PWD}/libssl.a;${PWD}/libcrypto.a"
cd ../

# Build xquic against these static libraries
cd xquic-1.9.9/
mkdir -p build; cd build
# Add -DXQC_ENABLE_TESTING=1 to also build test_client for the checks below
cmake -G "Unix Makefiles" -DCMAKE_C_FLAGS="-Wno-deprecated-declarations" -DXQC_SUPPORT_SENDMMSG_BUILD=1 -DXQC_ENABLE_BBR2=1 -DXQC_ENABLE_RENO=1 -DSSL_TYPE="${SSL_TYPE_STR}" -DSSL_PATH="${SSL_PATH_STR}" -DSSL_INC_PATH="${SSL_INC_PATH_STR}" -DSSL_LIB_PATH="${SSL_LIB_PATH_STR}" ..
make
# Tengine rebuilds Tongsuo with its own options; do not reuse xquic's objects
make -C ../../Tongsuo-8.5.0 clean
cd ../../

# Build Tengine
cd tengine

# xquic depends on ngx_http_v2_module: --with-http_v2_module is required
./configure \
  --prefix=/usr/local/tengine \
  --sbin-path=sbin/tengine \
  --with-xquic-inc="../xquic-1.9.9/include" \
  --with-xquic-lib="../xquic-1.9.9/build" \
  --with-http_v2_module \
  --without-http_rewrite_module \
  --add-module=modules/ngx_http_xquic_module \
  --with-openssl="../Tongsuo-8.5.0" \
  --with-openssl-opt="enable-ntls no-tests"

make
make install
```

When using `--with-openssl`, Tengine's `auto/lib/openssl/make` builds TLS with
`no-threads`. The same-version Tongsuo statically embedded in `libxquic.so` must
use that option too. Certificate callbacks pass objects such as `EVP_PKEY` and
`X509` across libraries; mixing threaded and non-threaded copies can hang workers
in `pthread_rwlock_rdlock`, blocking HTTPS as well. After fixing the options,
use a fresh dependency build directory instead of an old `libxquic.so`.
`packages/build/build-deps.sh` rejects such old caches.

## TLS Regression Tests

Build unit tests execute the dependency helper with command substitutes to check
thread options, old-cache rejection, and marker behavior on failed builds. They
do not download or compile third-party dependencies:

```sh
python3 packages/build/tests/test_tls_build.py
```

The real integration test uses an independent `aioquic` client on Linux. By
default, it makes 64 fresh HTTP/3 and 64 HTTPS connections, alternating RSA/EC
certificates and SNI, and requires responses from all four workers. There are no
retries or protocol fallbacks. Timeouts, wrong certificates, worker exits, or
incomplete worker coverage fail the test.

```sh
python3 -m venv /tmp/tengine-http3-client
/tmp/tengine-http3-client/bin/pip install aioquic==1.2.0
/tmp/tengine-http3-client/bin/python modules/ngx_http_xquic_module/test/test_tls_repeated_handshakes_unit.py
/tmp/tengine-http3-client/bin/python modules/ngx_http_xquic_module/test/test_tls_repeated_handshakes.py --binary /usr/sbin/tengine
# An installed package or a release image in Docker can also be tested
/tmp/tengine-http3-client/bin/python modules/ngx_http_xquic_module/test/test_tls_repeated_handshakes.py --image tengine-local:test
```

For an uninstalled source build, include the build's xquic and LuaJIT shared
library directories in `LD_LIBRARY_PATH`. Source CI runs handshake tests in
`test-ntls.yml` and `compiler-warnings.yml`. `package.yml` validates installed
DEB/RPM/APK packages for all 20 targets on both architectures; `docker.yml`
validates all eight Debian/Alpine × architecture × default/Perl images. Failures
prevent package publication or image tag updates. Source tests run on pushes and
PRs for `master` and `tengine-*-dev`, and on manual triggers. Package and image
tests run on tags or manual triggers.

# Certificate Configuration (Required)

The xquic engine loads `xquic_ssl_certificate` and `xquic_ssl_certificate_key` at
`http` scope. **Whenever `listen ... xquic` appears, both directives must be
configured and their files must be readable.** Otherwise startup or `tengine -t`
fails immediately:

```
nginx: [emerg] no "xquic_ssl_certificate" is defined for the "listen ... xquic" directive in conf/tengine.conf:97
nginx: [emerg] cannot read xquic_ssl_certificate "/usr/local/tengine/ssl/default-fake-certificate.pem" (2: No such file or directory)
```

Important details:

* Engine-level certificates are independent of server-level `ssl_certificate`.
  xquic does not reuse a server's TLS certificate or automatically fall back when
  engine directives are absent. With multiple domains, each `server` still needs
  its own `ssl_certificate`; the engine certificate is only the handshake
  fallback certificate.
* Certificate and private key may share a single PEM file, with both directives
  pointing to the same path, or be configured in separate files.
* **Absolute paths are recommended.** Relative paths resolve from the
  configuration directory, just like `ssl_certificate`. For example, with
  `-p /usr/local/tengine/ -c conf/tengine.conf`, `ssl/x.pem` resolves to
  `/usr/local/tengine/conf/ssl/x.pem`, not from the process working directory.
* **The private key must be readable by the worker account specified by `user`.**
  xquic reads it after dropping worker privileges. If only root can read it,
  `tengine -t` and master startup can succeed, but workers exit with
  `fatal code 2`, making **all** listeners in that instance, including plain
  HTTP on port 80, unavailable.

## Session Ticket Key (Optional; Affects 0-RTT)

`xquic_ssl_session_ticket_key` specifies a session-ticket key file shared by all
workers. If omitted, startup logs this warning:

```
nginx: [warn] no "xquic_ssl_session_ticket_key" is defined, 0-RTT will be unavailable with multiple workers
```

Each worker then generates its own random key. A ticket issued by worker A
cannot be decrypted by worker B, so 0-RTT is effectively unavailable when
`worker_processes` exceeds 1; other functionality is unaffected. To use 0-RTT,
generate and configure a 48-byte key:

```shell
openssl rand 48 > /usr/local/tengine/ssl/session_ticket.key
chown root:nobody /usr/local/tengine/ssl/session_ticket.key
chmod 640 /usr/local/tengine/ssl/session_ticket.key
```

```nginx
http {
    xquic_ssl_session_ticket_key /usr/local/tengine/ssl/session_ticket.key;
}
```

Workers read this file too, with the same permission requirements as the private
key. A read failure disables 0-RTT rather than terminating the worker. To reuse
tickets across machines, distribute the same key to every instance and rotate it
regularly.

## Generate a Self-Signed Fallback Certificate

For `/usr/local/tengine/ssl/default-fake-certificate.pem` in the examples below,
combine the certificate and private key into one PEM file:

```shell
mkdir -p /usr/local/tengine/ssl

# -addext requires OpenSSL 1.1.1 or later
openssl req -x509 -nodes -newkey rsa:2048 -days 3650 \
  -keyout /tmp/fake.key -out /tmp/fake.crt \
  -subj "/O=Tengine/CN=Tengine Fake Certificate" \
  -addext "subjectAltName=DNS:tengine.fake,DNS:*.tengine.fake"

# Both xquic certificate directives can use this combined PEM file
cat /tmp/fake.crt /tmp/fake.key > /usr/local/tengine/ssl/default-fake-certificate.pem
rm -f /tmp/fake.key /tmp/fake.crt

# Ensure readability by the worker account; this example uses nobody
chown root:nobody /usr/local/tengine/ssl/default-fake-certificate.pem
chmod 640 /usr/local/tengine/ssl/default-fake-certificate.pem
```

Browsers do not trust this self-signed certificate. It is only for local testing
with tools such as `test_client`. For browser access, configure a trusted
certificate as described in [HTTP3 in Browsers](#http3-in-browsers).

# Configuration and Startup

Minimal configuration using the certificate generated above:

```nginx
worker_processes  1;

error_log  logs/error.log debug;

events {
    worker_connections  1024;
}

xquic_log   "pipe:rollback /usr/local/tengine/logs/tengine-xquic.log baknum=10 maxsize=1G interval=1d adjust=600" info;

http {
    xquic_ssl_certificate        /usr/local/tengine/ssl/default-fake-certificate.pem;
    xquic_ssl_certificate_key    /usr/local/tengine/ssl/default-fake-certificate.pem;

    server {
        listen 2443 xquic reuseport;

        location / {
        }
    }
}
```

Start Tengine:

```shell
/usr/local/tengine/sbin/tengine -p /usr/local/tengine/ -c conf/tengine.conf
```

Tengine now listens on UDP port 2443 for HTTP3 requests. Test with xquic's
`test_client`, built by adding `-DXQC_ENABLE_TESTING=1` to its CMake invocation:

```shell
../xquic-1.9.9/build/tests/test_client -a 127.0.0.1 -p 2443 -u https://domain/
```

For more directives, see the official
[XQUIC module documentation](https://tengine.taobao.org/document_cn/xquic_cn.html)
(in Chinese).

# HTTP3 in Browsers

**Browser access requires a trusted certificate.**

Browsers discover HTTP3 support through the server's `Alt-Svc` response header.
After receiving it over HTTP/HTTPS, they can try HTTP3 on subsequent requests.

```nginx
worker_processes  1;

user root;

error_log  logs/error.log debug;

events {
    worker_connections  1024;
}

xquic_log   "pipe:rollback /usr/local/tengine/logs/tengine-xquic.log baknum=10 maxsize=1G interval=1d adjust=600" info;

http {
    xquic_ssl_certificate        /usr/local/tengine/ssl/default-fake-certificate.pem;
    xquic_ssl_certificate_key    /usr/local/tengine/ssl/default-fake-certificate.pem;

    server {
        listen 2443 xquic reuseport;

        location / {
        }
    }

    server {
        listen 80 default_server reuseport backlog=4096;
        listen 443 default_server reuseport backlog=4096 ssl http2;
        listen 443 default_server reuseport backlog=4096 xquic;

        server_name s1.test.com;

        add_header Alt-Svc 'h3=":443"; ma=2592000,h3-29=":443"; ma=2592000' always;

        ssl_certificate     /etc/ingress-controller/ssl/s1.crt;
        ssl_certificate_key /etc/ingress-controller/ssl/s1.key;
    }

    server {
        listen 80;
        listen 443 ssl http2;
        listen 443 xquic;

        server_name s2.test.com;

        add_header Alt-Svc 'h3=":443"; ma=2592000,h3-29=":443"; ma=2592000' always;

        ssl_certificate     /etc/ingress-controller/ssl/s2.crt;
        ssl_certificate_key /etc/ingress-controller/ssl/s2.key;
    }
}
```

With this configuration, the browser can first access a domain over HTTP2, then
switch to HTTP3 after discovering the advertisement.

**Production permissions:**

For security, Tengine workers should normally run under an unprivileged account.
When xquic binds its UDP listener without permission to bind privileged ports,
use a port above 1023, such as 2443. A layer-4 load balancer must then map external
UDP port 443 to Tengine's port 2443. Example server block:

```nginx
    server {
        listen 80 default_server reuseport backlog=4096;
        listen 443 default_server reuseport backlog=4096 ssl http2;
        listen 2443 default_server reuseport backlog=4096 xquic;

        add_header Alt-Svc 'h3=":443"; ma=2592000,h3-29=":443"; ma=2592000' always;

        ssl_certificate     /etc/ingress-controller/ssl/s1.crt;
        ssl_certificate_key /etc/ingress-controller/ssl/s1.key;
    }
```

Example layer-4 load balancer configuration:

```yaml
  type: LoadBalancer
  ports:
  - port: 80
    name: tengine-tcp-80
    protocol: TCP
    targetPort: 80
  - port: 443
    name: tengine-tcp-443
    protocol: TCP
    targetPort: 443
  - port: 443
    name: tengine-udp-443
    protocol: UDP
    targetPort: 2443
  selector:
    app: tengine
```

Clients still access port 443; the layer-4 load balancer forwards UDP traffic to
Tengine's port 2443.

# Troubleshooting Startup Failures

The xquic engine loads certificates inside workers, so certificate failures differ
from ordinary `ssl_certificate` errors. **If worker initialization fails with
`fatal code 2`, the master does not restart it; all listeners in that instance,
including plain HTTP port 80, become unavailable.** Filter `error_log` with
`grep xquic`: the `[emerg]` message identifies the cause, while
`[alert] ... fatal code 2` is only the consequence.

| Log | Cause | Action |
| --- | --- | --- |
| `[emerg] no "xquic_ssl_certificate" is defined for the "listen ... xquic" directive in <file>:<line>` | `listen ... xquic` is present, but no engine certificate is configured in `http` | Add both directives as described in [Certificate Configuration](#certificate-configuration-required); if HTTP/3 is unnecessary, remove `xquic` from `listen` and remove `Alt-Svc` |
| `[emerg] cannot read xquic_ssl_certificate "<path>" (2: No such file or directory)` | Missing file or unexpected relative-path resolution | Use and verify an absolute path |
| `[emerg] \|xquic\|ngx_xquic_engine_init: cannot read xquic_ssl_certificate_key "<path>"\| (13: Permission denied)` | File exists, but the worker cannot read it; `tengine -t` and master startup can still pass | `chown root:<worker-user>` and `chmod 640` |
| `[warn] no "xquic_ssl_session_ticket_key" is defined, ...` | No shared ticket key | Only affects 0-RTT; see [Session Ticket Key](#session-ticket-key-optional-affects-0-rtt) |

The first two errors are detected while parsing configuration, so `tengine -t`
and reload can catch them early. Old workers continue serving after a rejected
reload. The third appears only after workers drop privileges: passing
`tengine -t` does not prove that private-key permissions are correct.

With multiple workers, `[emerg]` can be buried in many `[alert]`/`[notice]`
messages. Temporarily use `worker_processes 1;` while troubleshooting to make the
root cause easier to see.
