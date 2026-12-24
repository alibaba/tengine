
/*
 * Copyright (C) Igor Sysoev
 * Copyright (C) Nginx, Inc.
 */


#ifndef _NGX_PROCESS_CYCLE_H_INCLUDED_
#define _NGX_PROCESS_CYCLE_H_INCLUDED_


#include <ngx_config.h>
#include <ngx_core.h>


#define NGX_CMD_OPEN_CHANNEL   1
#define NGX_CMD_CLOSE_CHANNEL  2
#define NGX_CMD_QUIT           3
#define NGX_CMD_TERMINATE      4
#define NGX_CMD_REOPEN         5
#if (T_PIPES)
#define NGX_CMD_PIPE_BROKEN    6
#endif
#if (T_NGX_HAVE_XUDP)
#define NGX_CMD_UNBIND_XDP     7
#endif
#if (T_NGX_XQUIC)
#define NGX_CMD_XQUIC_PRERELOAD  8
#endif


#define NGX_PROCESS_SINGLE     0
#define NGX_PROCESS_MASTER     1
#define NGX_PROCESS_SIGNALLER  2
#define NGX_PROCESS_WORKER     3
#define NGX_PROCESS_HELPER     4

#if (NGX_PROCS)
#define NGX_PROCESS_PROC       5
#endif

#if (T_PIPES)
#define NGX_PROCESS_PIPE       6
#endif


typedef struct {
    ngx_event_handler_pt       handler;
    char                      *name;
    ngx_msec_t                 delay;
} ngx_cache_manager_ctx_t;


void ngx_master_process_cycle(ngx_cycle_t *cycle);
void ngx_single_process_cycle(ngx_cycle_t *cycle);

#if (T_NGX_HAVE_XUDP)
void ngx_xudp_signal_worker_process(ngx_cycle_t *cycle);
#endif

extern ngx_uint_t      ngx_process;
extern ngx_uint_t      ngx_worker;
extern ngx_pid_t       ngx_pid;
extern ngx_pid_t       ngx_new_binary;
extern ngx_uint_t      ngx_inherited;
extern ngx_uint_t      ngx_daemonized;
extern ngx_uint_t      ngx_exiting;

extern sig_atomic_t    ngx_reap;
extern sig_atomic_t    ngx_sigio;
extern sig_atomic_t    ngx_sigalrm;
extern sig_atomic_t    ngx_quit;
extern sig_atomic_t    ngx_debug_quit;
extern sig_atomic_t    ngx_terminate;
extern sig_atomic_t    ngx_noaccept;
extern sig_atomic_t    ngx_reconfigure;
extern sig_atomic_t    ngx_reopen;
extern sig_atomic_t    ngx_change_binary;
#if (T_NGX_XQUIC)
extern ngx_uint_t      ngx_xquic_reload_flag;
extern sig_atomic_t    ngx_xquic_read_reload_queue_flag;
#endif


#endif /* _NGX_PROCESS_CYCLE_H_INCLUDED_ */
