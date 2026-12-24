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
#include <stddef.h>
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
#define T_NGX_SSL_HANDSHAKE_TIME   0
#define NGX_SSL                    0
#define NGX_SSL_ASYNC              0
#define NGX_HTTP_SSL               0
#define NGX_HAVE_UNIX_DOMAIN       0
#define NGX_HAVE_REUSEPORT         1
#define NGX_BROKEN_SCM_RIGHTS      0
#define NGX_PROCS                  1
#define NGX_DEBUG                  0
#define NGX_HAVE_SA_RESTART        0
#define NGX_XQUIC_SUPPORT_CID_ROUTE 1

#define NGX_OK                     0
#define NGX_ERROR                 -1
#define NGX_AGAIN                 -2
#define NGX_DONE                  -4
#define NGX_DECLINED              -5

#define NGX_SOCKADDR_STRLEN        128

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
#define NGX_PROCESS_PROC           5

#define NGX_CMD_OPEN_CHANNEL       1
#define NGX_CMD_CLOSE_CHANNEL      2
#define NGX_CMD_QUIT               3
#define NGX_CMD_TERMINATE          4
#define NGX_CMD_REOPEN             5
#define NGX_CMD_XQUIC_PRERELOAD    8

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

#define NGX_XQUIC_PKT_LONG                          (0x80)
#define NGX_XQUIC_PKT_TYPE                          (0x30)
#define NGX_XQUIC_PKT_TYPE_INITIAL                  (0x0)
#define NGX_XQUIC_PKT_TYPE_0RTT                     (0x1)
#define NGX_XQUIC_PACKET_NO_DISPATCH                NGX_OK
#define NGX_XQUIC_PACKET_DISPATCH_INTERCOM          (NGX_OK + 1)
#define NGX_XQUIC_PACKET_DISPATCH_RELOAD_INTERCOM   (NGX_OK + 2)
#define NGX_XQUIC_PACKET_DISPATCH_ERROR             NGX_ERROR
#define NGX_XQUIC_DISPATCH_RELOAD_TIME              300

#define NGX_HTTP_VERSION_30        3000
#define NGX_HTTP_CONNECTION_CLOSE  1
#define NGX_HTTP_INTERNAL_SERVER_ERROR 500
#define NGX_TCP_NODELAY_DISABLED   1
#define NGX_INT32_LEN              (sizeof("-2147483648") - 1)
#define NGX_CONF_OK                NULL
#define NGX_CONF_ERROR             (void *) -1

#define ngx_strlen(s)              strlen((const char *) (s))
#define ngx_strncmp(s1, s2, n)     strncmp((const char *) (s1), (const char *) (s2), (n))
#define ngx_memcpy(dst, src, n)    memcpy((dst), (src), (n))
#define ngx_str_set(str, text)                                                \
    (str)->len = sizeof(text) - 1; (str)->data = (u_char *) text
#define ngx_http_xquic_index(qmcf, sid) ((void) (qmcf), (ngx_uint_t) ((sid) & 7))
#define ngx_is_init_cycle(cycle)   ((cycle)->conf_ctx == NULL)

#define NGX_ESRCH                  ESRCH
#define ngx_errno                  errno
#define ngx_socket_errno           errno
#define ngx_set_errno(err)         (errno = (err))
#define ngx_close_socket_n         "close()"

typedef intptr_t      ngx_int_t;
typedef uintptr_t     ngx_uint_t;
typedef int           ngx_socket_t;
typedef int           ngx_fd_t;
typedef int           ngx_err_t;
typedef pid_t         ngx_pid_t;
typedef unsigned char u_char;
typedef uintptr_t     ngx_msec_t;
typedef uint64_t      xqc_msec_t;

typedef struct ngx_log_s        ngx_log_t;
typedef struct ngx_pool_s       ngx_pool_t;
typedef struct ngx_event_s      ngx_event_t;
typedef struct ngx_connection_s ngx_connection_t;
typedef struct ngx_listening_s  ngx_listening_t;
typedef struct ngx_cycle_s      ngx_cycle_t;

typedef void (*ngx_event_handler_pt)(ngx_event_t *ev);

struct ngx_log_s {
    ngx_uint_t  log_level;
    void       *data;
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

typedef struct {
    int  dummy;
} ngx_queue_t;

struct ngx_event_s {
    void                 *data;
    ngx_event_handler_pt  handler;
    ngx_log_t            *log;
    unsigned              write:1;
    unsigned              active:1;
    unsigned              ready:1;
    unsigned              timedout:1;
    unsigned              timer_set:1;
    unsigned              posted:1;
};

struct ngx_connection_s {
    void            *data;
    ngx_event_t     *read;
    ngx_event_t     *write;
    ngx_socket_t     fd;
    ngx_listening_t *listening;
    ngx_log_t       *log;
    ngx_pool_t      *pool;
    off_t            sent;
    ngx_uint_t       requests;
    unsigned         buffered:8;
    unsigned         sndlowat:1;
    unsigned         tcp_nodelay:2;
    unsigned         shared:1;
    unsigned         idle:1;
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
    ngx_cycle_t    *old_cycle;
};

typedef struct {
    ngx_cycle_t    *cycle;
    ngx_log_t      *log;
} ngx_conf_t;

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
    ngx_pid_t    pid;
    ngx_socket_t channel[2];
    unsigned     respawn:1;
    unsigned     just_spawn:1;
    unsigned     detached:1;
    unsigned     exiting:1;
    unsigned     exited:1;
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
    int  dummy;
} xqc_h3_conn_t;

typedef struct {
    uint8_t cid_len;
    uint8_t cid_buf[20];
} xqc_cid_t;

typedef struct ngx_xquic_list_node_s ngx_xquic_list_node_t;
struct ngx_xquic_list_node_s {
    void                  *entry;
    ngx_xquic_list_node_t *next;
};

typedef struct ngx_http_v3_stream_s ngx_http_v3_stream_t;
typedef struct ngx_http_request_s   ngx_http_request_t;

typedef struct {
    ngx_connection_t   *connection;
    ngx_http_request_t *request;
    ngx_http_request_t *current_request;
} ngx_http_log_ctx_t;

typedef void (*ngx_http_cleanup_pt)(void *data);

typedef struct {
    ngx_http_cleanup_pt  handler;
    void                *data;
} ngx_http_cleanup_t;

typedef struct {
    int  dummy;
} ngx_buf_t;

typedef struct {
    int  dummy;
} ngx_list_t;

typedef struct {
    ngx_list_t  headers;
    ngx_uint_t  connection_type;
} ngx_http_headers_in_t;

typedef struct {
    int  dummy;
} ngx_table_elt_t;

typedef struct {
    size_t  client_header_buffer_size;
} ngx_http_core_srv_conf_t;

struct ngx_http_request_s {
    ngx_pool_t            *pool;
    ngx_connection_t      *connection;
    ngx_str_t              http_protocol;
    ngx_uint_t             http_version;
    unsigned               valid_location:1;
    ngx_buf_t             *header_in;
    ngx_http_headers_in_t  headers_in;
    ngx_http_v3_stream_t  *xqstream;
};

typedef struct {
    xqc_engine_t            *engine;
    xqc_cid_t                dcid;
    ngx_pool_t              *pool;
    ngx_connection_t        *connection;
    void                    *http_connection;
    ngx_connection_t        *free_fake_connections;
    ngx_http_v3_stream_t    *free_streams;
    ngx_xquic_list_node_t  **streams_index;
    ngx_uint_t               processing;
    ngx_uint_t               active_streams;
    unsigned                 closing:1;
} ngx_http_xquic_connection_t;

struct ngx_http_v3_stream_s {
    uint64_t                      id;
    ngx_xquic_list_node_t        *list_node;
    ngx_http_request_t           *request;
    ngx_http_xquic_connection_t  *connection;
    ngx_http_v3_stream_t         *next;
};

typedef struct {
    xqc_engine_t *xquic_engine;
    ngx_str_t     intercom_socket_path;
    ngx_str_t     intercom_reload_socket_path;
} ngx_http_xquic_main_conf_t;

typedef struct {
    struct {
        xqc_cid_t dcid;
    } xquic;
    struct sockaddr local_sockaddr;
    socklen_t       local_socklen;
    struct sockaddr sockaddr;
    socklen_t       socklen;
    u_char          buf[64];
    size_t          len;
} ngx_xquic_recv_packet_t;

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
static ngx_pid_t      ngx_pid = 1001;
static ngx_uint_t     ngx_exiting = 0;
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
static ngx_queue_t    ngx_posted_events;

static ngx_log_t      g_log = { 0 };
static ngx_cycle_t    g_cycle;
static volatile ngx_cycle_t *ngx_cycle = &g_cycle;

static ngx_core_conf_t            g_ccf;
static xqc_engine_t               g_engine;
static ngx_http_xquic_main_conf_t g_qmcf;
static ngx_http_xquic_main_conf_t *g_old_qmcf = NULL;
static int                        ngx_core_module = 0;
static int                        ngx_http_core_module = 0;
static int                        ngx_http_xquic_module = 0;
static void                      *ngx_http_xquic_main_conf = NULL;
static ngx_xquic_intercom_ctx_t  *g_intercom_ctx = NULL;
static ngx_http_core_srv_conf_t   g_cscf = { 1024 };
static ngx_http_request_t         g_fake_req;
static ngx_buf_t                  g_fake_buf;
static ngx_http_cleanup_t         g_fake_cln;
static ngx_pool_t                 g_fake_req_pool;
static u_char                     g_slab[16384];
static size_t                     g_slab_off = 0;

/* ---- Stubs and call counters ---- */

static int g_master_init_ctx_calls = 0;
static int g_add_event_calls = 0;
static int g_del_event_calls = 0;
static ngx_uint_t g_last_del_event_flags = 999;
static int g_del_timer_calls = 0;
static int g_post_event_calls = 0;
static ngx_event_t *g_last_posted_event = NULL;
static int g_delete_posted_event_calls = 0;
static ngx_event_t *g_last_deleted_posted_event = NULL;
static int g_free_conn_calls = 0;
static int g_close_conn_calls = 0;
static int g_close_socket_calls = 0;
static int g_closed_fds[32];
static int g_destroyed_pools = 0;
static int g_h3_conn_close_calls = 0;
static int g_h3_conn_close_rc = NGX_OK;
static int g_engine_main_logic_calls = 0;
static int g_empty_handler_calls = 0;
static int g_packet_process_calls = 0;
static ngx_connection_t *g_last_packet_process_conn = NULL;
static time_t g_now_sec = 1700000000;

static int      g_cid_route_on = 1;
static int      g_cid_decode_rc = NGX_OK;
static uint32_t g_cid_worker_id = 0;
static uint32_t g_cid_pid = 1001;
static int      g_sockaddr_cmp_rc = NGX_OK;

static ngx_channel_t g_channel_queue[8];
static int           g_channel_head = 0;
static int           g_channel_tail = 0;

static int           g_write_channel_rc = NGX_OK;
static int           g_write_channel_calls = 0;
static ngx_channel_t g_written_channels[16];
static int           g_written_fds[16];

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
#define ngx_http_get_module_srv_conf(r, module) \
    ((void) (r), (void) (module), &g_cscf)
#define ngx_http_cycle_get_module_main_conf(cycle, module) \
    ((void) (module), ((cycle) == &g_cycle ? &g_qmcf : g_old_qmcf))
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

static void
ngx_conf_log_error(ngx_uint_t level, ngx_conf_t *cf, ngx_err_t err,
    const char *fmt, ...)
{
    (void) level;
    (void) cf;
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

static const char *
xqc_dcid_str(xqc_engine_t *engine, const xqc_cid_t *cid)
{
    (void) engine;
    (void) cid;
    return "dcid";
}

static uint64_t
ngx_xquic_get_time(void)
{
    return (uint64_t) g_now_sec * 1000000ULL;
}

static ngx_int_t
ngx_xquic_is_cid_route_on(ngx_cycle_t *cycle)
{
    (void) cycle;
    return g_cid_route_on;
}

static ngx_int_t
ngx_xquic_get_worker_id_pid_from_cid(ngx_xquic_recv_packet_t *packet,
    uint32_t *worker_id, uint32_t *pid)
{
    (void) packet;
    if (g_cid_decode_rc != NGX_OK) {
        return g_cid_decode_rc;
    }
    *worker_id = g_cid_worker_id;
    *pid = g_cid_pid;
    return NGX_OK;
}

static ngx_int_t
ngx_xquic_sockaddr_cmp_listen(ngx_listening_t *ls, struct sockaddr *addr)
{
    (void) ls;
    (void) addr;
    return g_sockaddr_cmp_rc;
}

static size_t
ngx_sock_ntop(struct sockaddr *sa, socklen_t socklen, u_char *text,
    size_t len, ngx_uint_t port)
{
    (void) sa;
    (void) socklen;
    (void) port;
    if (len > 0) {
        text[0] = '0';
        return 1;
    }
    return 0;
}

static int
xqc_engine_packet_process(xqc_engine_t *engine, const u_char *buf, size_t len,
    const struct sockaddr *local_addr, socklen_t local_addrlen,
    const struct sockaddr *peer_addr, socklen_t peer_addrlen,
    xqc_msec_t recv_time, void *user_data)
{
    (void) engine;
    (void) buf;
    (void) len;
    (void) local_addr;
    (void) local_addrlen;
    (void) peer_addr;
    (void) peer_addrlen;
    (void) recv_time;
    g_packet_process_calls++;
    g_last_packet_process_conn = (ngx_connection_t *) user_data;
    return 0;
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
    ev->active = 0;
    g_del_event_calls++;
    g_last_del_event_flags = flags;
    return NGX_OK;
}

static void
ngx_del_timer(ngx_event_t *ev)
{
    ev->timer_set = 0;
    g_del_timer_calls++;
}

static void
ngx_post_event(ngx_event_t *ev, ngx_queue_t *q)
{
    (void) q;
    ev->posted = 1;
    g_post_event_calls++;
    g_last_posted_event = ev;
}

static void
ngx_delete_posted_event(ngx_event_t *ev)
{
    ev->posted = 0;
    g_delete_posted_event_calls++;
    g_last_deleted_posted_event = ev;
}

static void *
ngx_palloc(ngx_pool_t *pool, size_t size)
{
    size_t  aligned;
    void   *p;

    (void) pool;
    aligned = (size + 15) & ~(size_t) 15;
    if (g_slab_off + aligned > sizeof(g_slab)) {
        return NULL;
    }
    p = g_slab + g_slab_off;
    g_slab_off += aligned;
    return p;
}

static void *
ngx_pcalloc(ngx_pool_t *pool, size_t size)
{
    void *p = ngx_palloc(pool, size);
    if (p != NULL) {
        memset(p, 0, size);
    }
    return p;
}

static void
ngx_http_v3_close_stream_handler(ngx_event_t *ev)
{
    (void) ev;
}

static void
ngx_http_v3_request_cleanup(void *data)
{
    (void) data;
}

static ngx_http_request_t *
ngx_http_create_request(ngx_connection_t *c)
{
    memset(&g_fake_req, 0, sizeof(g_fake_req));
    g_fake_req.pool = &g_fake_req_pool;
    g_fake_req.connection = c;
    return &g_fake_req;
}

static void
ngx_http_free_request(ngx_http_request_t *r, ngx_int_t rc)
{
    (void) r;
    (void) rc;
}

static ngx_buf_t *
ngx_create_temp_buf(ngx_pool_t *pool, size_t size)
{
    (void) pool;
    (void) size;
    return &g_fake_buf;
}

static ngx_int_t
ngx_list_init(ngx_list_t *list, ngx_pool_t *pool, ngx_uint_t n, size_t size)
{
    (void) list;
    (void) pool;
    (void) n;
    (void) size;
    return NGX_OK;
}

static ngx_http_cleanup_t *
ngx_http_cleanup_add(ngx_http_request_t *r, size_t size)
{
    (void) r;
    (void) size;
    memset(&g_fake_cln, 0, sizeof(g_fake_cln));
    return &g_fake_cln;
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

void ngx_xquic_close_listening(ngx_listening_t *ls, ngx_log_t *log);
void ngx_http_v3_check_idle_and_exit(ngx_http_xquic_connection_t *h3c);

#define close(fd)  mock_close((fd))

/* Extracted production functions from Tengine sources */
#include "xquic_reload_functions.inc"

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
    ngx_pid = 1001;
    ngx_exiting = 0;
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
    memset(&g_qmcf, 0, sizeof(g_qmcf));
    g_qmcf.xquic_engine = &g_engine;
    g_old_qmcf = NULL;

    ngx_http_xquic_main_conf = NULL;
    g_intercom_ctx = NULL;

    g_master_init_ctx_calls = 0;
    g_add_event_calls = 0;
    g_del_event_calls = 0;
    g_last_del_event_flags = 999;
    g_del_timer_calls = 0;
    g_post_event_calls = 0;
    g_last_posted_event = NULL;
    g_delete_posted_event_calls = 0;
    g_last_deleted_posted_event = NULL;
    g_slab_off = 0;
    g_free_conn_calls = 0;
    g_close_conn_calls = 0;
    g_close_socket_calls = 0;
    memset(g_closed_fds, 0, sizeof(g_closed_fds));
    g_destroyed_pools = 0;
    g_h3_conn_close_calls = 0;
    g_h3_conn_close_rc = NGX_OK;
    g_engine_main_logic_calls = 0;
    g_empty_handler_calls = 0;
    g_packet_process_calls = 0;
    g_last_packet_process_conn = NULL;

    g_cid_route_on = 1;
    g_cid_decode_rc = NGX_OK;
    g_cid_worker_id = 0;
    g_cid_pid = 1001;
    g_sockaddr_cmp_rc = NGX_OK;

    g_channel_head = 0;
    g_channel_tail = 0;
    g_write_channel_rc = NGX_OK;
    g_write_channel_calls = 0;
    memset(g_written_channels, 0, sizeof(g_written_channels));
    memset(g_written_fds, 0, sizeof(g_written_fds));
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

/* ---- Test 1: master sends NGX_CMD_XQUIC_PRERELOAD before spawning ---- */
static void
test_prereload_channel_broadcast(void)
{
    reset_state();
    ngx_last_process = 5;

    /* slot 0: live worker -> must receive NGX_CMD_XQUIC_PRERELOAD, stay exiting=0 */
    ngx_processes[0].pid = 1001;
    ngx_processes[0].channel[0] = 30;
    ngx_processes[0].exiting = 0;

    /* slot 1: already exiting older worker -> skipped */
    ngx_processes[1].pid = 1000;
    ngx_processes[1].channel[0] = 31;
    ngx_processes[1].exiting = 1;

    /* slot 2: detached process -> skipped */
    ngx_processes[2].pid = 1002;
    ngx_processes[2].channel[0] = 32;
    ngx_processes[2].detached = 1;

    /* slot 3: live worker 1 -> must receive NGX_CMD_XQUIC_PRERELOAD */
    ngx_processes[3].pid = 1003;
    ngx_processes[3].channel[0] = 33;
    ngx_processes[3].exiting = 0;

    /* slot 4: exited child not yet reaped -> skipped to avoid EPIPE */
    ngx_processes[4].pid = 1004;
    ngx_processes[4].channel[0] = 34;
    ngx_processes[4].exited = 1;

    ngx_xquic_prereload_worker_processes(&g_cycle);

    CHECK(g_write_channel_calls == 2);
    CHECK(g_written_fds[0] == 30);
    CHECK(g_written_channels[0].command == NGX_CMD_XQUIC_PRERELOAD);
    CHECK(g_written_fds[1] == 33);
    CHECK(g_written_channels[1].command == NGX_CMD_XQUIC_PRERELOAD);
    CHECK(ngx_processes[0].exiting == 0);
    CHECK(ngx_processes[3].exiting == 0);
}

/* ---- Test 2: worker/helper/proc channel & SIGHUP compatibility ---- */
static void
test_channel_and_signal_compatibility(void)
{
    ngx_connection_t chan_conn;
    ngx_event_t      chan_ev;

    reset_state();
    memset(&chan_conn, 0, sizeof(chan_conn));
    memset(&chan_ev, 0, sizeof(chan_ev));
    chan_conn.fd = 99;
    chan_ev.data = &chan_conn;
    chan_ev.log = &g_log;

    /* Worker receiving NGX_CMD_XQUIC_PRERELOAD arms reload queue without quitting. */
    ngx_process = NGX_PROCESS_WORKER;
    g_channel_queue[0].command = NGX_CMD_XQUIC_PRERELOAD;
    g_channel_tail = 1;
    ngx_channel_handler(&chan_ev);

    CHECK(ngx_xquic_read_reload_queue_flag == 1);
    CHECK(ngx_quit == 0);

    /* Cache manager (NGX_PROCESS_HELPER) ignores NGX_CMD_XQUIC_PRERELOAD. */
    reset_state();
    ngx_process = NGX_PROCESS_HELPER;
    g_channel_queue[0].command = NGX_CMD_XQUIC_PRERELOAD;
    g_channel_tail = 1;
    ngx_channel_handler(&chan_ev);

    CHECK(ngx_xquic_read_reload_queue_flag == 0);
    CHECK(ngx_quit == 0);

    /* Plain NGX_CMD_QUIT sets ngx_quit=1 and does NOT arm reload queue. */
    reset_state();
    ngx_process = NGX_PROCESS_WORKER;
    g_channel_queue[0].command = NGX_CMD_QUIT;
    g_channel_tail = 1;
    ngx_channel_handler(&chan_ev);

    CHECK(ngx_quit == 1);
    CHECK(ngx_xquic_read_reload_queue_flag == 0);

    /* NGX_PROCS channel handler ignores PRERELOAD and exits cleanly on QUIT. */
    reset_state();
    ngx_process = NGX_PROCESS_PROC;
    g_channel_queue[0].command = NGX_CMD_XQUIC_PRERELOAD;
    g_channel_queue[1].command = NGX_CMD_QUIT;
    g_channel_tail = 2;
    ngx_procs_channel_handler(&chan_ev);

    CHECK(ngx_quit == 1);
    CHECK(ngx_xquic_read_reload_queue_flag == 0);

    /* Worker / helper / proc MUST preserve native SIGHUP ignore semantics. */
    reset_state();
    ngx_process = NGX_PROCESS_WORKER;
    ngx_signal_handler(NGX_RECONFIGURE_SIGNAL, NULL, NULL);
    CHECK(ngx_quit == 0);
    CHECK(ngx_reconfigure == 0);
    CHECK(ngx_xquic_read_reload_queue_flag == 0);

    reset_state();
    ngx_process = NGX_PROCESS_PROC;
    ngx_signal_handler(NGX_RECONFIGURE_SIGNAL, NULL, NULL);
    CHECK(ngx_quit == 0);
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

    ls[0].fd = 70; ls[0].xquic = 1; ls[0].reuseport = 0; ls[0].worker = 0;
    ls[1].fd = 71; ls[1].xquic = 1; ls[1].reuseport = 1; ls[1].worker = 0;
    ls[2].fd = 72; ls[2].xquic = 1; ls[2].reuseport = 1; ls[2].worker = 1;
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

    /* Exit deletes reload_conn read event, keeps master fd, closes xquic_ls. */
    g_cycle.listening.nelts = 0;
    ngx_xquic_intercom_exit();

    CHECK(g_intercom_ctx == NULL);
    CHECK(pool.destroyed == 1);
    CHECK(reload_rev.active == 0);
    CHECK(g_del_event_calls == 1);
    CHECK(g_last_del_event_flags == 0);
    CHECK(g_close_conn_calls == 2);
    CHECK(fd_was_closed(60) == 1);
    CHECK(fd_was_closed(61) == 0);
    CHECK(fd_was_closed(70) == 1);
    CHECK(fd_was_closed(72) == 1);
    CHECK(ls[0].fd == -1 && ls[0].connection == NULL);
    CHECK(ls[2].fd == -1 && ls[2].connection == NULL);
    CHECK(g_free_conn_calls == 2);
}

/* ---- Test 5: ngx_close_listening_sockets (epoll + non-epoll) ---- */
static void
test_close_listening_sockets_preserves_xquic_fds(void)
{
    ngx_listening_t  ls[4];
    ngx_connection_t conn[4];
    ngx_event_t      rev[4];

    reset_state();
    ngx_process = NGX_PROCESS_WORKER;
    ngx_worker = 1;
    ngx_event_flags = NGX_USE_EPOLL_EVENT;

    memset(ls, 0, sizeof(ls));
    memset(conn, 0, sizeof(conn));
    memset(rev, 0, sizeof(rev));

    ls[0].fd = 50; ls[0].xquic = 1; ls[0].reuseport = 0; ls[0].worker = 0;
    ls[1].fd = 51; ls[1].xquic = 1; ls[1].reuseport = 1; ls[1].worker = 1;
    ls[2].fd = 52; ls[2].xquic = 1; ls[2].reuseport = 1; ls[2].worker = 0;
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

    /*
     * Non-epoll (kqueue/devpoll/eventport) must also pass flags == 0 (never
     * NGX_CLOSE_EVENT) when keeping ls[0].fd open, otherwise kqueue skips
     * EV_DELETE and the shutting-down worker keeps accepting packets on ls->fd.
     */
    reset_state();
    ngx_process = NGX_PROCESS_WORKER;
    ngx_worker = 0;
    ngx_event_flags = 0;
    g_last_del_event_flags = 999;
    memset(ls, 0, sizeof(ls));
    memset(conn, 0, sizeof(conn));
    memset(rev, 0, sizeof(rev));
    ls[0].fd = 55; ls[0].xquic = 1; ls[0].reuseport = 0;
    conn[0].fd = 55; conn[0].read = &rev[0]; rev[0].active = 1;
    ls[0].connection = &conn[0];
    g_cycle.listening.elts = ls;
    g_cycle.listening.nelts = 1;

    ngx_close_listening_sockets(&g_cycle);
    CHECK(ls[0].fd == 55);
    CHECK(rev[0].active == 0);
    CHECK(g_last_del_event_flags == 0);

    /* Fallback ngx_http_xquic_close_reuseport_fd closes retained non-reuseport fd. */
    g_cycle.listening.nelts = 1;
    ngx_http_xquic_close_reuseport_fd(&g_cycle);
    CHECK(ls[0].fd == -1 && ls[0].connection == NULL);
    CHECK(fd_was_closed(55) == 1);

    /* Master closes even xquic listening fds. */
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

/* ---- Test 6: shutdown timeout, idle tracking, and stream-drain close ---- */
static void
test_idle_drain_and_shutdown_timeout(void)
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

    /* Handshake finished with 0 active streams marks c->idle = 1. */
    ngx_exiting = 0;
    qc.processing = 0;
    qc.active_streams = 0;
    ngx_http_v3_conn_handshake_finished(NULL, &qc);
    CHECK(c.idle == 1);
    CHECK(g_post_event_calls == 0);

    /* While a stream is active, check_idle_and_exit must NOT set idle or post close. */
    ngx_exiting = 1;
    c.idle = 0;
    qc.processing = 0;
    qc.active_streams = 1;
    ngx_http_v3_check_idle_and_exit(&qc);
    CHECK(c.idle == 0);
    CHECK(c.close == 0);
    CHECK(g_post_event_calls == 0);

    /* Once stream is ACKed (active_streams == 0) on exiting worker, mark idle & post close. */
    qc.active_streams = 0;
    ngx_http_v3_check_idle_and_exit(&qc);
    CHECK(c.idle == 1);
    CHECK(c.close == 1);
    CHECK(g_post_event_calls == 1);
    CHECK(g_last_posted_event == &rev);

    /* Posted read handler closes the idle connection and resets itself to empty. */
    rev.handler(&rev);
    CHECK(g_h3_conn_close_calls == 1);
    CHECK(g_engine_main_logic_calls == 1);
    CHECK(rev.handler == ngx_http_empty_handler);

    /* Re-invocation must be a no-op. */
    rev.handler(&rev);
    CHECK(g_h3_conn_close_calls == 1);
    CHECK(g_empty_handler_calls == 1);

    /* Shutdown timeout (c->close=1, c->error=1) closes even when c->idle=0. */
    reset_state();
    memset(&c, 0, sizeof(c));
    memset(&rev, 0, sizeof(rev));
    c.fd = 91; c.listening = &ls; c.data = &qc; c.read = &rev;
    rev.data = &c; rev.handler = ngx_http_xquic_read_handler;
    c.idle = 0; c.close = 1; c.error = 1;
    rev.handler(&rev);
    CHECK(g_h3_conn_close_calls == 1);
    CHECK(g_engine_main_logic_calls == 1);

    /* If xqc_h3_conn_close returns error, xqc_engine_main_logic must NOT be called. */
    reset_state();
    g_h3_conn_close_rc = NGX_ERROR;
    memset(&c, 0, sizeof(c));
    memset(&rev, 0, sizeof(rev));
    c.fd = 92; c.listening = &ls; c.data = &qc; c.read = &rev;
    rev.data = &c; rev.handler = ngx_http_xquic_read_handler;
    c.close = 1; c.error = 1;
    rev.handler(&rev);
    CHECK(g_h3_conn_close_calls == 1);
    CHECK(g_engine_main_logic_calls == 0);
}

/* ---- Test 7: packet dispatch & cross-generation reload PID guard ---- */
static void
test_packet_dispatch_and_cross_gen_pid_guard(void)
{
    ngx_xquic_intercom_ctx_t ctx;
    ngx_xquic_recv_packet_t  pkt;
    ngx_listening_t          ls;
    ngx_listening_t         *xquic_ls_buf[2];
    ngx_connection_t         ls_conn;
    uint32_t                 worker_num = 99;

    reset_state();
    ngx_worker = 0;
    ngx_pid = 2002; /* new worker PID */
    ngx_xquic_reload_flag = 1;

    memset(&ctx, 0, sizeof(ctx));
    memset(&pkt, 0, sizeof(pkt));
    memset(&ls, 0, sizeof(ls));
    memset(&ls_conn, 0, sizeof(ls_conn));

    ctx.log = &g_log;
    ctx.reload_expire_time = (ngx_uint_t) (g_now_sec + 100);
    ls.fd = 40;
    ls.connection = &ls_conn;
    ls_conn.log = &g_log;
    xquic_ls_buf[0] = &ls;
    ctx.xquic_ls.elts = xquic_ls_buf;
    ctx.xquic_ls.nelts = 1;
    g_intercom_ctx = &ctx;

    /* Short header packet for same worker_id=0, old PID=1001 -> DISPATCH_RELOAD_INTERCOM. */
    pkt.buf[0] = 0x40;
    g_cid_worker_id = 0;
    g_cid_pid = 1001;
    CHECK(ngx_xquic_intercom_packet_dispatch(&pkt, &worker_num)
          == NGX_XQUIC_PACKET_DISPATCH_RELOAD_INTERCOM);
    CHECK(worker_num == 0);
    CHECK(ngx_xquic_reload_flag == 1);

    /* Short header packet for another worker_id=1 -> DISPATCH_INTERCOM. */
    g_cid_worker_id = 1;
    CHECK(ngx_xquic_intercom_packet_dispatch(&pkt, &worker_num)
          == NGX_XQUIC_PACKET_DISPATCH_INTERCOM);
    CHECK(worker_num == 1);

    /* Initial long header packet -> never dispatched. */
    pkt.buf[0] = NGX_XQUIC_PKT_LONG | (NGX_XQUIC_PKT_TYPE_INITIAL << 4);
    CHECK(ngx_xquic_intercom_packet_dispatch(&pkt, &worker_num)
          == NGX_XQUIC_PACKET_NO_DISPATCH);

    /* After reload_expire_time elapses, ngx_xquic_reload_flag resets to 0. */
    pkt.buf[0] = 0x40;
    g_cid_worker_id = 0;
    g_cid_pid = 1001;
    g_now_sec += 400;
    CHECK(ngx_xquic_intercom_packet_dispatch(&pkt, &worker_num)
          == NGX_XQUIC_PACKET_NO_DISPATCH);
    CHECK(ngx_xquic_reload_flag == 0);

    /* Cross-generation reload recv guard: packet for Gen-0 (pid=1001) read by
     * Gen-1 (ngx_pid=1500) must be dropped without calling xqc_engine_packet_process. */
    ngx_pid = 1500;
    g_cid_pid = 1001;
    ngx_xquic_recv_from_reload_intercom(&pkt);
    CHECK(g_packet_process_calls == 0);

    /* Matching PID (ngx_pid=1001 == g_cid_pid=1001) must be delivered to engine. */
    ngx_pid = 1001;
    g_cid_pid = 1001;
    ngx_xquic_recv_from_reload_intercom(&pkt);
    CHECK(g_packet_process_calls == 1);
    CHECK(g_last_packet_process_conn == &ls_conn);
}

/* ---- Test 8: sun_path bounds check prevents stack/heap overflow ---- */
static void
test_intercom_sun_path_bounds(void)
{
    struct {
        struct sockaddr_un  addr;
        u_char              guard[32];
    } box;
    socklen_t  addrlen = 0;
    u_char     path[256];
    size_t     max_len = sizeof(box.addr.sun_path) - 1;
    size_t     i;

    reset_state();

    /* Empty path must be rejected. */
    memset(&box, 0x5a, sizeof(box));
    CHECK(ngx_xquic_intercom_set_sun_path(&box.addr, &addrlen, (const u_char *) "", &g_log)
          == NGX_ERROR);

    /* Exact maximum path (sizeof(sun_path) - 1) must succeed and preserve NUL + guard. */
    memset(path, 'a', max_len);
    path[max_len] = '\0';
    memset(&box, 0x5a, sizeof(box));
    CHECK(ngx_xquic_intercom_set_sun_path(&box.addr, &addrlen, path, &g_log)
          == NGX_OK);
    CHECK(box.addr.sun_family == AF_UNIX);
    CHECK(box.addr.sun_path[max_len] == '\0');
    CHECK(addrlen == (socklen_t) (offsetof(struct sockaddr_un, sun_path) + max_len + 1));
    for (i = 0; i < sizeof(box.guard); i++) {
        CHECK(box.guard[i] == 0x5a);
    }

    /* Path of length == sizeof(sun_path) (no room for NUL) must be rejected without touching guard. */
    memset(path, 'b', max_len + 1);
    path[max_len + 1] = '\0';
    memset(&box, 0x5a, sizeof(box));
    CHECK(ngx_xquic_intercom_set_sun_path(&box.addr, &addrlen, path, &g_log)
          == NGX_ERROR);
    for (i = 0; i < sizeof(box.guard); i++) {
        CHECK(box.guard[i] == 0x5a);
    }
}

/* ---- Test 9: new stream must not inherit transient close/idle on exiting worker ---- */
static void
test_v3_create_stream_resets_transient_close_and_idle(void)
{
    ngx_http_xquic_connection_t  h3c;
    ngx_connection_t             conn;
    ngx_event_t                  rev;
    ngx_pool_t                   pool;
    ngx_xquic_list_node_t       *buckets[8];
    ngx_http_v3_stream_t        *stream;
    ngx_connection_t            *fc;

    reset_state();
    memset(&h3c, 0, sizeof(h3c));
    memset(&conn, 0, sizeof(conn));
    memset(&rev, 0, sizeof(rev));
    memset(&pool, 0, sizeof(pool));
    memset(buckets, 0, sizeof(buckets));

    conn.fd = 77;
    conn.log = &g_log;
    conn.read = &rev;
    rev.data = &conn;
    rev.handler = ngx_http_xquic_read_handler;

    h3c.pool = &pool;
    h3c.connection = &conn;
    h3c.streams_index = buckets;

    /* Simulate exiting worker: handshake finished or prior stream ACKed sets idle=1,
     * close=1 and posts conn.read, then HEADERS arrives in the same batch. */
    ngx_exiting = 1;
    ngx_http_v3_check_idle_and_exit(&h3c);
    CHECK(conn.idle == 1);
    CHECK(conn.close == 1);
    CHECK(rev.posted == 1);

    stream = ngx_http_v3_create_stream(&h3c, 4);
    CHECK(stream != NULL);
    fc = stream->request->connection;
    CHECK(fc->idle == 0);
    CHECK(fc->close == 0);
    CHECK(conn.idle == 0);
    CHECK(conn.close == 0);
    CHECK(rev.posted == 0);
    CHECK(g_delete_posted_event_calls == 1);
    CHECK(g_last_deleted_posted_event == &rev);
    CHECK(h3c.processing == 1);
    CHECK(h3c.active_streams == 1);

    /* Under forced worker_shutdown_timeout (conn.error == 1), conn.close must stay 1. */
    reset_state();
    memset(&h3c, 0, sizeof(h3c));
    memset(&conn, 0, sizeof(conn));
    memset(&rev, 0, sizeof(rev));
    memset(buckets, 0, sizeof(buckets));
    conn.fd = 78;
    conn.log = &g_log;
    conn.read = &rev;
    conn.idle = 1;
    conn.close = 1;
    conn.error = 1;
    rev.posted = 1;
    h3c.pool = &pool;
    h3c.connection = &conn;
    h3c.streams_index = buckets;

    stream = ngx_http_v3_create_stream(&h3c, 8);
    CHECK(stream != NULL);
    fc = stream->request->connection;
    CHECK(fc->idle == 0);
    CHECK(fc->close == 0);
    CHECK(conn.idle == 0);
    CHECK(conn.close == 1);
    CHECK(rev.posted == 1);
    CHECK(g_delete_posted_event_calls == 0);
}

/* ---- Test 10: config-stage validation of intercom paths & reload change ---- */
static void
test_check_intercom_paths_config_stage(void)
{
    ngx_conf_t                 cf;
    ngx_cycle_t                old_cycle;
    ngx_http_xquic_main_conf_t qmcf;
    ngx_http_xquic_main_conf_t old_qmcf;
    u_char                     long_path[256];
    void                     **fake_conf_ctx[1] = { NULL };
    size_t                     max_prefix;

    reset_state();
    memset(&cf, 0, sizeof(cf));
    memset(&old_cycle, 0, sizeof(old_cycle));
    memset(&qmcf, 0, sizeof(qmcf));
    memset(&old_qmcf, 0, sizeof(old_qmcf));

    cf.cycle = &g_cycle;
    cf.log = &g_log;

    max_prefix = sizeof(((struct sockaddr_un *) 0)->sun_path)
                 - NGX_INT32_LEN - 2;

    /* Valid startup configuration (old_cycle == NULL) succeeds. */
    ngx_str_set(&qmcf.intercom_socket_path, "/tmp/xq/xi");
    ngx_str_set(&qmcf.intercom_reload_socket_path, "/tmp/xq/xr");
    CHECK(ngx_http_xquic_check_intercom_paths(&cf, &qmcf) == NGX_CONF_OK);

    /* Empty intercom_socket_path is rejected. */
    qmcf.intercom_socket_path.len = 0;
    CHECK(ngx_http_xquic_check_intercom_paths(&cf, &qmcf) == NGX_CONF_ERROR);

    /* Overlong intercom_socket_path (max_prefix + 1) is rejected. */
    memset(long_path, 'x', max_prefix + 1);
    long_path[max_prefix + 1] = '\0';
    qmcf.intercom_socket_path.data = long_path;
    qmcf.intercom_socket_path.len = max_prefix + 1;
    CHECK(ngx_http_xquic_check_intercom_paths(&cf, &qmcf) == NGX_CONF_ERROR);

    /* Overlong intercom_reload_socket_path (max_prefix + 1) is rejected. */
    ngx_str_set(&qmcf.intercom_socket_path, "/tmp/xq/xi");
    qmcf.intercom_reload_socket_path.data = long_path;
    qmcf.intercom_reload_socket_path.len = max_prefix + 1;
    CHECK(ngx_http_xquic_check_intercom_paths(&cf, &qmcf) == NGX_CONF_ERROR);

    /* Initial startup with init_cycle (old_cycle.conf_ctx == NULL) succeeds. */
    ngx_str_set(&qmcf.intercom_reload_socket_path, "/tmp/xq/xr");
    g_cycle.old_cycle = &old_cycle;
    old_cycle.conf_ctx = NULL;
    g_old_qmcf = &old_qmcf;
    ngx_str_set(&old_qmcf.intercom_reload_socket_path, "/tmp/old/xr");
    CHECK(ngx_http_xquic_check_intercom_paths(&cf, &qmcf) == NGX_CONF_OK);

    /* Live reload with unchanged reload path succeeds. */
    old_cycle.conf_ctx = (void ****) fake_conf_ctx;
    ngx_str_set(&old_qmcf.intercom_reload_socket_path, "/tmp/xq/xr");
    CHECK(ngx_http_xquic_check_intercom_paths(&cf, &qmcf) == NGX_CONF_OK);

    /* Live reload changing xquic_intercom_reload_socket_path fails cleanly in
     * config parsing (NGX_CONF_ERROR) instead of exit(1) inside init_module. */
    ngx_str_set(&old_qmcf.intercom_reload_socket_path, "/tmp/old/xr");
    CHECK(ngx_http_xquic_check_intercom_paths(&cf, &qmcf) == NGX_CONF_ERROR);

    /* Live reload when old_cycle had no http {} block (old_qmcf == NULL) succeeds. */
    g_old_qmcf = NULL;
    CHECK(ngx_http_xquic_check_intercom_paths(&cf, &qmcf) == NGX_CONF_OK);
}

int
main(void)
{
    test_prereload_channel_broadcast();
    test_channel_and_signal_compatibility();
    test_config_check_skips_master_init();
    test_intercom_xquic_ls_and_exit();
    test_close_listening_sockets_preserves_xquic_fds();
    test_idle_drain_and_shutdown_timeout();
    test_packet_dispatch_and_cross_gen_pid_guard();
    test_intercom_sun_path_bounds();
    test_v3_create_stream_resets_transient_close_and_idle();
    test_check_intercom_paths_config_stage();

    if (g_failures != 0) {
        fprintf(stderr, "%d test assertion(s) failed\n", g_failures);
        return 1;
    }

    printf("all xquic reload unit tests passed\n");
    return 0;
}
