# Tengine Packages and Container Images

[English](README.en.md) | 简体中文

从当前源码树构建 Tengine 的原生系统包与容器镜像。所有平台、所有镜像共用
configure 参数生成器（[configure-args.sh](configure-args.sh)），保持默认核心模块集和
FHS 布局一致；平台差异（如 Alpine 关闭 backtrace、RPM 使用 `lib64`）见下文。
Perl 动态模块由所有发布配方和镜像 builder 显式开启，但载荷只在独立子包或 Perl 镜像中分发。

**默认即完备功能集**：Tongsuo（NTLS / 国密）、xquic（QUIC / HTTP-3）、
LuaJIT + resty 运行时库全部内置，版本 pin 在 [deps.env](deps.env)。这三者
不在任何发行版仓库里，因此每次构建都从源码编译 —— 详见
[功能集与第三方依赖](#功能集与第三方依赖)。

## 包命名与内容

| 项目 | 值 |
|---|---|
| 包名 | `tengine` |
| 二进制 | `/usr/sbin/tengine` |
| 主配置 | `/etc/tengine/tengine.conf`（`include /etc/tengine/conf.d/*.conf`） |
| 日志 | `/var/log/tengine/{access,error}.log` |
| PID | `/run/tengine.pid` |
| 动态模块目录 | `<libdir>/tengine/modules` |
| 临时目录 | `/var/cache/tengine/*` |
| 运行账号 | `tengine:tengine`（安装时自动创建） |
| 服务管理 | systemd `tengine.service`；Alpine 为 OpenRC `/etc/init.d/tengine` |

因为二进制名和配置路径都与 nginx 无重叠，本包可与发行版自带的 nginx **共存**。

产物命名示例：

```
tengine-3.2.1-20260604232239.el9.x86_64.rpm
tengine-3.2.1-20260604232239.el9.aarch64.rpm
tengine_3.2.1-20260604232239~bookworm_amd64.deb
tengine-3.2.1_p20260604232239-r0.apk
```

每个目标除主包外还产出两类子包：

| 子包 | rpm | deb | apk |
|---|---|---|---|
| perl 模块 | `tengine-module-perl` | `tengine-module-perl` | `tengine-mod-perl` |
| 调试符号 | `tengine-debuginfo`<br>`tengine-debugsource` | `tengine-dbgsym`<br>（Ubuntu 为 `.ddeb`） | `tengine-dbg` |

`ngx_http_perl_module` 单独成包是为了让主包不必依赖 libperl。它是动态模块且
**默认不加载**，需在主配置中显式 `load_module`。调试符号包在发布时分流到独立
目录，见 [collect-release.sh](collect-release.sh)。

版本号 `3.2.1` 自动取自 `src/core/nginx.h` 的 `TENGINE_VERSION`，
Release 为构建时间戳（可用 `--timestamp` 固定）。

deb 版本号带 `~<codename>` 后缀（`~bookworm`、`~noble`……）：deb 的版本与文件名
本身都不含发行版标识，六个 debian/ubuntu 目标会产出完全同名的文件，扁平化到
同一个 Release 时互相覆盖，`apt` 也无法区分。`~` 排序低于无后缀，是 Debian 惯例。

发布时 [collect-release.sh](collect-release.sh) 会把 deb **文件名**里的 `~` 换成 `.`。
GitHub 上传 release 附件时会做同样的替换，不提前换掉的话 `SHA256SUMS` 记的名字与
下载到的文件不一致，`sha256sum -c` 对每个 deb 都失败（且在 `--ignore-missing` 下
静默跳过）。包内的 `Version:` 字段仍保留 `~`，`apt` 比较的是后者，排序不受影响。

apk 文件名不含架构，发布时由 [collect-release.sh](collect-release.sh) 补 `.x86_64` /
`.aarch64`。

## 用法

### 容器构建（推荐，宿主只需 docker/podman）

```sh
packages/build/build.sh docker el9          # Rocky 9
packages/build/build.sh docker ubuntu2404   # Ubuntu 24.04
packages/build/build.sh docker alpine324    # Alpine 3.24
packages/build/build.sh docker all          # 全部目标
```

支持的目标：

| 目标 | 镜像 | 产物 |
|---|---|---|
| `el7` | `centos:7`（自动切 vault 源） | rpm |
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

apk 绑定构建时的 musl 与各库 soname，不像 rpm/deb 那样能搬到更高版本，因此每个
Alpine 版本一个目标，覆盖 nginx 官方同样发布的 3.21~3.24。

同一份 spec 适用于所有 RHEL/SUSE 派生发行版，加目标只需在
[build.sh](build.sh) 的 `docker_image()` 里加一行镜像映射。若目标系统本身没有
公开容器镜像，在该系统上直接本机构建即可：

```sh
# Alibaba Cloud Linux 2，产出 ...-20260604232239.el7u2.x86_64.rpm
packages/build/build.sh rpm --dist .el7u2      # 在该系统上直接跑
```

跨架构（需 binfmt/qemu）：

```sh
packages/build/build.sh docker el9 --platform linux/arm64
```

### CI/CD

[.github/workflows/package.yml](../../.github/workflows/package.yml) —
**不在日常 push/PR 上触发**：每个目标要编 Tongsuo（两遍）、xquic、LuaJIT 与
Tengine，40 个 job 全跑一遍代价很高，因此仅：

- push tag `[0-9]+.[0-9]+.[0-9]+*` 或 `tengine-*` 时自动触发（并发布 Release）
- 手动 `workflow_dispatch`（可传 `dist_tag`，如 `.el7u2`）

矩阵为 20 目标 × 2 架构 = 40 个 job，单 job `timeout-minutes: 150`。`aarch64` 跑在
原生 `ubuntu-24.04-arm` runner（QEMU 模拟会让单次编译慢 5~10 倍）。`fedora`
未进矩阵，需要时用 `build.sh docker fedora`。

`fedora` 刻意不进矩阵：nginx 官方包支持清单本就不含 Fedora，而 `fedora:latest`
是 rolling tag，每半年换一个大版本，产出的 `%dist`（`.fc43` 之类）会随之漂移，
损害构建可复现性；单版本 EOL 也只有约 13 个月。它的用途是本地
`build.sh docker fedora` 随手验证，不需要 CI 常驻。

矩阵已完整覆盖 nginx 官方包支持的发行版清单（RHEL 8/9/10、Debian 11/12/13、
Ubuntu 22.04/24.04/26.04、SLES 15 SP6+/16、Alpine 3.21~3.24，均双架构），并额外
包含 `el7`、`anolis8`、`anolis23`、`openeuler2203`、`openeuler2403`，以及 nginx
只发 x86_64 的 SLES 15 的 aarch64。信创发行版（龙蜥、openEuler）是 Tengine 的核心
用户群，因此两个版本各覆盖一条 LTS。

> openEuler 镜像的 `%dist` 为空，两个 openEuler 目标会产出同名 rpm，因此
> `build.sh` 为它们分别指定 `.oe2203` / `.oe2403`（见 `run_docker_target` 的
> `target_dist`）。Anolis 无此问题 —— 其镜像自带 `%dist`，产物形如
> `tengine-3.2.1-<ts>.an8.x86_64.rpm`。

> openEuler 镜像的仓库默认走 `mirrors.openeuler.org` 的 metalink，而它给出的镜像
> 站都在国内：GitHub runner 上拉包只有几 kB/s，librepo 会以 “Operation too slow”
> 或 HTTP/2 流截断逐个放弃镜像，最终 `cmake`（约 30 MB）这类包必然下载失败。因此
> bootstrap 把 openEuler 的 repo 文件（含 `gpgkey`）改指华为云镜像 —— 同一份目录树，
> 走 CDN —— 并注掉 `metalink`（否则它会盖掉改写后的 `baseurl`），同时把 dnf 限成
> 单连接下载：并行下载复用同一条 HTTP/2 连接，一个流被重置会带走整批。此外 rpm 家族
> 的 bootstrap 安装命令统一由 `retry_install` 重试 4 次（10s 起指数退避），已下载的包
> 留在 cache 里，重试只补缺失的部分。

全部目标和架构都不设置 `continue-on-error`，任何构建或验收失败都会阻止发布。
CentOS 7 的源改写保留原始 `/altarch/` 路径，构建与装包验收均使用归档源。

**`el7` + `x86_64` 不免检。** 完备功能集上一次实测可用 gcc 4.8.5 编出，当时 pin 的是
Tongsuo 8.4.0（OpenSSL 3.0.3 基线），xquic 的 `-std=gnu11` 及其自带 `-Werror` 也没有
问题；8.5.0 把基线抬到 OpenSSL 3.5.4，当前完整源码流程已在 AliOS 7.2 / GCC 4.8.5
通过构建与运行验证，但这不替代 CentOS 7 打包 job 的验收。CMake 仍需额外准备 ——
el7 只打包 2.8，而通常的替代 `cmake3` 只存在于同样已 EOL 的
EPEL 7（metalink 已失效，仅剩归档镜像）。因此 bootstrap 改为直接取 Kitware 的静态
tarball（只需 glibc 2.17，el7 满足）；`build.sh` 会发现这个 CMake 不属于 rpm，
自动为 spec 关掉对应的 `BuildRequires`（见 `external_cmake`）。

> 在自带完整仓库的 el7 系统上无需这些周折，直接
> `build.sh rpm --dist .el7u2` 即可 —— 已实测产出 4.9 MB 的完备功能集包
> （Tongsuo 静态链入、`libxquic.so` 与 `libluajit` 随包、`resty.core` 可加载）。

前置 `prepare` job 钉住整个 run 共享的时间戳，运行
`build.sh --print-matrix` 从 `ALL_TARGETS` 与 `docker_image()` 生成统一矩阵，并跑一次
[fetch-deps.sh](fetch-deps.sh) 下载、校验和上传依赖源码。40 个构建 job 各自下载同一份
artifact，保证全矩阵编译的是同一份字节。

`package` 与 `verify` 消费完全相同的矩阵：20 个目标 × x86_64/aarch64，全部 40 个
组合都在匹配的发行版容器内装包验收，不再只抽测代表发行版。rpm、deb、apk 的私有
libdir、Perl 子包和 glibc/musl 均需验证；新增发布目标会同时进入构建与验收。每个组合校验：

- `/usr/sbin/tengine` 与 `/etc/tengine/tengine.conf` 存在；
- `tengine -V` 的 banner 里含 `ngx_tongsuo_ntls` / `ngx_http_xquic_module` /
  `ngx_http_lua_module`，并含 `enable-ntls`（Tongsuo 特有的 configure 选项）；
- banner 与本次 checkout 所 pin 的依赖基线一致，见下文的
  [check-pinned-versions.sh](../../.github/scripts/check-pinned-versions.sh)；
- banner 里不含依赖构建树的绝对路径：configure 原样记录参数，绝对路径会被 `-V` 在
  每一台装了包的机器上永久打印出来（包括当初构建它的那个 home 目录），
  `build-deps.sh --env-relative-to` 负责把这三个参数保持成相对路径；
- `tengine -t` 通过；
- perl 子包（rpm/deb 的 `tengine-module-perl`、apk 的 `tengine-mod-perl`）里的
  `ngx_http_perl_module.so` 能被 `load_module` 配一条 `perl_set` 真正加载 —— XS
  对象缺失或放错位置，只在配置解析阶段建解释器时才暴露；该 `.so` 的路径随 libdir
  而变（RHEL 家族在 `lib64`，deb/apk 在 `lib`），校验时用通配符取它；
- 安装后的二进制与随包 `libxquic.so` 完成 64 次全新 HTTP/3 和 64 次 HTTPS 连接，
  交替验证 RSA/EC 证书与 SNI，并要求四个 `reuseport` worker 都响应；运行期间不重试、
  不回退协议，超时、证书错误、worker 退出或覆盖缺失均阻止发布。独立 `aioquic==1.2.0`
  客户端运行在 runner 上，不向被测包安装编译器或客户端依赖。

注意 banner 里没有可识别 Tongsuo 的版本串：它的 `OPENSSL_VERSION_TEXT` 只是其所基于
的 OpenSSL 版本号，nginx 也从不打印 `TONGSUO_VERSION_TEXT`。

> `tengine -V` 能跑起来本身就验证了动态链接器解析到了随包的 `libxquic.so` 与
> `libluajit`，也就是验证了 rpath；`tengine -t` 通过则验证了 `resty.core` 能被
> 加载（启动即 require），也就是验证了 `lua_package_path`。

上面那些断言证明该有的功能都在产物里，[check-pinned-versions.sh](../../.github/scripts/check-pinned-versions.sh)
证明产物确实出自本次 checkout 所 pin 的源码：`deps.env` 被回退、buildx 层是旧的、包
从错误的树里装配出来，都会在发布前失败，而不是发到用户手上。两条发布路径共用它 ——
`verify` job 为此新增一次 `actions/checkout`，把工作区只读挂成容器里的 `/src`；
[verify-image.sh](../../.github/scripts/verify-image.sh) 则在三模块与 `enable-ntls`
断言之后、perl 载荷校验之前调用它。两边都先 checkout，所以脚本读到的两个文件正是
被测产物对应的那个 commit。

脚本从 stdin 读 `tengine -V` 的 banner，与两处源码对账：

- core 版本取 `src/core/nginx.h` 的 `TENGINE_VERSION` 与 `NGINX_VERSION`。两者来自
  编译该二进制的那棵树而非 release tag，所以 rc 预发布同样报告 `3.2.1`；
- Tongsuo 与 xquic 取 `packages/build/deps.env` 每条的第 3 字段，即 tarball 的顶层
  目录名。configure 会原样记录 `--with-openssl=../deps-build/Tongsuo-8.5.0` 这类
  路径，因此在 banner 里匹配目录名等价于匹配构建源，依赖升级时脚本无需改动。这条链
  的起点是 `fetch-deps.sh` 校验的 sha256：checksum 钉死 tarball 内容，tarball 顶层
  目录就是第 3 字段，`build-deps.sh` 把 configure 指向它。

LuaJIT 不在此列：它经 `--with-cc-opt` / `--with-ld-opt` 传入，各发行版 recipe 自行
拼装，banner 里没有属于它的稳定路径。

脚本 `set -eu`，输出为纯文本、不含任何转义序列（它同样要跑在 alpine 的 busybox `sh`
里）；setup 类问题（banner 为空、找不到 `nginx.h` / `deps.env`、字段不足）立即失败，
版本不匹配则逐条记完再统一退出 —— 一次 CI run 就把所有偏移说全，而不是只报第一个。

### Release 发布（tag 触发）

`release` job 依赖全部构建与验收成功，在 tag 上跑：下载全部 40 份包 artifact →
[collect-release.sh](collect-release.sh) 扁平化 → `softprops/action-gh-release`
上传为 **Release assets**。

与 workflow artifact 的关键区别：Release assets **永久保存、匿名可下载**，而
artifact 90 天过期且需要登录 GitHub。

- **正式版与预发布一视同仁上传**；tag 名含 `-rc` / `-beta` / `-alpha` / `-pre`
  （大小写不敏感）则标记为 GitHub prerelease，仅此区别。
- [collect-release.sh](collect-release.sh) 负责三类撞名：apk 补架构后缀、各架构
  重复的 `.src.rpm` 比对 sha256 后去重、其余冲突加 `<target>-` 前缀 —— 撞名绝不
  静默覆盖，无法消解时直接失败。
- 同时生成 `SHA256SUMS`，Release 说明里带 `dnf install <url>` / `apt install ./x.deb`
  / `docker pull` 与校验示例。

## Docker 镜像

两条线 × 两个变体，都是 multi-arch（amd64 + arm64），推到 ghcr.io：

| Dockerfile | 基底 | 变体 | 镜像 tag |
|---|---|---|---|
| [Dockerfile](../../Dockerfile) | `debian:13` → `debian:13-slim` | 默认 | `3.2.1`、`3.2`、`3`、`latest`、`3.2.1-trixie`、`3.2-trixie`、`3-trixie`、`trixie` |
| 同上 | 同上 | `--target perl` | 上面每个 tag 加 `-perl` 后缀，浮动别名为 `perl` / `trixie-perl` |
| [Dockerfile.alpine](../../Dockerfile.alpine) | `alpine:3.24` | 默认 | `3.2.1-alpine`、`3.2-alpine`、`3-alpine`、`alpine`、`3.2.1-alpine3.24`、`3.2-alpine3.24`、`3-alpine3.24`、`alpine3.24` |
| 同上 | 同上 | `--target perl` | 同样加 `-perl`：`3.2.1-alpine-perl`、`alpine-perl`、`3.2.1-alpine3.24-perl`、`alpine3.24-perl` |

基底与 nginx 官方镜像一致（trixie + 最新 Alpine），tag 形状也照其体系：版本号、
minor/major 系列、浮动别名，各自再带一份发行版后缀，变体后缀再乘一遍（nginx 的
写法是 `perl` / `alpine-perl`，不是 `latest-perl`，此处一致）。tag 清单由
[.github/scripts/image-tags.sh](../../.github/scripts/image-tags.sh) 统一生成，
发行版部分是从两个 Dockerfile 的 `BASE_IMAGE` 反解出来的——换基底时 tag 自动跟着变，
Debian 只需在脚本的版本号→代号表里补一行。

预发布 tag（`3.2.1-rc1` 等）只发版本号形态的 `3.2.1-rc1`、`3.2.1-rc1-trixie`，
不移动 `latest` / `3.2` / `3` 这类滚动 tag。

本地构建：

```sh
docker build -t tengine .                                    # 默认
docker build -t tengine:perl --target perl .                 # + perl 模块
docker build -f Dockerfile.alpine -t tengine:alpine .
docker run --rm -p 8080:80 tengine
```

两个 Dockerfile 都是多阶段：builder 跑 `fetch-deps.sh` + `build-deps.sh` 编出三大
依赖再编 Tengine，runtime 只留安装树加必要运行时库（含 `libstdc++`，xquic 需要）。
configure 参数同样出自 [configure-args.sh](configure-args.sh)，镜像与包的默认核心模块集
一致，但仍有下文所列的平台差异与 Perl 载荷差异。日志软链到 `/dev/stdout` 与 `/dev/stderr`，`STOPSIGNAL SIGQUIT`（Tengine 的
优雅退出信号），暴露 `80 443 443/udp`（HTTP/3 走 UDP）。

#### perl 变体只多一层，不是第二次编译

`ngx_http_perl_module` **始终**被编译（永远是动态模块），builder 随后把
`ngx_http_perl_module.so` 与 `nginx.pm` 挪到 `/out-perl`，默认 runtime 不拷贝它们；
`--target perl` 的 stage 从默认镜像继承（`FROM runtime`），只多装一个 perl 运行时包
再把这两个文件拷进去。因此 perl 变体的成本是一层几百 KB，而不是再跑一遍 90 分钟的
Tongsuo + xquic 编译，两个变体在 buildx 里共享全部 builder 层。

- **`tengine -V` 在默认镜像里也会列出 `--with-http_perl_module=dynamic`，但 `.so`
  不在镜像内。** 这与 nginx 官方镜像行为一致（其 slim 变体同样列着没随包发的动态
  模块），因为一次构建喂多个变体。要判断某个镜像是否真带 perl，看
  `/usr/lib/tengine/modules/ngx_http_perl_module.so` 是否存在，`verify-image.sh`
  正是这么断言的（并且反向断言默认镜像里**没有**它）。
- perl 变体的 `tengine.conf` 顶部预置了 `load_module`，开箱即用（nginx 官方 perl
  镜像只放模块、要用户自己加载）；这也让 stage 内的 `tengine -t` 真正验证了模块可加载。
- `nginx.pm` 装在 `/usr/lib/tengine/perl`（`--with-perl_modules_path`），该路径被
  编译进二进制的 `@INC`，`use nginx;` 无需额外配置。
- 系统包（rpm/deb/apk）把 perl 模块拆成**独立子包**：rpm/deb 是 `tengine-module-perl`，
  apk 是 `tengine-mod-perl`，基础包因此不会被拉上 libperl。三套配方各自显式打开它
  （spec 由 `%bcond_without perl` 默认开启，`debian/rules` 与 `APKBUILD` 直接
  `export TENGINE_WITH_PERL=yes`），而 `configure-args.sh` 的默认值仍是 `no`，源码
  构建行为不变。子包里的模块同样是动态的且默认不加载，需要在 main context 里
  `load_module`；`verify` job 会实机加载一次，见上文。

发布由 [docker.yml](../../.github/workflows/docker.yml) 负责，触发与打包一致
（版本 tag 或 `tengine-*` 自动，`workflow_dispatch` 手动且默认只构建不推送）：

- 每个 flavor × 架构在原生 runner 上构建，**按 digest 推送**，再由 `manifest` job
  用 `docker buildx imagetools create` 合成 multi-arch tag，注册表里不留架构专用 tag
- 两个变体在**同一个 job 内**先后构建（`--target default` / `--target perl`），不拆成
  独立 matrix 项：第二次构建的 builder 层已在该 runner 的 buildx 里，只需跑几条
  runtime 指令；拆开则要从 GHA cache 重新导入整套层，且两个 job 写同一 cache scope
  会互相竞争。digest 按 `<变体>-<架构>` 命名放进同一 artifact，`manifest` job 按前缀取用
- **RC 不动 `latest` / `alpine` / `3.2` / `3` 等滚动 tag**（避免 `docker pull tengine`
  拉到预发布），但 RC 的版本化 tag 与正式版一样永久留在 ghcr
- Debian/Alpine × amd64/arm64 × 默认/Perl 共 8 个镜像全部执行 HTTP/3 与 HTTPS 握手
  回归。发布路径先验证未标记 digest，全部成功后 `manifest` 才更新版本与滚动 tag；
  手动仅构建路径直接验证本地镜像。`verify` job 还会把发布出去的 tag 拉回来跑
  [verify-image.sh](../../.github/scripts/verify-image.sh)：断言三模块编入、Tongsuo
  在位、banner 与 pin 的依赖基线一致（复用打包一节的
  [check-pinned-versions.sh](../../.github/scripts/check-pinned-versions.sh)）、
  `tengine -t` 通过、HTTP 可访问，并真跑一段 Lua
  （`require "resty.core"` + `cjson`）验证 `lua_package_path` / `cpath` 正确；
  `--variant perl` 再额外请求一个 perl handler，用返回的 `$nginx::VERSION` 证明
  `nginx.pm` 确实从编译进 `@INC` 的路径解析成功

### ⚠️ 一次性手动操作

GHCR 包**首次推送后默认是 private**，必须手动放开一次，否则外部无法下载：

`https://github.com/<owner>?tab=packages` → `tengine` → Package settings →
Change visibility → **Public**

Release assets 无此问题，公开仓库的附件天然匿名可下。

另一项一次性操作是**配置签名密钥**，见下节。密钥未配置时 CI 照常构建并发布，
只是产物不带签名。

## 包签名

三种格式的信任模型不同，因此用了两把互不相干的密钥：

| 格式 | 签什么 | 密钥 | 在哪一步签 |
|---|---|---|---|
| rpm | 包体（写进 header） | GPG | release job，**取校验和之前** |
| apk | 包体 | abuild 的 **RSA**（非 GPG） | package job，构建时由 abuild 完成 |
| deb | — | — | 不签 |

**deb 不签是有意为之，不是遗漏。** `dpkg-sig` 早已废弃，Debian 的信任模型是签
仓库的 `Release` 文件，而这需要先有一个包仓库。在仓库建起来之前，覆盖 deb 的唯一
手段是下面的校验和签名。

此外 `SHA256SUMS` 与 `SHA256SUMS.debug` 各有一份 detached GPG 签名（`.asc`），
这是三种格式通用的兜底校验途径。

### 生成并配置密钥（一次性）

GPG 密钥，用于 rpm 包体与校验和：

```sh
gpg --batch --gen-key <<'EOF'
Key-Type: RSA
Key-Length: 4096
Name-Real: Tengine Packaging
Name-Email: tengine@taobao.net
Expire-Date: 0
Passphrase: <改成你的口令>
EOF

gpg --armor --export-secret-keys tengine@taobao.net   # -> secret GPG_PRIVATE_KEY
gpg --list-keys --with-colons tengine@taobao.net \
    | awk -F: '$1=="pub"{print $5}'                   # -> variable GPG_KEY_ID
```

abuild 的 RSA 密钥，用于 apk：

```sh
openssl genrsa -out tengine-packaging.rsa 4096        # -> secret APK_PRIVKEY
```

在仓库的 Settings → Secrets and variables → Actions 中配置：

| 名称 | 类型 | 内容 |
|---|---|---|
| `GPG_PRIVATE_KEY` | secret | 上面导出的 ASCII armored 私钥全文 |
| `GPG_PASSPHRASE` | secret | GPG 私钥口令（无口令则不设） |
| `GPG_KEY_ID` | variable | 长格式 key id；钥匙环里只有一把时可省略 |
| `APK_PRIVKEY` | secret | `tengine-packaging.rsa` 全文 |

> 文件名 `tengine-packaging.rsa` 不可随意改：abuild 会把 basename 记进 apk，
> `apk` 据此在 `/etc/apk/keys/` 里找对应公钥。改名需同步改 CI 与安装说明。

两把公钥都会作为 release 资产自动发布（`tengine-packaging-key.asc` 与
`tengine-packaging.rsa.pub`），无需手工上传。

### 本地试签

`sign-release.sh` 在 `GPG_PRIVATE_KEY` 未设置时**所有子命令都是 no-op 且返回 0**，
这正是 fork 无密钥仍能构建的原因。本地试签：

```sh
export GPG_PRIVATE_KEY="$(gpg --armor --export-secret-keys tengine@taobao.net)"
export GPG_PASSPHRASE=...
packages/build/sign-release.sh rpms dist          # 签目录下所有 rpm
packages/build/sign-release.sh detach dist/SHA256SUMS
packages/build/sign-release.sh pubkey /tmp/key.asc
```

apk 侧则是给 `build.sh` 指一个私钥：

```sh
TENGINE_APK_PRIVKEY=$PWD/tengine-packaging.rsa packages/build/build.sh apk
```

未指定时 `build.sh` 仍会签，但用的是当场生成的一次性密钥——等同未签名，
安装时必须 `--allow-untrusted`。

### 本机构建

```sh
packages/build/build.sh auto     # 按 /etc/os-release 自动选择
packages/build/build.sh rpm      # 需要 rpm-build
packages/build/build.sh deb      # 需要 build-essential debhelper
packages/build/build.sh apk      # 需要 alpine-sdk
```

除各自的打包工具外，本机构建还需要 **cmake ≥ 3.5、C++ 编译器、perl、curl**
（分别用于 xquic、xquic 链接、Tongsuo 的 Configure、拉取依赖源码）。首次构建会
下载约 17 MB 依赖源码到 `dist/deps/`，之后按 sha256 复用，可离线重复构建。

### Source Build on Linux

#### Basic Source Build

`./configure` 默认使用系统 OpenSSL 启用 HTTP SSL，不会构建 Tongsuo/NTLS、
xquic/HTTP-3 或 Lua。在 Linux 上需要安装 C 编译器、make，以及 OpenSSL、
PCRE2（或 PCRE1）和 zlib 的开发包。以 Debian/Ubuntu 为例：

```sh
sudo apt-get update
sudo apt-get install build-essential libssl-dev libpcre2-dev zlib1g-dev
```

在源码根目录执行：

```sh
./configure
make
sudo make install
```

`configure` 会在源码根目录生成 Makefile，`make` 会转发到构建目录，无需手动指定
`-f objs/Makefile`。

| 项目 | 默认路径 |
|---|---|
| 二进制 | `/usr/local/tengine/sbin/tengine` |
| 配置文件 | `/usr/local/tengine/conf/tengine.conf` |
| PID 文件 | `/usr/local/tengine/logs/tengine.pid` |
| 错误日志 | `/usr/local/tengine/logs/error.log` |
| 访问日志 | `/usr/local/tengine/logs/access.log` |
| 动态模块 | `/usr/local/tengine/modules` |

使用 `--prefix` 修改安装目录，或用 `--sbin-path`、`--conf-path`、`--pid-path`、
`--error-log-path`、`--http-log-path`、`--modules-path` 分别设置对应路径。
完整选项见 `./configure --help`。从 3.1.0 或更早版本的源码安装升级时，参见
[旧版源码安装路径](#legacy-source-installation-paths)。

#### Release Module Set

在 Linux 上构建默认发布模块集（含 Tongsuo/NTLS、xquic/HTTP-3、Lua 和 Perl 动态模块），
还需要 CMake ≥ 3.5、C++ 编译器、Perl 及其开发库、curl 和 CA 证书。以 Debian/Ubuntu 为例：

```sh
sudo apt-get update
sudo apt-get install build-essential libssl-dev libpcre2-dev zlib1g-dev \
    cmake perl libperl-dev curl ca-certificates
```

该示例显式 `export TENGINE_WITH_PERL=yes`，以构建发布配方默认启用的 Perl 动态模块；
仅安装 Perl 解释器不足以链接模块，还需要开发库（Debian/Ubuntu 为 `libperl-dev`）。
辅助脚本自身默认关闭 Perl；zstd 和 GeoIP 默认关闭，与默认发布配方一致。
RPM 系统还可能拆分 Perl 核心模块：Tongsuo 8.5.0 需要 `Time::Piece` 和 `IPC::Cmd`，
嵌入式 Perl 模块需要 `ExtUtils::Embed`。请安装对应的 `perl(...)` 提供者及 `perl-devel`
（EL7 也可安装完整的 `perl-core`）。

Alpine/musl 上须在 `./configure` 前 `export TENGINE_WITH_BACKTRACE=no`。
如果 GCC 15、Clang 21 等较新的编译器需要兼容选项，请在运行示例前设置
`export TENGINE_DEP_CFLAGS="-std=gnu17 -Wno-error"`。依赖脚本会把这些选项传给
Tongsuo 和 xquic，示例再通过 `--with-openssl-opt` 将它们传给 Tengine 的第二次
Tongsuo 构建。仅设置环境变量不会影响第二次构建；`--with-cc-opt="-Wno-error"` 只作用于 Tengine。

在源码根目录执行以下命令，确保路径不含空白字符。`objs-full.*` 目录必须直接位于
源码根目录下：Perl XS 构建使用固定相对路径，不能把对象目录放在 `dist` 下或源码树外。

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

示例按软件包路径布局构建并检查未安装的二进制，不使用源码构建的默认安装前缀。
`make install` 不会部署 `staging` 中的私有库和 Lua 运行时，也不会创建 `tengine` 账号或
准备运行时目录。完整安装建议使用 `packages/build/build.sh auto` [构建原生包](#本机构建)，
再用包管理器安装。手动构建 Tongsuo 与 xquic 前请阅读 [TLS Build Safety](#tls-build-safety)。

#### Legacy Source Installation Paths

Tengine 3.2.0 将源码安装的默认前缀从 `/usr/local/nginx` 改为 `/usr/local/tengine`，
并重命名了二进制、配置文件和 PID 文件。`make install` 不会覆盖旧布局中的源码安装；
旧二进制可能仍在处理流量。

如果二进制、配置文件或 PID 文件的路径有任一项沿用默认值，`configure` 会检查非空
`--prefix` 指定的前缀；省略 `--prefix` 时则检查 `/usr/local/nginx`。如果该前缀下的
`sbin/nginx` 可执行，或 `conf/nginx.conf` 是普通文件，就会发出警告。

切换前，确认正在使用的二进制和配置文件，并更新仍指向旧路径的 systemd unit、初始化脚本
或日志轮转配置。确认切换成功后，再停用旧安装。

如需保留旧布局，请显式传入旧路径：

```sh
./configure --prefix=/usr/local/nginx \
    --sbin-path=/usr/local/nginx/sbin/nginx \
    --conf-path=/usr/local/nginx/conf/nginx.conf \
    --pid-path=/usr/local/nginx/logs/nginx.pid
```

#### Linux Validation

两种源码构建流程已在 AliOS 7.2 x86_64、GCC 4.8.5、CMake 3.27.9 上验证：
基本构建使用系统 OpenSSL 1.0.2k；完整构建使用 pin 的 Tongsuo 8.5.0、xquic v1.9.8
和 LuaJIT，并启用 Perl 动态模块。两者均通过编译、`DESTDIR` 暂存安装、`-V`、
配置检查和 HTTP/HTTPS 请求。完整构建还通过依赖版本校验、Lua/resty.core/cjson 与
Perl 请求，以及 64 次 HTTP/3 + 64 次 HTTPS 全新连接（RSA/EC、SNI、四 worker）。

验证使用普通账号，额外 Perl 模块解包到独立目录；未执行需要 root 的系统安装。
运行测试使用 localhost 高位端口和自定义配置；完整构建的运行测试在 user/mount
namespace 内使用独立 `/dev/shm`，不占用宿主的 xquic reload socket。
依赖归档预先提供并通过 sha256 校验，因此未覆盖首次联网下载，也不代表全部发行版、
新编译器或原生包矩阵已完成验收。

### 常用选项

```sh
# 指定厂商 dist tag，得到 ...-20260604232239.el7u2.x86_64.rpm
packages/build/build.sh rpm --dist .el7u2

# 固定时间戳（多架构构建时保持 Release 一致）
packages/build/build.sh docker all --timestamp 20260604232239

# 启用额外模块（Tongsuo / xquic / Lua 默认已开）
packages/build/build.sh rpm --with zstd --with geoip
```

## 功能集与第三方依赖

**默认启用**：http_ssl、http_v2、realip、addition、auth_request、dav、flv、
gunzip、gzip_static、mp4、random_index、secure_link、stub_status、sub、mail(+ssl)、
stream(+ssl/realip/ssl_preread/sni)、threads、file-aio、pcre-jit，以及 Tengine 模块
backtrace、debug_pool/timer/conn、concat、footer_filter、proxy_connect、reqstat、
slice、sysguard、trim_filter、upstream_check、upstream_consistent_hash、
upstream_dynamic、upstream_dyups、upstream_iwrr、upstream_keepalive(Tengine 版)、
upstream_session_sticky、upstream_vnswrr、user_agent、multi_upstream、slab_stat，
**以及下面三块完备能力**：

| 能力 | 模块 | 依赖（源码构建） |
|---|---|---|
| NTLS / 国密 | `ngx_tongsuo_ntls` | Tongsuo，静态链入 |
| QUIC / HTTP-3 | `ngx_http_xquic_module` | xquic + Tongsuo |
| Lua 脚本 | `ngx_http_lua_module` | LuaJIT + resty 运行时库 |

Perl 动态模块也默认由发布配方编译，但主包和默认镜像不携带其载荷；见上文 Perl 子包与镜像变体。
zstd、GeoIP 为可选模块，不属于默认发布模块集。

### 依赖版本

全部 pin 在 [deps.env](deps.env)，升级只改这一处；改完跑
`packages/build/fetch-deps.sh --print-checksums` 刷新 sha256。

| 依赖 | 版本 | 说明 |
|---|---|---|
| Tongsuo | `8.5.0` | OpenSSL 3.5.4 基线；`enable-ntls no-shared no-threads no-tests -fPIC` |
| xquic | `v1.9.9` | cmake `-DSSL_TYPE=babassl`，需 CMake ≥ 3.5 |
| luajit2 | `v2.1-20260724` | openresty fork，`CFLAGS=-fPIC` |
| lua-resty-core | `v0.1.32` | **必需**，缺它 tengine 直接起不来 |
| lua-resty-lrucache | `v0.15` | resty.core 依赖 |
| lua-cjson | `2.1.0.19` | C 模块 `cjson.so` |
| lua-resty-string / lock / dns / http | `v0.19` / `v0.09` / `v0.23` / `v0.18.0` | 常用运行时库 |

构建流程由 [fetch-deps.sh](fetch-deps.sh)（下载 + 校验）与
[build-deps.sh](build-deps.sh)（编译 + 暂存）承担，编译顺序与本仓库 CI
[test-ntls.yml](../../.github/workflows/test-ntls.yml) 一致：LuaJIT → Tongsuo →
xquic（用 Tongsuo 的静态库）→ `make clean` 后把 Tongsuo 源码树交给 Tengine 的
`--with-openssl` 二次编译。

### TLS Build Safety

软件包、镜像以及[默认发布模块集的源码构建](#release-module-set)共用
[build-deps.sh](build-deps.sh) 构建依赖。Tongsuo 的编译选项为：

```sh
./config enable-ntls no-shared no-threads no-tests -fPIC
make -j4 build_libs
```

手动构建时，在 Tongsuo 源码目录中执行以上命令，用生成的 `libssl.a` 与
`libcrypto.a` 编译 xquic；完成后执行 `make clean`，再将同一 Tongsuo 源码树通过
`--with-openssl` 交给 Tengine 二次构建，并使用
`--with-openssl-opt="--api=1.1.1 enable-ntls no-tests"`。Tengine 与 xquic 必须使用
同版本、相同线程配置的 TLS 库。

供 xquic 使用的 Tongsuo **不能省略 `no-threads`**：Tengine 的
`auto/lib/openssl/make` 使用 `no-threads` 构建自身 TLS 库，线程锁 ABI 不一致可能
导致 **HTTP/3 握手卡死，并阻塞同一 worker 的 HTTPS**。
`--with-threads` 是 Tengine 的线程池开关，与 Tongsuo 的线程配置无关，无需关闭。

### 包内布局

```
<libdir>/tengine/libxquic.so            随包分发，rpath 指向此目录
<libdir>/tengine/libluajit-5.1.so.*
<libdir>/tengine/lualib/cjson.so        lua_package_cpath
/usr/share/tengine/lualib/**.lua        lua_package_path
/usr/share/tengine/licenses/            各上游依赖许可
```

`tengine.conf` 里已配好 `lua_package_path` / `lua_package_cpath`；
`conf.d/default.conf` 尾部带注释版的 HTTP/3 与 NTLS server 示例（默认不启用，
因为都需要证书，开着会让 `tengine -t` 失败）。

### ⚠️ Tongsuo 静态链入的后果

包与镜像**不再使用系统 OpenSSL**（NTLS 只能通过 `--with-openssl` 拿到，见
[ngx_tongsuo_ntls/config](../../modules/ngx_tongsuo_ntls/config)）。因此发行版的
OpenSSL 安全更新**不覆盖本包**，Tongsuo 出安全公告时必须重新打包发布。

### 可选项

```sh
# 额外模块
packages/build/build.sh rpm --with zstd --with geoip

# 关掉重依赖（仅用于排查构建问题，会产出功能不完备的包）
packages/build/build.sh rpm --without xquic
packages/build/build.sh rpm --without tongsuo --without xquic
packages/build/build.sh rpm --without lua
```

**仍未纳入**：`mod_dubbo` / `mod_xudp` / `ngx_ingress_module` 等需要额外基础设施
的模块，请用独立 configure 流程自建。

## 平台差异

- **musl（Alpine）**：`ngx_backtrace_module` 依赖 `execinfo.h` 的 `backtrace()`，
  musl 不提供且其 `config` 会直接中断 configure，因此 Alpine 构建关闭该模块。
- **构建工具链**：完备功能集额外要求 **CMake ≥ 3.5**（xquic）、**C++ 编译器**
  （xquic 链 libstdc++）、**Perl**（Tongsuo 的 Configure）。三套配方的
  BuildRequires / Build-Depends / makedepends 与
  [build.sh](build.sh) 的容器 bootstrap 都已带上。
- **-Werror**：源码树默认追加 `-Werror`（[auto/cc/gcc](../../auto/cc/gcc)）。发行版
  加固 flag 叠加任意 gcc 版本几乎必然触发新告警，三套配方与两个 Dockerfile 均以
  `--with-cc-opt="... -Wno-error"` 覆盖。
- **xquic 的 rpath**：[ngx_http_xquic_module/config](../../modules/ngx_http_xquic_module/config)
  会把 `--with-xquic-lib` 的字面值写进 `-Wl,-rpath=`。打包时链接目录（临时构建树）
  与安装目录不同，因此新增了 `--with-xquic-rpath=`（默认等于 `--with-xquic-lib`，
  源码构建行为不变）。
- **PCRE**：EL9+/Fedora 33+/openSUSE Leap 15.5+ 用 pcre2-devel，更老的用 pcre-devel。
- **libdir**：RPM 走 `%{_libdir}`（x86_64 为 `/usr/lib64`），deb/apk 固定 `/usr/lib`。
  `tengine.conf` 中的 `@TENGINE_LIBDIR@` 占位符由各配方在安装阶段替换。
- **私有库的依赖生成**：`libxquic.so` / `libluajit` 是包私有库。rpm 用
  `__provides_exclude_from` + `__requires_exclude` 双向排除，deb 用
  `dh_shlibdeps -l... --ignore-missing-info` 配 `dh_makeshlibs -X`，否则包会
  因"找不到 libxquic.so 的提供者"而装不上。

## 文件说明

```
packages/build/
├── build.sh              统一入口（POSIX sh，可在容器内自举）
├── configure-args.sh     全平台共享的 configure 参数与路径布局
│                         （--print-ld-opt / --print-openssl-opt 输出含空格的参数）
├── deps.env              第三方依赖版本、仓库与 sha256（唯一真源）
├── fetch-deps.sh         下载 + 校验依赖源码（--print-checksums 用于升级）
├── build-deps.sh         编译 Tongsuo / xquic / LuaJIT / resty 库，产出 deps-env.sh
├── collect-release.sh    把各 artifact 扁平成 Release 目录 + SHA256SUMS
│                         （调试符号分流到 <outdir>-debug + SHA256SUMS.debug）
├── sign-release.sh       GPG 签名：rpm 包体、校验和 detached 签名、导出公钥
│                         （无 GPG_PRIVATE_KEY 时全部 no-op，fork 照常构建）
├── conf/
│   ├── tengine.conf      主配置（FHS 绝对路径 + lua_package_path/cpath）
│   ├── conf.d/default.conf   含注释版 HTTP/3 与 NTLS 示例
│   ├── tengine.service   systemd unit
│   ├── tengine.openrc    Alpine OpenRC 脚本
│   └── tengine.logrotate
├── rpm/tengine.spec      RHEL + SLES 共用 spec
├── deb/debian/           Debian/Ubuntu 打包目录
└── apk/APKBUILD          Alpine 包

仓库根：
├── Dockerfile            debian-slim 镜像（多阶段）
├── Dockerfile.alpine     alpine 镜像（多阶段）
└── .github/
    ├── scripts/
    │   ├── check-pinned-versions.sh   banner 与 nginx.h / deps.env 的基线对账
    │   ├── image-tags.sh              镜像 tag 清单（发行版部分反解自 Dockerfile）
    │   └── verify-image.sh            镜像冒烟校验（含真跑 Lua 与基线对账）
    └── workflows/
        ├── package.yml   包矩阵 + Release 上传
        └── docker.yml    镜像构建 + ghcr 发布
```

> `packages/debian/` 是历史遗留的旧 deb 打包（二进制名为 `nginx`），与本目录无关。
