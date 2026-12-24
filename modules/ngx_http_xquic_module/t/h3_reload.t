#!/usr/bin/perl

# Copyright (C) 2026 Alibaba Group Holding Limited

# Integration tests for HTTP/3 (xquic) graceful reload over kernel UDP
# and `tengine -t` reload-socket preservation.
#
# Regression for GitHub issue #2158:
#   1. New workers spawned during reload forward packets belonging to old
#      workers via /dev/shm/tengine_reload/xquic_reload#N.
#   2. Old workers receiving NGX_CMD_RECONF register the reload intercom read
#      event and keep their xquic UDP listening fd open while draining active
#      HTTP/3 connections (both with and without reuseport).
#   3. `tengine -t` must not unlink/rebind reload sockets of a running instance.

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

my $t = Test::Nginx->new()->has(qw/http rewrite xquic/)
    ->has_daemon('openssl')
    ->todo_alerts()
    ->plan(7)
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

    xquic_ssl_certificate        %%TESTDIR%%/localhost.crt;
    xquic_ssl_certificate_key    %%TESTDIR%%/localhost.key;

    server {
        listen 127.0.0.1:%%PORT_8991_UDP%% xquic reuseport;
        listen 127.0.0.1:%%PORT_8080%%;
        server_name localhost;

        ssl_certificate        %%TESTDIR%%/localhost.crt;
        ssl_certificate_key    %%TESTDIR%%/localhost.key;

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

# 2-3) `tengine -t` must succeed and preserve the running reload socket inode.
my $reload_sock0 = '/dev/shm/tengine_reload/xquic_reload#0';
my $ino_before = -e $reload_sock0 ? (stat($reload_sock0))[1] : undef;

my $test_cmd = sh_quote($nginx_bin) . ' -t -p ' . sh_quote("$d/") . ' -c nginx.conf 2>&1';
my $test_out = `$test_cmd`;
my $test_rc = $? >> 8;
is($test_rc, 0, 'tengine -t succeeds while instance is running')
    or diag("tengine -t output:\n$test_out");

my $ino_after = -e $reload_sock0 ? (stat($reload_sock0))[1] : undef;
SKIP: {
    skip "$reload_sock0 not present on this platform", 1
        unless defined $ino_before;
    is($ino_after, $ino_before,
       'tengine -t preserves reload socket inode of running instance');
}

###############################################################################

# 4-6) End-to-end persistent HTTP/3 connection across `tengine -t` + reload.

SKIP: {
    skip 'test_client not available', 3 unless $has_test_client;

    my $udp_port = port(8991);
    my $cli_log = "$d/h3_reload_client.log";

    my $cli_pid = fork();
    die "Unable to fork test_client: $!\n" unless defined $cli_pid;
    if ($cli_pid == 0) {
        open(STDOUT, '>', $cli_log) or exit 126;
        open(STDERR, '>&', \*STDOUT) or exit 126;
        exec($test_client,
             '-a', '127.0.0.1',
             '-p', $udp_port,
             '-D', '1',
             '-b', '1',
             '-B', '1',
             '-t', '25',
             '-P', '8',
             '-S', '1',
             '-V', '1',
             '-l', 'e',
             '-u', 'https://localhost/',
             '-h', 'localhost')
            or exit 127;
    }

    my $established = 0;
    for (1 .. 30) {
        if (-f $cli_log) {
            my $partial = slurp_file($cli_log);
            if ($partial =~ /x-worker-pid\s*=\s*\d+/i) {
                $established = 1;
                last;
            }
        }
        select(undef, undef, undef, 0.2);
    }
    diag("client established before reload: $established");

    my $pre_reload_t = `$test_cmd`;
    my $pre_reload_rc = $? >> 8;
    diag("pre-reload tengine -t rc=$pre_reload_rc") if $pre_reload_rc != 0;

    $t->reload();

    my $waited = 0;
    my $reaped = 0;
    while ($waited < 150) {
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
    my @pids = ($out =~ /x-worker-pid\s*=\s*(\d+)/ig);
    my %seen = map { $_ => 1 } @pids;
    diag("in-flight H3 responses across reload: " . scalar(@pids)
         . ", unique worker pids: " . join(', ', sort keys %seen));

    cmp_ok(scalar(@pids), '>=', 7,
           'in-flight HTTP/3 connection completes requests across reload')
        or diag("test_client output:\n$out");

    my @unique = keys %seen;
    ok(scalar(@unique) == 1 && (!%old_pids || $old_pids{$unique[0]}),
       'in-flight HTTP/3 connection stayed pinned to the original old worker')
        or diag("unique pids: @unique; old pids: " . join(', ', keys %old_pids));

    my $fresh_cmd = sh_quote($test_client)
        . " -a 127.0.0.1 -p $udp_port -u https://localhost/ -h localhost"
        . " -l e -V 1 -t 5 2>&1";
    my $fresh_out = `$fresh_cmd`;
    like($fresh_out, qr/:status = 200/,
         'fresh HTTP/3 request after reload returns 200')
        or diag("fresh test_client output:\n$fresh_out");
}

# 7) Verify new worker process serves requests after reload.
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
    my @out = `ps -o pid=,ppid= -ax 2>/dev/null`;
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
