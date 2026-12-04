<h1 align="center" style="border-bottom: none">
    <br>Tengine
</h1>

<p align="center">访问 <a href="https://tengine.taobao.org" target="_blank">tengine.taobao.org</a>，获取完整文档、示例和使用指南。</p>

<div align="center">

[English](README.markdown) | 简体中文

[![GitHub license](https://img.shields.io/github/license/alibaba/tengine.svg)](https://github.com/alibaba/tengine/blob/master/LICENSE)
[![GitHub stars](https://img.shields.io/github/stars/alibaba/tengine.svg)](https://github.com/alibaba/tengine/stargazers)
[![Contributions welcome](https://img.shields.io/badge/contributions-welcome-orange.svg)](https://github.com/alibaba/tengine/issues/new/choose)
[![Build Status](https://github.com/alibaba/tengine/actions/workflows/ci.yml/badge.svg)](https://github.com/alibaba/tengine/actions/workflows/ci.yml)

</div>

## 简介
Tengine 是一款高性能 Web 服务器和反向代理，最初由亚洲最大的电子商务网站[淘宝](https://en.wikipedia.org/wiki/Taobao)开发。它提供 HTTP/3、Kubernetes Ingress 支持、无需停机的动态配置、主动 upstream 健康检查以及 NTLS/TLCP（SM2/SM3/SM4），同时与 [nginx](https://nginx.org) 保持 100% 兼容。Tengine 已在全球排名前 100 的部分网站中证明了其稳定性和高效性，包括 [taobao.com](https://www.taobao.com) 和 [tmall.com](https://www.tmall.com)。

Tengine 于 2011 年 11 月开源，由 Tengine 团队持续开发，核心成员来自淘宝、搜狗及其他互联网公司。Tengine 是一个社区项目，欢迎所有人[参与贡献](https://github.com/alibaba/tengine)。

## 功能特性
* 继承 nginx-1.31.10 的全部功能，与 nginx 保持 100% 兼容。
* 通过 Tengine 的 Kubernetes Ingress 控制器 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，无需 reload 或重启 worker 进程即可动态配置 server、location 和 upstream。
* 基于 [xquic](https://github.com/alibaba/xquic) 支持 HTTP/3（QUIC v1 和 draft-29），通过连接管理和多路复用降低延迟，提升不稳定网络下的抗丢包能力。
* 支持绕过内核的高速 UDP 传输。
* 通过 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，为不同 server name 动态配置不同的 TLS 协议。
* 通过 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，为不同 server 或 location 动态配置超时、SSL 重定向、CORS 和爬虫访问权限。
* 通过 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，根据指定请求头、cookie 或查询参数的多个值动态配置 HTTP 路由。
* 通过 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，动态配置多个 upstream 之间的加权 HTTP 路由。
* 通过 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，根据指定请求头、cookie 或查询参数的取模结果动态配置 HTTP 路由。
* 通过 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，动态配置 HTTP 路由，为发送到 upstream 的请求添加或追加自定义请求头，或添加查询参数。
* 通过 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，动态配置 HTTP 路由，为发送到客户端的响应添加自定义响应头。
* 通过 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，根据响应状态码动态配置故障转移到备用 upstream 或重定向。
* 支持 CONNECT 方法，实现正向代理。
* 支持异步 OpenSSL，可使用 QAT 等硬件加速 HTTPS。
* 通过 [Tongsuo](https://github.com/Tongsuo-Project/Tongsuo) 支持 NTLS/TLCP（双证书 TLS，GM/T 0024）及 SM2/SM3/SM4 国密算法。
* 支持 Zstandard（zstd）响应压缩和预压缩静态文件。
* 增强运维监控能力，包括异步日志及日志回滚、DNS 缓存、内存使用统计等。
* 提供请求及 upstream 交互各阶段的细粒度计时统计变量。
* stream 模块支持 `server_name`。
* 提供更多负载均衡方式，包括一致性哈希、`least_time`、upstream `sticky` 会话亲和性、Tengine 会话保持，以及时间复杂度 O(1)、空间复杂度 O(n) 的加权轮询。
* 支持输入体过滤器，便于构建 Web 应用防火墙。
* 支持高效的动态脚本语言 Lua，便于扩展核心功能。
* 限制 upstream 的重试次数（proxy、memcached、fastcgi、scgi、uwsgi）。
* 支持独立进程机制。
* 在系统负载或内存使用过高时提供保护。
* 可将多个 CSS 或 JavaScript 请求合并为一个请求，减少请求次数。
* 删除页面中不必要的空白字符和注释，减小页面体积。
* 支持 HTTP 和 stream（四层）upstream 的主动健康检查。
* 可自动设置 worker 进程数量和 CPU 亲和性。
* 增强 limit_req 模块，支持白名单及多个判断条件。
* 增强诊断信息，便于故障排查。
* 提供更友好的命令行操作，例如显示所有已编译模块和支持的指令。
* 可为特定 MIME 类型设置过期时间。
* 可选择在 TLS 监听端口接受 HTTP 流量。
* 支持 HTTP 连接使用情况调试。
* 支持在响应体末尾追加内容。
* 使用 `--with-http_v2_module` 构建时，支持通过 HTTP/2 代理到 upstream。
* 支持 HTTP 103 Early Hints、SSL 证书缓存和响应 trailer 转发。
* 支持 predicate location，以及通过 `client_body_early_read` 有条件地提前读取请求体。
* ……

功能是否可用取决于构建选项。Tengine 使用 xquic 提供 HTTP/3，不使用 nginx 原生 QUIC
实现。Control API、`ngx_http_json_module` 和 `ngx_http_tunnel_module` 需按需开启；
打包辅助脚本中的 zstd 和 GeoIP 同样需按需开启。Control API 使用 `-L`，因为 Tengine
的 `-l` 已用于列出指令。3.2.0 的功能、安全修复及升级行为变化见
[CHANGES.cn](CHANGES.cn)（[English](CHANGES.te)）。

## 安装

### 容器镜像

每次发布都会提供包含完整功能集的多架构（amd64 + arm64）镜像，内置 Tongsuo（NTLS）、xquic（QUIC/HTTP-3）和 Lua：

```bash
docker pull ghcr.io/alibaba/tengine:latest  # Debian based
docker pull ghcr.io/alibaba/tengine:alpine  # Alpine based, smaller

docker run --rm -p 8080:80 ghcr.io/alibaba/tengine:latest
```

滚动别名 `latest` 和 `alpine` 仅在正式镜像发布时更新。使用 `3.2.0` /
`3.2.0-alpine` 固定已发布的正式版本，或使用明确的 RC 标签获取候选版本。
草稿验证构建不会发布镜像或移动滚动别名。

服务器二进制为 `/usr/sbin/tengine`，主配置为 `/etc/tengine/tengine.conf`；可将自定义 server 配置放入 `/etc/tengine/conf.d/`。

### 发行版软件包

每次发布都会为主流发行版（RHEL/Rocky/Alma/Anolis/openEuler/SLES、Debian/Ubuntu、Alpine）提供 x86_64 和 aarch64 架构的 `.rpm`、`.deb` 和 `.apk` 软件包，作为附件放在[发布页面](https://github.com/alibaba/tengine/releases)：

```bash
dnf install https://github.com/alibaba/tengine/releases/download/3.2.0/tengine-3.2.0-<ts>.el9.x86_64.rpm
```

这些软件包可与发行版自带的 nginx 共存，不会产生冲突。完整功能集、自行构建软件包及容器镜像的说明见[构建指南](packages/build/README.md)（[英文版](packages/build/README.en.md)）。

### 从源码构建
下载[源码归档](https://tengine.taobao.org/download/tengine.tar.gz)，或从 [GitHub](https://github.com/alibaba/tengine) 获取最新源码。

基本源码安装使用以下三个命令。默认情况下，`./configure` 启用 HTTP SSL 并检测系统
OpenSSL 库，不会自动构建 Tongsuo、包含 `ngx_http_xquic_module`，或启用 HTTP/3 和 Lua。
它需要编译器以及 OpenSSL、PCRE（PCRE2 或 PCRE1）和 zlib 的开发依赖。
例如，在 Debian/Ubuntu 上执行：

```bash
sudo apt-get update
sudo apt-get install build-essential libssl-dev libpcre2-dev zlib1g-dev
```

在源码根目录执行：

```bash
./configure
make
sudo make install
```

默认安装目录为 `/usr/local/tengine`。可执行文件、配置和日志使用 Tengine 专属名称，与 `.rpm`/`.deb`/`.apk` 软件包和容器镜像的命名方式一致：

| | 默认路径 |
|---|---|
| 二进制 | `/usr/local/tengine/sbin/tengine` |
| 配置文件 | `/usr/local/tengine/conf/tengine.conf` |
| PID 文件 | `/usr/local/tengine/logs/tengine.pid` |
| 错误日志 | `/usr/local/tengine/logs/error.log` |
| 访问日志 | `/usr/local/tengine/logs/access.log` |
| 动态模块 | `/usr/local/tengine/modules` |

使用 `--prefix` 指定安装目录，或使用 `--sbin-path`、`--conf-path`、`--pid-path`、`--error-log-path` 和 `--http-log-path` 分别设置对应路径。
完整配置选项见 `./configure --help`。

> **从 3.1.0 或更早版本升级。** 这些版本安装在 _/usr/local/nginx_，二进制为
> `sbin/nginx`，配置为 `conf/nginx.conf`。由于 3.2.0 使用不同路径，`make install`
> 不会覆盖旧安装；旧二进制仍保留在磁盘上并继续处理流量，运行时也仍显示旧版本，
> 容易让人误以为“升级没有生效”。完成切换后，请停止并移除旧安装，同时更新仍指向
> 旧路径的 systemd unit、初始化脚本或日志轮转配置。
> `configure` 检测到 `/usr/local/nginx/sbin/nginx` 时会给出警告。
>
> 如需保留旧布局，请显式传入旧路径：
>
> ```bash
> ./configure --prefix=/usr/local/nginx \
>     --sbin-path=/usr/local/nginx/sbin/nginx \
>     --conf-path=/usr/local/nginx/conf/nginx.conf \
>     --pid-path=/usr/local/nginx/logs/nginx.pid
> ```

#### 兼容性与升级说明

升级后的核心在现代 TLS 库下默认使用 TLSv1.2/TLSv1.3，`proxy_http_version` 默认值为
`1.1`。已移除的 `ssl on` 指令应改为 `listen ... ssl`；HTTP/2 server push 不再支持。
`working_directory` 路径相对于 prefix 解析，并在解析配置时校验。
软件包使用 Tengine 自身的 upstream keepalive 模块，不能直接套用 nginx 新增的
隐式 upstream keepalive 行为。

XQUIC 监听端口必须显式配置证书和密钥，并确保 worker 用户可读；相对证书路径按配置
文件目录解析。使用 Tongsuo 8.5.0 时，缺少所需 `keyUsage` 扩展的旧 NTLS 证书需要
显式决定检查策略。`ssl_force_ntls` 只能配置在其服务的每个 SSL listen 地址的
默认 server 中。服务端开关、SNI 行为及独立的代理侧 SSL_CONF 配置见
[NTLS 指南](modules/ngx_tongsuo_ntls/README.md)。

#### 完整功能源码构建

要在 Linux 上构建默认发布模块集，包括 Tongsuo/NTLS、xquic/HTTP-3、Lua 和 Perl
动态模块，除上述基本开发依赖外，还需要 CMake >= 3.5、C++ 编译器、Perl 及其开发库和 curl。
在 Debian/Ubuntu 上，额外执行
`sudo apt-get install cmake perl libperl-dev curl ca-certificates`。
RPM 系统可能将 Perl 核心模块拆分到不同软件包中：请安装 `perl(Time::Piece)`、
`perl(IPC::Cmd)` 和 `perl(ExtUtils::Embed)` 的提供者，以及 `perl-devel`。
仅有 Perl 解释器不足以构建 Tongsuo 8.5.0 或嵌入式 Perl 模块。

在源码根目录使用共用的打包辅助脚本，源码路径不要包含空白字符，并为每次构建创建
独立的依赖目录和对象目录：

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

`objs_dir` 必须直接位于源码根目录下。Perl XS 构建使用固定相对路径，不支持将对象目录
嵌套在 `dist` 中或放到源码树外。

这里显式启用 Perl，是因为 `configure-args.sh` 默认将它设为 `no`，而发布配方和镜像
builder 会启用它。默认镜像不携带 Perl 模块载荷；Perl 镜像变体和独立模块包提供这些文件。
zstd 和 GeoIP 仍需按需开启。在基于 musl 的 Linux（Alpine）上，应像软件包配方一样，
在 `./configure` 前设置 `export TENGINE_WITH_BACKTRACE=no`。

`--with-cc-opt="-Wno-error"` 只作用于 Tengine。使用较新的编译器（例如 GCC 15 或
Clang 21）时，在运行 `build-deps.sh` 前设置
`export TENGINE_DEP_CFLAGS="-std=gnu17 -Wno-error"`，将兼容选项传给 Tongsuo 和 xquic。
示例还通过 `--with-openssl-opt` 将这些选项传给 Tengine 的第二次 Tongsuo 构建；
辅助脚本不会自动转发它们。

此示例仅构建并检查二进制，使用系统软件包的 FHS 路径，而非上文的默认前缀布局。
完整安装还需要部署 `staging` 中的私有库和 Lua 运行时、创建 `tengine` 账号，
并准备运行时目录。安装时建议按[构建指南](packages/build/README.md)使用
`build.sh auto` 构建原生软件包，再通过发行版的包管理器安装。

依赖版本固定在 [deps.env](packages/build/deps.env) 中。xquic 使用 Tongsuo 的静态库，
Tengine 则使用同一 Tongsuo 源码树构建自身的 TLS 库。两份 TLS 库必须使用相同版本，
并保持一致的 `no-threads` 配置。辅助脚本使用
`enable-ntls no-shared no-threads no-tests -fPIC` 构建供 xquic 使用的 Tongsuo，
Tengine 的 TLS 构建同样使用 `no-threads`；手动构建依赖时也应保留这些选项。
`--with-threads` 用于启用 Tengine 线程池，与 Tongsuo 的线程配置相互独立。
详细说明见构建指南中的 [TLS Build Safety](packages/build/README.md#tls-build-safety)。

## 文档
访问 [Tengine 官网](https://tengine.taobao.org/)和[文档](https://tengine.taobao.org/documentation.html)，获取更多信息。

## 联系方式
[https://github.com/alibaba/tengine/issues](https://github.com/alibaba/tengine/issues)

钉钉用户群：23394285

## 许可证

[BSD-2-Clause License](https://github.com/alibaba/tengine/blob/master/LICENSE)

## Star 历史

<p align="center">
  <a href="https://star-history.com/#alibaba/tengine&Date">
    <img src="https://api.star-history.com/svg?repos=alibaba/tengine&type=Date" alt="Star History Chart" width="600">
  </a>
</p>

<h1 align="center" style="border-bottom: none">
    <a href="https://tengine.taobao.org" target="_blank"><img alt="Tengine" src="/docs/image/tengine-logo.png" width="294"></a>
</h1>
