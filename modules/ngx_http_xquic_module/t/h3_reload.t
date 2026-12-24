#!/usr/bin/perl

# Copyright (C) 2026 Alibaba Group Holding Limited

# Integration tests for HTTP/3 (xquic) graceful reload over kernel UDP
# and `tengine -t` reload-socket preservation.
#
# Regression for GitHub issue #2158:
#   1. Master sends NGX_CMD_XQUIC_PRERELOAD before spawning new workers so old
#      workers arm the reload intercom socket before packets are forwarded.
#   2. Old workers retain their xquic UDP listening fd while draining active
#      HTTP/3 downloads (and close cleanly once streams finish).
#   3. `tengine -t` must not unlink/rebind reload sockets of a running instance.
#   4. Per-instance intercom socket paths allow parallel/non-/dev/shm runs.

###############################################################################

use warnings;
use strict;

use Test::More;
use File::Spec;
use POSIX qw/ WNOHANG /;

BEGIN { use FindBin; chdir($FindBin::Bin); }

use lib '../../../tests/nginx-tests/nginx-tests/lib';
use Test::Nginx;

###############################################################################

select STDERR; $| = 1;
select STDOUT; $| = 1;

my $test_client = $ENV{TEST_XQUIC_CLIENT};
my $has_test_client = 0;

if ($test_client && -x $test_client) {
    $has_test_client = 1;
} else {
    foreach my $dir (split(/:/, $ENV{PATH} || '')) {
        if (-x "$dir/test_client") {
            $test_client = "$dir/test_client";
            $has_test_client = 1;
            last;
        }
    }
}

my $nginx_bin = defined $ENV{TEST_NGINX_BINARY}
    ? $ENV{TEST_NGINX_BINARY}
    : '../nginx/objs/nginx';

my $payload_size = 1200000;

my $t = Test::Nginx->new()->has(qw/http rewrite xquic/)
    ->has_daemon('openssl')
    ->todo_alerts()
    ->plan(9)
    ->write_file_expand('nginx.conf', <<'EOF');

%%TEST_GLOBALS%%

daemon off;
worker_processes 2;
worker_shutdown_timeout 30s;

events {
}

xquic_log   logs/xquic.log info;

http {
    %%TEST_GLOBALS_HTTP%%

    xquic_ssl_certificate              %%TESTDIR%%/localhost.crt;
    xquic_ssl_certificate_key          %%TESTDIR%%/localhost.key;
    xquic_intercom_socket_path         %%TESTDIR%%/xi;
    xquic_intercom_reload_socket_path  %%TESTDIR%%/xr;

    server {
        listen 127.0.0.1:%%PORT_8991_UDP%% xquic reuseport;
        listen 127.0.0.1:%%PORT_8080%%;
        server_name localhost;

        ssl_certificate        %%TESTDIR%%/localhost.crt;
        ssl_certificate_key    %%TESTDIR%%/localhost.key;

        location = /big {
            add_header X-Worker-Pid $pid always;
            limit_rate 200k;
        }

        location / {
            add_header X-Worker-Pid $pid always;
            return 200 "HTTP3 RELOAD OK\n";
        }
    }
}

EOF

$t->write_file('openssl.conf', <<EOF);
[ req ]
default_bits = 2048
encrypt_key = no
distinguished_name = req_distinguished_name
[ req_distinguished_name ]
EOF

my $d = $t->testdir();

# Create a 1.2 MB file (~6s download at limit_rate 200k) so reload occurs
# guaranteed mid-stream without relying on buffered test_client stdout.
$t->write_file('big', 'A' x $payload_size);

system('openssl req -x509 -new -nodes '
    . "-config '$d/openssl.conf' -subj '/CN=localhost/' "
    . "-out '$d/localhost.crt' -keyout '$d/localhost.key' "
    . ">>$d/openssl.out 2>&1") == 0
    or die "Can't create certificate: $!\n";

$t->run();

###############################################################################

# 1) Startup sanity check.
sleep 1;
my $error_log = $t->read_file('error.log');
unlike($error_log, qr/\[emerg\]/, 'no emerg in error log on startup');

my $master_pid = $t->read_file('nginx.pid');
$master_pid =~ s/\s+//g;
my %old_pids = map { $_ => 1 } get_child_pids($master_pid);
diag("master pid: $master_pid, initial worker pids: " . join(', ', sort keys %old_pids));

# 2-4) `tengine -t` must succeed and preserve the running reload socket inode.
my $reload_sock0 = "$d/xr#0";
my $ino_before = -e $reload_sock0 ? (stat($reload_sock0))[1] : undef;

my $test_cmd = sh_quote($nginx_bin) . ' -t -p ' . sh_quote("$d/") . ' -c nginx.conf 2>&1';
my $test_out = `$test_cmd`;
my $test_rc = $? >> 8;
is($test_rc, 0, 'tengine -t succeeds while instance is running')
    or diag("tengine -t output:\n$test_out");

ok(defined $ino_before, 'reload socket created at configured per-test path');
my $ino_after = -e $reload_sock0 ? (stat($reload_sock0))[1] : undef;
is($ino_after, $ino_before,
   'tengine -t preserves reload socket inode of running instance');

###############################################################################

# 5-8) End-to-end in-flight HTTP/3 download across `tengine -t` + reload.

SKIP: {
    skip 'test_client not available', 4 unless $has_test_client;

    my $udp_port = port(8991);
    my $cli_log = "$d/h3_reload_client.log";
    my $dl_file = "$d/big.downloaded";

    my $cli_pid = fork();
    die "Unable to fork test_client: $!\n" unless defined $cli_pid;
    if ($cli_pid == 0) {
        chdir($d) or exit 125;
        open(STDOUT, '>', $cli_log) or exit 126;
        open(STDERR, '>&', \*STDOUT) or exit 126;
        # Pass -G (GET; test_client defaults to POST with a 1 MB body, which
        # static file locations reject with 405), -1 (force 1-RTT instead of
        # reusing stale session/token files), and -w so test_client flushes
        # received body chunks immediately to big.downloaded.
        exec($test_client,
             '-a', '127.0.0.1',
             '-p', $udp_port,
             '-G',
             '-1',
             '-w', 'big.downloaded',
             '-t', '10',
             '-V', '1',
             '-l', 'e',
             '-u', 'https://localhost/big',
             '-h', 'localhost')
            or exit 127;
    }

    # Wait until test_client has flushed the first body chunk of /big (test_client
    # calls fflush() after every fwrite() under -w), proving the GET stream is
    # actively mid-download on an old worker before triggering reload.
    my $established = 0;
    my $bytes_before_reload = 0;
    for (1 .. 50) {
        if (-f $dl_file && (-s $dl_file || 0) > 0) {
            $bytes_before_reload = -s $dl_file;
            $established = 1;
            last;
        }
        select(undef, undef, undef, 0.1);
    }
    ok($established && $bytes_before_reload < $payload_size,
       'in-flight HTTP/3 connection established on old worker before reload')
        or diag("established=$established, bytes_before_reload=$bytes_before_reload");

    # Confirm download is still running when we test config and reload.
    my $still_running = (waitpid($cli_pid, WNOHANG) == 0);
    diag("download still in flight at reload: $still_running, bytes_before_reload=$bytes_before_reload");

    my $pre_reload_t = `$test_cmd`;
    my $pre_reload_rc = $? >> 8;
    diag("pre-reload tengine -t rc=$pre_reload_rc") if $pre_reload_rc != 0;

    $t->reload();

    # Wait up to 25s for test_client to finish downloading all 1.2 MB.
    my $waited = 0;
    my $reaped = 0;
    while ($waited < 125) {
        my $r = waitpid($cli_pid, WNOHANG);
        if ($r > 0) {
            $reaped = 1;
            last;
        }
        select(undef, undef, undef, 0.2);
        $waited++;
    }
    if (!$reaped) {
        kill('KILL', $cli_pid);
        waitpid($cli_pid, 0);
    }

    my $out = -f $cli_log ? slurp_file($cli_log) : '';
    my ($recv_size) = ($out =~ /recv_body_size:(\d+)/);
    my ($srv_pid)   = ($out =~ /x-worker-pid\s*=\s*(\d+)/i);
    my $dl_size     = -f $dl_file ? (-s $dl_file) : 0;
    diag("in-flight /big recv_body_size=" . (defined $recv_size ? $recv_size : 'undef')
         . ", dl_size=$dl_size"
         . ", worker_pid=" . (defined $srv_pid ? $srv_pid : 'undef'));

    ok($still_running
       && $out =~ /:status = 200/
       && defined $recv_size && $recv_size == $payload_size
       && $dl_size == $payload_size
       && slurp_file($dl_file) eq ('A' x $payload_size),
       "in-flight HTTP/3 download completed all $payload_size bytes across reload")
        or diag("test_client output:\n$out");

    ok(defined $srv_pid && (!%old_pids || $old_pids{$srv_pid}),
       'in-flight HTTP/3 download was served by the original old worker')
        or diag("worker_pid=" . (defined $srv_pid ? $srv_pid : 'undef')
                . "; old pids: " . join(', ', keys %old_pids));

    # Fresh HTTP/3 request after reload must succeed on a new worker.
    my $fresh_cmd = 'cd ' . sh_quote($d) . ' && ' . sh_quote($test_client)
        . " -a 127.0.0.1 -p $udp_port -G -1 -u https://localhost/ -h localhost"
        . " -l e -V 1 -t 5 2>&1";
    my $fresh_out = `$fresh_cmd`;
    my ($fresh_pid) = ($fresh_out =~ /x-worker-pid\s*=\s*(\d+)/i);
    ok($fresh_out =~ /:status = 200/ && defined $fresh_pid && !$old_pids{$fresh_pid},
       'fresh HTTP/3 request after reload returns 200 on a new worker')
        or diag("fresh test_client output:\n$fresh_out");
}

# 9) Verify new worker process serves TCP requests after reload.
if (!$has_test_client) {
    $t->reload();
}

my $saw_new_worker = 0;
for (1 .. 20) {
    my $resp = http_get('/pid');
    if (defined $resp && $resp =~ /X-Worker-Pid:\s*(\d+)/i) {
        if (!%old_pids || !$old_pids{$1}) {
            $saw_new_worker = 1;
            last;
        }
    }
    select(undef, undef, undef, 0.2);
}
ok($saw_new_worker, 'new worker process serves requests after reload');

$t->stop();

###############################################################################

sub get_child_pids {
    my ($ppid) = @_;
    return () unless defined $ppid && $ppid =~ /^\d+$/;
    my @out = `ps -e -o pid=,ppid= 2>/dev/null`;
    my @children;
    foreach my $line (@out) {
        if ($line =~ /^\s*(\d+)\s+(\d+)\s*$/ && $2 == $ppid) {
            push @children, $1;
        }
    }
    return @children;
}

sub slurp_file {
    my ($path) = @_;
    open(my $fh, '<', $path) or return '';
    local $/;
    my $data = <$fh>;
    close($fh);
    return defined $data ? $data : '';
}

sub sh_quote {
    my ($s) = @_;
    $s =~ s/'/'\\''/g;
    return "'$s'";
}
