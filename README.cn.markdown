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

功能是否可用取决于构建选项。官方软件包和镜像默认启用的模块见[构建指南](packages/build/README.md#功能集与第三方依赖)。

* 继承 nginx-1.31.10 的全部功能，与 nginx 保持 100% 兼容。
* 通过 Tengine 的 Kubernetes Ingress 控制器 [tengine-ingress](https://github.com/alibaba/tengine-ingress)，无需 reload 或重启 worker 进程即可动态配置 server、location 和 upstream。
* HTTP/3（QUIC v1 和 draft-29）由 [xquic](https://github.com/alibaba/xquic) 提供，不使用 nginx 原生 QUIC 实现。连接管理和多路复用有助于降低延迟，提升不稳定网络下的抗丢包能力。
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

## 安装

### 容器镜像

官方多架构镜像（amd64 和 arm64）默认包含 Tongsuo（NTLS）、xquic（HTTP/3）和 Lua：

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

下载[源码归档](https://tengine.taobao.org/download/tengine.tar.gz)，或从
[GitHub](https://github.com/alibaba/tengine) 获取源码。安装 C 编译器、make，以及 OpenSSL、
PCRE2（或 PCRE1）和 zlib 的开发包，然后在源码根目录运行：

```bash
./configure
make
sudo make install
```

默认安装目录为 `/usr/local/tengine`。基础构建使用系统 OpenSSL，不包含 NTLS、HTTP/3 或 Lua。
依赖安装方法和路径选项见[基础源码构建指南](packages/build/README.md#basic-source-build)。

#### 兼容性与升级说明

**从 3.1.0 或更早版本的源码安装升级时**，默认安装目录已从 `/usr/local/nginx` 改为
`/usr/local/tengine`。`make install` 不会覆盖旧安装，旧二进制可能仍在处理流量。
切换步骤和保留旧布局的方法见[旧版源码安装路径](packages/build/README.md#legacy-source-installation-paths)。

行为变更与安全修复见 [CHANGES.cn](CHANGES.cn)（[English](CHANGES.te)）。
配置要求分别见 [XQUIC 证书指南](modules/ngx_http_xquic_module/README.md#证书配置必需)
和 [NTLS 指南](modules/ngx_tongsuo_ntls/README.md)。

#### 完整功能源码构建

[默认发布模块集构建指南](packages/build/README.md#release-module-set)说明如何在 Linux 上构建并验证
包含 Tongsuo/NTLS、xquic/HTTP-3、Lua 和 Perl 动态模块的 Tengine。示例不执行安装；
如需完整安装，请[从源码构建原生包](packages/build/README.md#本机构建)，再通过包管理器安装。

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
