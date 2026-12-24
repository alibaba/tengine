/*
 * Stand-alone unit tests for HTTP/3 (xquic) graceful reload over kernel UDP.
 *
 * The Python test runner extracts the real production functions into
 * xquic_reload_functions.inc and compiles them here against minimal ngx stubs
 * with T_NGX_XQUIC=1.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>

#define T_NGX_XQUIC                1
#define T_NGX_HAVE_XUDP            0
#define T_PIPES                    0
#define T_DYRELOAD                 0
#define NGX_SSL                    0
#define NGX_SSL_ASYNC              0
#define NGX_HTTP_SSL               0
#define NGX_HAVE_UNIX_DOMAIN       0
#define NGX_HAVE_REUSEPORT         1
#define NGX_BROKEN_SCM_RIGHTS      0
#define NGX_PROCS                  0
#define NGX_DEBUG                  0
#define NGX_HAVE_SA_RESTART        0

#define NGX_OK                     0
#define NGX_ERROR                 -1
#define NGX_AGAIN                 -2
#define NGX_DONE                  -4

#define NGX_LOG_EMERG              1
#define NGX_LOG_ALERT              2
#define NGX_LOG_CRIT               3
#define NGX_LOG_ERR                4
#define NGX_LOG_WARN               5
#define NGX_LOG_NOTICE             6
#define NGX_LOG_INFO               7
#define NGX_LOG_DEBUG              8
#define NGX_LOG_DEBUG_CORE         0x010
#define NGX_LOG_DEBUG_EVENT        0x040

#define NGX_PROCESS_SINGLE         0
#define NGX_PROCESS_MASTER         1
#define NGX_PROCESS_SIGNALLER      2
#define NGX_PROCESS_WORKER         3
#define NGX_PROCESS_HELPER         4

#define NGX_CMD_OPEN_CHANNEL       1
#define NGX_CMD_CLOSE_CHANNEL      2
#define NGX_CMD_QUIT               3
#define NGX_CMD_TERMINATE          4
#define NGX_CMD_REOPEN             5
#define NGX_CMD_RECONF             8

#define NGX_SHUTDOWN_SIGNAL        SIGQUIT
#define NGX_TERMINATE_SIGNAL       SIGTERM
#define NGX_NOACCEPT_SIGNAL        SIGWINCH
#define NGX_RECONFIGURE_SIGNAL     SIGHUP
#define NGX_REOPEN_SIGNAL          SIGUSR1
#define NGX_CHANGEBIN_SIGNAL       SIGUSR2
#define ngx_signal_value(n)        n

#define NGX_READ_EVENT             1
#define NGX_CLOSE_EVENT            1
#define NGX_USE_EPOLL_EVENT        0x00000040
#define NGX_USE_EVENTPORT_EVENT    0x00000100

#define NGX_ESRCH                  ESRCH
#define ngx_errno                  errno
#define ngx_socket_errno           errno
#define ngx_set_errno(err)         (errno = (err))
#define ngx_close_socket_n         "close()"

#define NGX_XQUIC_DISPATCH_RELOAD_TIME 300

typedef intptr_t   ngx_int_t;
typedef uintptr_t  ngx_uint_t;
typedef int        ngx_socket_t;
typedef int        ngx_fd_t;
typedef int        ngx_err_t;
typedef pid_t      ngx_pid_t;
typedef unsigned char u_char;
typedef uintptr_t  ngx_msec_t;

typedef struct ngx_log_s        ngx_log_t;
typedef struct ngx_pool_s       ngx_pool_t;
typedef struct ngx_event_s      ngx_event_t;
typedef struct ngx_connection_s ngx_connection_t;
typedef struct ngx_listening_s  ngx_listening_t;
typedef struct ngx_cycle_s      ngx_cycle_t;

typedef void (*ngx_event_handler_pt)(ngx_event_t *ev);

struct ngx_log_s {
    ngx_uint_t  log_level;
};

struct ngx_pool_s {
    int  destroyed;
};

typedef struct {
    size_t   len;
    u_char  *data;
} ngx_str_t;

typedef struct {
    void       *elts;
    ngx_uint_t  nelts;
    size_t      size;
    ngx_uint_t  nalloc;
    ngx_pool_t *pool;
} ngx_array_t;

struct ngx_event_s {
    void                 *data;
    ngx_event_handler_pt  handler;
    ngx_log_t            *log;
    unsigned              active:1;
    unsigned              timedout:1;
    unsigned              timer_set:1;
};

struct ngx_connection_s {
    void            *data;
    ngx_event_t     *read;
    ngx_event_t     *write;
    ngx_socket_t     fd;
    ngx_listening_t *listening;
    ngx_log_t       *log;
    ngx_pool_t      *pool;
    unsigned         shared:1;
    unsigned         close:1;
    unsigned         error:1;
};

struct ngx_listening_s {
    ngx_socket_t      fd;
    ngx_str_t         addr_text;
    ngx_connection_t *connection;
    unsigned          reuseport:1;
    unsigned          xquic:1;
    ngx_uint_t        worker;
};

struct ngx_cycle_s {
    void        ****conf_ctx;
    ngx_pool_t     *pool;
    ngx_log_t      *log;
    ngx_array_t     listening;
};

typedef struct {
    ngx_int_t   worker_processes;
    ngx_msec_t  shutdown_timeout;
} ngx_core_conf_t;

typedef struct {
    ngx_uint_t  command;
    ngx_pid_t   pid;
    ngx_int_t   slot;
    ngx_fd_t    fd;
} ngx_channel_t;

typedef struct {
    ngx_pid_t   pid;
    ngx_socket_t channel[2];
    unsigned    respawn:1;
    unsigned    just_spawn:1;
    unsigned    detached:1;
    unsigned    exiting:1;
    unsigned    exited:1;
} ngx_process_t;

typedef struct {
    int   signo;
    char *signame;
    char *name;
    void (*handler)(int signo, siginfo_t *siginfo, void *ucontext);
} ngx_signal_t;

typedef struct {
    int  dummy;
} xqc_engine_t;

typedef struct {
    uint8_t cid_len;
    uint8_t cid_buf[20];
} xqc_cid_t;

typedef struct {
    xqc_engine_t     *engine;
    xqc_cid_t         dcid;
    ngx_connection_t *connection;
} ngx_http_xquic_connection_t;

typedef struct {
    ngx_pool_t         *pool;
    ngx_socket_t       *reload_sock;
    ngx_array_t         xquic_ls;
    struct sockaddr_un *addr;
    ngx_int_t          *addrlen;
    ngx_connection_t   *connection;
    ngx_connection_t   *reload_conn;
    ngx_log_t          *log;
    xqc_engine_t       *xquic_engine;
    ngx_int_t           worker_processes;
    ngx_uint_t          reload_expire_time;
} ngx_xquic_intercom_ctx_t;

/* ---- Globals expected by extracted functions ---- */

static ngx_uint_t     ngx_process = NGX_PROCESS_WORKER;
static ngx_uint_t     ngx_worker = 0;
static ngx_uint_t     ngx_daemonized = 0;
static ngx_uint_t     ngx_test_config = 0;
static ngx_uint_t     ngx_event_flags = NGX_USE_EPOLL_EVENT;
static ngx_uint_t     ngx_accept_mutex_held = 0;
static ngx_uint_t     ngx_use_accept_mutex = 0;
static ngx_uint_t     ngx_xquic_reload_flag = 0;
static sig_atomic_t   ngx_xquic_read_reload_queue_flag = 0;

static sig_atomic_t   ngx_reap = 0;
static sig_atomic_t   ngx_sigio = 0;
static sig_atomic_t   ngx_sigalrm = 0;
static sig_atomic_t   ngx_terminate = 0;
static sig_atomic_t   ngx_quit = 0;
static sig_atomic_t   ngx_debug_quit = 0;
static sig_atomic_t   ngx_reconfigure = 0;
static sig_atomic_t   ngx_reopen = 0;
static sig_atomic_t   ngx_noaccept = 0;
static sig_atomic_t   ngx_change_binary = 0;
static ngx_pid_t      ngx_new_binary = 0;
static ngx_pid_t      ngx_parent = 1;
static ngx_uint_t     ngx_inherited = 0;

static ngx_process_t  ngx_processes[16];
static ngx_int_t      ngx_last_process = 0;

static ngx_log_t      g_log = { 0 };
static ngx_cycle_t    g_cycle;
static volatile ngx_cycle_t *ngx_cycle = &g_cycle;

static ngx_core_conf_t g_ccf;
static int             ngx_core_module = 0;
static void           *ngx_http_xquic_main_conf = NULL;
static ngx_xquic_intercom_ctx_t *g_intercom_ctx = NULL;

/* ---- Stubs and call counters ---- */

static int g_master_init_ctx_calls = 0;
static int g_add_event_calls = 0;
static int g_del_event_calls = 0;
static int g_del_timer_calls = 0;
static int g_free_conn_calls = 0;
static int g_close_conn_calls = 0;
static int g_close_socket_calls = 0;
static int g_closed_fds[32];
static int g_destroyed_pools = 0;
static int g_h3_conn_close_calls = 0;
static int g_h3_conn_close_rc = NGX_OK;
static int g_engine_main_logic_calls = 0;
static int g_empty_handler_calls = 0;
static time_t g_now_sec = 1700000000;

static ngx_channel_t g_channel_queue[8];
static int           g_channel_head = 0;
static int           g_channel_tail = 0;

static int           g_write_channel_rc = NGX_OK;
static int           g_write_channel_calls = 0;
static ngx_channel_t g_written_channels[16];
static int           g_written_fds[16];

static int           g_kill_calls = 0;
static ngx_pid_t     g_killed_pids[16];
static int           g_killed_signos[16];

static ngx_signal_t signals[] = {
    { NGX_RECONFIGURE_SIGNAL, "SIGHUP",  "reload", NULL },
    { NGX_REOPEN_SIGNAL,      "SIGUSR1", "reopen", NULL },
    { NGX_NOACCEPT_SIGNAL,    "SIGWINCH", "",      NULL },
    { NGX_TERMINATE_SIGNAL,   "SIGTERM", "stop",   NULL },
    { NGX_SHUTDOWN_SIGNAL,    "SIGQUIT", "quit",   NULL },
    { NGX_CHANGEBIN_SIGNAL,   "SIGUSR2", "",       NULL },
    { SIGALRM,                "SIGALRM", "",       NULL },
    { SIGINT,                 "SIGINT",  "",       NULL },
    { SIGIO,                  "SIGIO",   "",       NULL },
    { SIGCHLD,                "SIGCHLD", "",       NULL },
    { 0, NULL, "", NULL }
};

#define ngx_get_conf(conf_ctx, module) ((void) (conf_ctx), (void) (module), (void *) &g_ccf)
#define ngx_memzero(buf, n)            memset((buf), 0, (n))
#define ngx_time()                     (g_now_sec)

static void
ngx_log_error(ngx_uint_t level, ngx_log_t *log, ngx_err_t err,
    const char *fmt, ...)
{
    (void) level;
    (void) log;
    (void) err;
    (void) fmt;
}

#define ngx_log_debug0(...)            do { } while (0)
#define ngx_log_debug1(...)            do { } while (0)
#define ngx_log_debug2(...)            do { } while (0)
#define ngx_log_debug3(...)            do { } while (0)
#define ngx_log_debug4(...)            do { } while (0)
#define ngx_log_debug7(...)            do { } while (0)

static void
ngx_http_empty_handler(ngx_event_t *ev)
{
    (void) ev;
    g_empty_handler_calls++;
}

static ngx_int_t
xqc_h3_conn_close(xqc_engine_t *engine, const xqc_cid_t *cid)
{
    (void) engine;
    (void) cid;
    g_h3_conn_close_calls++;
    return g_h3_conn_close_rc;
}

static void
xqc_engine_main_logic(xqc_engine_t *engine)
{
    (void) engine;
    g_engine_main_logic_calls++;
}

static void *
ngx_array_push(ngx_array_t *a)
{
    if (a->nelts >= a->nalloc) {
        return NULL;
    }
    return (u_char *) a->elts + (a->nelts++) * a->size;
}

static ngx_int_t
ngx_add_event(ngx_event_t *ev, ngx_int_t event, ngx_uint_t flags)
{
    (void) event;
    (void) flags;
    ev->active = 1;
    g_add_event_calls++;
    return NGX_OK;
}

static ngx_int_t
ngx_del_event(ngx_event_t *ev, ngx_int_t event, ngx_uint_t flags)
{
    (void) event;
    (void) flags;
    ev->active = 0;
    g_del_event_calls++;
    return NGX_OK;
}

static void
ngx_del_timer(ngx_event_t *ev)
{
    ev->timer_set = 0;
    g_del_timer_calls++;
}

static ngx_int_t
ngx_del_conn(ngx_connection_t *c, ngx_uint_t flags)
{
    (void) c;
    (void) flags;
    return NGX_OK;
}

static void
ngx_free_connection(ngx_connection_t *c)
{
    (void) c;
    g_free_conn_calls++;
}

static int
ngx_close_socket(ngx_socket_t s)
{
    if (g_close_socket_calls < 32) {
        g_closed_fds[g_close_socket_calls] = s;
    }
    g_close_socket_calls++;
    return 0;
}

static void
ngx_close_connection(ngx_connection_t *c)
{
    g_close_conn_calls++;
    if (!c->shared && c->fd != (ngx_socket_t) -1) {
        ngx_close_socket(c->fd);
    }
    c->fd = (ngx_socket_t) -1;
}

static void
ngx_destroy_pool(ngx_pool_t *pool)
{
    if (pool) {
        pool->destroyed = 1;
    }
    g_destroyed_pools++;
}

static ngx_int_t
ngx_read_channel(ngx_socket_t s, ngx_channel_t *ch, size_t size, ngx_log_t *log)
{
    (void) s;
    (void) size;
    (void) log;
    if (g_channel_head >= g_channel_tail) {
        return NGX_AGAIN;
    }
    *ch = g_channel_queue[g_channel_head++];
    return (ngx_int_t) sizeof(ngx_channel_t);
}

static ngx_int_t
ngx_write_channel(ngx_socket_t s, ngx_channel_t *ch, size_t size, ngx_log_t *log)
{
    (void) size;
    (void) log;
    if (g_write_channel_calls < 16) {
        g_written_fds[g_write_channel_calls] = s;
        g_written_channels[g_write_channel_calls] = *ch;
    }
    g_write_channel_calls++;
    return g_write_channel_rc;
}

static int
mock_kill(ngx_pid_t pid, int signo)
{
    if (g_kill_calls < 16) {
        g_killed_pids[g_kill_calls] = pid;
        g_killed_signos[g_kill_calls] = signo;
    }
    g_kill_calls++;
    return 0;
}

static int
mock_close(int fd)
{
    return ngx_close_socket(fd);
}

static void
ngx_process_get_status(void)
{
}

static void
ngx_time_sigsafe_update(void)
{
}

static ngx_pid_t
ngx_getppid(void)
{
    return 1;
}

static ngx_int_t
ngx_xquic_intercom_master_init_ctx(ngx_cycle_t *cycle)
{
    (void) cycle;
    g_master_init_ctx_calls++;
    return NGX_OK;
}

static ngx_int_t
ngx_xquic_intercom_worker_init_addr(ngx_xquic_intercom_ctx_t *ctx, ngx_cycle_t *cycle)
{
    (void) ctx;
    (void) cycle;
    return NGX_OK;
}

static ngx_int_t
ngx_xquic_intercom_worker_init_connection(ngx_xquic_intercom_ctx_t *ctx, ngx_cycle_t *cycle)
{
    (void) ctx;
    (void) cycle;
    return NGX_OK;
}

#define kill(pid, sig)  mock_kill((pid), (sig))
#define close(fd)       mock_close((fd))

/* Extracted production functions from Tengine sources */
#include "xquic_reload_functions.inc"

#undef kill
#undef close

/* ---- Test runner helpers ---- */

static int g_failures = 0;

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

static void
reset_state(void)
{
    ngx_process = NGX_PROCESS_WORKER;
    ngx_worker = 0;
    ngx_daemonized = 0;
    ngx_test_config = 0;
    ngx_event_flags = NGX_USE_EPOLL_EVENT;
    ngx_xquic_reload_flag = 0;
    ngx_xquic_read_reload_queue_flag = 0;

    ngx_reap = 0;
    ngx_sigio = 0;
    ngx_sigalrm = 0;
    ngx_terminate = 0;
    ngx_quit = 0;
    ngx_debug_quit = 0;
    ngx_reconfigure = 0;
    ngx_reopen = 0;
    ngx_noaccept = 0;
    ngx_change_binary = 0;
    ngx_new_binary = 0;
    ngx_inherited = 0;

    memset(ngx_processes, 0, sizeof(ngx_processes));
    ngx_last_process = 0;

    memset(&g_cycle, 0, sizeof(g_cycle));
    g_cycle.log = &g_log;
    ngx_cycle = &g_cycle;

    memset(&g_ccf, 0, sizeof(g_ccf));
    g_ccf.worker_processes = 2;

    ngx_http_xquic_main_conf = NULL;
    g_intercom_ctx = NULL;

    g_master_init_ctx_calls = 0;
    g_add_event_calls = 0;
    g_del_event_calls = 0;
    g_del_timer_calls = 0;
    g_free_conn_calls = 0;
    g_close_conn_calls = 0;
    g_close_socket_calls = 0;
    memset(g_closed_fds, 0, sizeof(g_closed_fds));
    g_destroyed_pools = 0;
    g_h3_conn_close_calls = 0;
    g_h3_conn_close_rc = NGX_OK;
    g_engine_main_logic_calls = 0;
    g_empty_handler_calls = 0;

    g_channel_head = 0;
    g_channel_tail = 0;
    g_write_channel_rc = NGX_OK;
    g_write_channel_calls = 0;
    memset(g_written_channels, 0, sizeof(g_written_channels));
    memset(g_written_fds, 0, sizeof(g_written_fds));
    g_kill_calls = 0;
    memset(g_killed_pids, 0, sizeof(g_killed_pids));
    memset(g_killed_signos, 0, sizeof(g_killed_signos));
}

static int
fd_was_closed(int fd)
{
    int i;
    for (i = 0; i < g_close_socket_calls && i < 32; i++) {
        if (g_closed_fds[i] == fd) {
            return 1;
        }
    }
    return 0;
}

/* ---- Test 1: ngx_signal_worker_processes maps NGX_RECONFIGURE_SIGNAL ---- */
static void
test_signal_worker_processes_reconf(void)
{
    reset_state();
    ngx_last_process = 3;

    /* slot 0: active old worker */
    ngx_processes[0].pid = 1001;
    ngx_processes[0].channel[0] = 30;
    ngx_processes[0].exiting = 0;
    ngx_processes[0].just_spawn = 0;

    /* slot 1: already exiting older worker -> must be skipped on RECONF */
    ngx_processes[1].pid = 1000;
    ngx_processes[1].channel[0] = 31;
    ngx_processes[1].exiting = 1;

    /* slot 2: newly spawned worker -> cleared just_spawn and skipped */
    ngx_processes[2].pid = 1002;
    ngx_processes[2].channel[0] = 32;
    ngx_processes[2].just_spawn = 1;

    ngx_signal_worker_processes(&g_cycle, ngx_signal_value(NGX_RECONFIGURE_SIGNAL));

    CHECK(g_write_channel_calls == 1);
    CHECK(g_written_fds[0] == 30);
    CHECK(g_written_channels[0].command == NGX_CMD_RECONF);
    CHECK(ngx_processes[0].exiting == 1);
    CHECK(ngx_processes[2].just_spawn == 0);
    CHECK(g_kill_calls == 0);

    /* When channel write fails, fall back to kill(pid, NGX_RECONFIGURE_SIGNAL). */
    reset_state();
    ngx_last_process = 1;
    ngx_processes[0].pid = 2001;
    ngx_processes[0].channel[0] = 40;
    g_write_channel_rc = NGX_ERROR;

    ngx_signal_worker_processes(&g_cycle, ngx_signal_value(NGX_RECONFIGURE_SIGNAL));
    CHECK(g_kill_calls == 1);
    CHECK(g_killed_pids[0] == 2001);
    CHECK(g_killed_signos[0] == NGX_RECONFIGURE_SIGNAL);
    CHECK(ngx_processes[0].exiting == 1);
}

/* ---- Test 2: channel & signal handlers arm reload queue flag ---- */
static void
test_reload_queue_flag_arming(void)
{
    ngx_connection_t chan_conn;
    ngx_event_t      chan_ev;

    reset_state();
    memset(&chan_conn, 0, sizeof(chan_conn));
    memset(&chan_ev, 0, sizeof(chan_ev));
    chan_conn.fd = 99;
    chan_ev.data = &chan_conn;
    chan_ev.log = &g_log;

    /* NGX_CMD_RECONF must set quit, reconfigure, and read_reload_queue_flag. */
    g_channel_queue[0].command = NGX_CMD_RECONF;
    g_channel_tail = 1;
    ngx_channel_handler(&chan_ev);

    CHECK(ngx_quit == 1);
    CHECK(ngx_reconfigure == 1);
    CHECK(ngx_xquic_read_reload_queue_flag == 1);

    /* Plain NGX_CMD_QUIT must NOT arm the reload queue. */
    reset_state();
    g_channel_queue[0].command = NGX_CMD_QUIT;
    g_channel_tail = 1;
    ngx_channel_handler(&chan_ev);

    CHECK(ngx_quit == 1);
    CHECK(ngx_reconfigure == 0);
    CHECK(ngx_xquic_read_reload_queue_flag == 0);

    /* Worker SIGHUP fallback must arm quit, reconfigure, and reload queue flag. */
    reset_state();
    ngx_process = NGX_PROCESS_WORKER;
    ngx_signal_handler(NGX_RECONFIGURE_SIGNAL, NULL, NULL);

    CHECK(ngx_quit == 1);
    CHECK(ngx_reconfigure == 1);
    CHECK(ngx_xquic_read_reload_queue_flag == 1);

    /* Worker SIGQUIT must NOT arm reload queue flag. */
    reset_state();
    ngx_process = NGX_PROCESS_WORKER;
    ngx_signal_handler(NGX_SHUTDOWN_SIGNAL, NULL, NULL);

    CHECK(ngx_quit == 1);
    CHECK(ngx_xquic_read_reload_queue_flag == 0);
}

/* ---- Test 3: ngx_test_config skips master intercom socket creation ---- */
static void
test_config_check_skips_master_init(void)
{
    int fake_qmcf = 1;

    reset_state();
    ngx_http_xquic_main_conf = &fake_qmcf;
    ngx_test_config = 1;

    CHECK(ngx_http_xquic_module_init(&g_cycle) == NGX_OK);
    CHECK(g_master_init_ctx_calls == 0);

    ngx_test_config = 0;
    CHECK(ngx_http_xquic_module_init(&g_cycle) == NGX_OK);
    CHECK(g_master_init_ctx_calls == 1);
}

/* ---- Test 4: xquic_ls collects reuseport + non-reuseport & intercom exit ---- */
static void
test_intercom_xquic_ls_and_exit(void)
{
    ngx_xquic_intercom_ctx_t ctx;
    ngx_pool_t               pool;
    ngx_listening_t          ls[4];
    ngx_listening_t         *xquic_ls_buf[8];
    ngx_connection_t         ls_conn[4];
    ngx_event_t              ls_rev[4];
    ngx_connection_t         normal_conn, reload_conn;
    ngx_event_t              reload_rev;
    xqc_engine_t             engine;

    reset_state();
    ngx_process = NGX_PROCESS_WORKER;
    ngx_worker = 1;
    ngx_xquic_reload_flag = 1;

    memset(&ctx, 0, sizeof(ctx));
    memset(&pool, 0, sizeof(pool));
    memset(ls, 0, sizeof(ls));
    memset(ls_conn, 0, sizeof(ls_conn));
    memset(ls_rev, 0, sizeof(ls_rev));
    memset(&normal_conn, 0, sizeof(normal_conn));
    memset(&reload_conn, 0, sizeof(reload_conn));
    memset(&reload_rev, 0, sizeof(reload_rev));

    ctx.pool = &pool;
    ctx.xquic_ls.elts = xquic_ls_buf;
    ctx.xquic_ls.nelts = 0;
    ctx.xquic_ls.size = sizeof(ngx_listening_t *);
    ctx.xquic_ls.nalloc = 8;

    normal_conn.fd = 60;
    normal_conn.shared = 0;
    reload_conn.fd = 61;
    reload_conn.shared = 1;
    reload_conn.read = &reload_rev;
    ctx.connection = &normal_conn;
    ctx.reload_conn = &reload_conn;
    g_intercom_ctx = &ctx;

    /* ls[0]: non-reuseport xquic -> must be collected */
    ls[0].fd = 70; ls[0].xquic = 1; ls[0].reuseport = 0; ls[0].worker = 0;
    /* ls[1]: reuseport xquic worker 0 -> must NOT be collected by worker 1 */
    ls[1].fd = 71; ls[1].xquic = 1; ls[1].reuseport = 1; ls[1].worker = 0;
    /* ls[2]: reuseport xquic worker 1 -> must be collected */
    ls[2].fd = 72; ls[2].xquic = 1; ls[2].reuseport = 1; ls[2].worker = 1;
    /* ls[3]: plain TCP listener -> must NOT be collected */
    ls[3].fd = 73; ls[3].xquic = 0; ls[3].reuseport = 0; ls[3].worker = 0;

    for (int i = 0; i < 4; i++) {
        ls_conn[i].fd = ls[i].fd;
        ls_conn[i].read = &ls_rev[i];
        ls[i].connection = &ls_conn[i];
    }

    g_cycle.listening.elts = ls;
    g_cycle.listening.nelts = 4;

    CHECK(ngx_xquic_intercom_worker_init_ctx(&g_cycle, &engine) == NGX_OK);
    CHECK(ctx.xquic_ls.nelts == 2);
    CHECK(xquic_ls_buf[0] == &ls[0]);
    CHECK(xquic_ls_buf[1] == &ls[2]);
    CHECK(ctx.reload_expire_time == (ngx_uint_t) (g_now_sec + NGX_XQUIC_DISPATCH_RELOAD_TIME));

    /* Adding reload intercom event must be idempotent. */
    ngx_xquic_reload_flag = 0;
    ngx_xquic_add_reload_intercom_socket_event();
    CHECK(g_add_event_calls == 1);
    CHECK(reload_rev.active == 1);

    ngx_xquic_add_reload_intercom_socket_event();
    CHECK(g_add_event_calls == 1);

    /*
     * On worker exit, ngx_xquic_intercom_exit() must:
     *  - delete active reload_conn read event before closing shared conn
     *  - keep master-owned reload_conn fd (61) unclosed
     *  - close normal_conn fd (60)
     *  - close and free preserved xquic_ls listeners (70, 72) even after
     *    cycle->listening.nelts has been zeroed by ngx_close_listening_sockets.
     */
    g_cycle.listening.nelts = 0;
    ngx_xquic_intercom_exit();

    CHECK(g_intercom_ctx == NULL);
    CHECK(pool.destroyed == 1);
    CHECK(reload_rev.active == 0);
    CHECK(g_del_event_calls == 1);
    CHECK(g_close_conn_calls == 2);
    CHECK(fd_was_closed(60) == 1);
    CHECK(fd_was_closed(61) == 0);
    CHECK(fd_was_closed(70) == 1);
    CHECK(fd_was_closed(72) == 1);
    CHECK(ls[0].fd == -1 && ls[0].connection == NULL);
    CHECK(ls[2].fd == -1 && ls[2].connection == NULL);
    CHECK(g_free_conn_calls == 2);
}

/* ---- Test 5: ngx_close_listening_sockets preserves worker xquic fds ---- */
static void
test_close_listening_sockets_preserves_xquic_fds(void)
{
    ngx_listening_t  ls[4];
    ngx_connection_t conn[4];
    ngx_event_t      rev[4];

    reset_state();
    ngx_process = NGX_PROCESS_WORKER;
    ngx_worker = 1;

    memset(ls, 0, sizeof(ls));
    memset(conn, 0, sizeof(conn));
    memset(rev, 0, sizeof(rev));

    /* ls[0]: non-reuseport xquic -> keep fd 50, delete read event & timer */
    ls[0].fd = 50; ls[0].xquic = 1; ls[0].reuseport = 0; ls[0].worker = 0;
    /* ls[1]: reuseport xquic worker 1 -> keep fd 51, delete read event */
    ls[1].fd = 51; ls[1].xquic = 1; ls[1].reuseport = 1; ls[1].worker = 1;
    /* ls[2]: reuseport xquic worker 0 -> close fd 52 */
    ls[2].fd = 52; ls[2].xquic = 1; ls[2].reuseport = 1; ls[2].worker = 0;
    /* ls[3]: plain TCP -> close fd 53 */
    ls[3].fd = 53; ls[3].xquic = 0; ls[3].reuseport = 0; ls[3].worker = 0;

    for (int i = 0; i < 4; i++) {
        conn[i].fd = ls[i].fd;
        conn[i].read = &rev[i];
        rev[i].active = 1;
        rev[i].timer_set = (i == 0) ? 1 : 0;
        ls[i].connection = &conn[i];
    }

    g_cycle.listening.elts = ls;
    g_cycle.listening.nelts = 4;

    ngx_close_listening_sockets(&g_cycle);

    CHECK(ls[0].fd == 50);
    CHECK(rev[0].active == 0);
    CHECK(rev[0].timer_set == 0);
    CHECK(fd_was_closed(50) == 0);

    CHECK(ls[1].fd == 51);
    CHECK(rev[1].active == 0);
    CHECK(fd_was_closed(51) == 0);

    CHECK(ls[2].fd == -1);
    CHECK(fd_was_closed(52) == 1);

    CHECK(ls[3].fd == -1);
    CHECK(fd_was_closed(53) == 1);

    /* Fallback ngx_http_xquic_close_reuseport_fd must close both 50 and 51. */
    g_cycle.listening.nelts = 4;
    ngx_http_xquic_close_reuseport_fd(&g_cycle);
    CHECK(ls[0].fd == -1 && ls[0].connection == NULL);
    CHECK(ls[1].fd == -1 && ls[1].connection == NULL);
    CHECK(fd_was_closed(50) == 1);
    CHECK(fd_was_closed(51) == 1);

    /* Master process must close even xquic listening fds. */
    reset_state();
    ngx_process = NGX_PROCESS_MASTER;
    memset(ls, 0, sizeof(ls));
    memset(conn, 0, sizeof(conn));
    memset(rev, 0, sizeof(rev));
    ls[0].fd = 80; ls[0].xquic = 1; ls[0].reuseport = 0;
    conn[0].fd = 80; conn[0].read = &rev[0]; rev[0].active = 1;
    ls[0].connection = &conn[0];
    g_cycle.listening.elts = ls;
    g_cycle.listening.nelts = 1;

    ngx_close_listening_sockets(&g_cycle);
    CHECK(ls[0].fd == -1);
    CHECK(fd_was_closed(80) == 1);
}

/* ---- Test 6: worker_shutdown_timeout closes active QUIC connections ---- */
static void
test_shutdown_timer_closes_quic_connection(void)
{
    ngx_listening_t             ls;
    ngx_connection_t            lc, c;
    ngx_event_t                 rev;
    ngx_http_xquic_connection_t qc;
    xqc_engine_t                engine;

    reset_state();
    memset(&ls, 0, sizeof(ls));
    memset(&lc, 0, sizeof(lc));
    memset(&c, 0, sizeof(c));
    memset(&rev, 0, sizeof(rev));
    memset(&qc, 0, sizeof(qc));

    ls.xquic = 1;
    ls.connection = &lc;
    qc.engine = &engine;
    qc.connection = &c;
    qc.dcid.cid_len = 8;

    c.fd = 90;
    c.listening = &ls;
    c.data = &qc;
    c.read = &rev;
    rev.data = &c;
    rev.handler = ngx_http_xquic_read_handler;

    /* Normal event (c->close == 0): must be a no-op. */
    c.close = 0;
    rev.handler(&rev);
    CHECK(g_h3_conn_close_calls == 0);
    CHECK(g_engine_main_logic_calls == 0);
    CHECK(rev.handler == ngx_http_xquic_read_handler);

    /* Shutdown timeout sets c->close = 1 and invokes c->read->handler. */
    c.close = 1;
    c.error = 1;
    rev.handler(&rev);
    CHECK(g_h3_conn_close_calls == 1);
    CHECK(g_engine_main_logic_calls == 1);
    CHECK(rev.handler == ngx_http_empty_handler);

    /* Re-invocation must be a no-op (handler reset to empty). */
    rev.handler(&rev);
    CHECK(g_h3_conn_close_calls == 1);
    CHECK(g_empty_handler_calls == 1);
}

int
main(void)
{
    test_signal_worker_processes_reconf();
    test_reload_queue_flag_arming();
    test_config_check_skips_master_init();
    test_intercom_xquic_ls_and_exit();
    test_close_listening_sockets_preserves_xquic_fds();
    test_shutdown_timer_closes_quic_connection();

    if (g_failures != 0) {
        fprintf(stderr, "%d test assertion(s) failed\n", g_failures);
        return 1;
    }

    printf("all xquic reload unit tests passed\n");
    return 0;
}
