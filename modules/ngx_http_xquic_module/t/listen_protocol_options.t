#!/usr/bin/perl

# Copyright (C) 2026 Alibaba Group Holding Limited

# Tests for protocol options on shared HTTP and XQUIC listeners.

###############################################################################

use warnings;
use strict;

use Test::More;

BEGIN { use FindBin; chdir($FindBin::Bin); }

use lib '../../../tests/nginx-tests/nginx-tests/lib';
use Test::Nginx;

###############################################################################

my $t = Test::Nginx->new()->has(qw/http http_ssl http_v2 ngx_http_xquic_module/)
	->has_daemon('openssl')->plan(3);

my $d = $t->testdir();
my ($ok, $out) = run_capture('openssl', 'req', '-x509', '-newkey', 'rsa:2048',
	'-nodes', '-days', '1', '-subj', '/CN=localhost/',
	'-keyout', "$d/localhost.key", '-out', "$d/localhost.crt");
BAIL_OUT("Can't create certificate: $out") unless $ok;

$t->write_file_expand('nginx.conf', <<'EOF');

%%TEST_GLOBALS%%

events {}

http {
    %%TEST_GLOBALS_HTTP%%

    ssl_certificate      %%TESTDIR%%/localhost.crt;
    ssl_certificate_key  %%TESTDIR%%/localhost.key;

    xquic_ssl_certificate      %%TESTDIR%%/localhost.crt;
    xquic_ssl_certificate_key  %%TESTDIR%%/localhost.key;

    http2 on;

    server {
        listen       127.0.0.1:%%PORT_8980%% ssl reuseport default_server;
        listen       127.0.0.1:%%PORT_8980%% xquic reuseport default_server;
        server_name  _;
    }

    server {
        listen       127.0.0.1:%%PORT_8980%% ssl;
        listen       127.0.0.1:%%PORT_8980%% xquic;
        server_name  a.example.test;
    }

    server {
        listen       127.0.0.1:%%PORT_8980%% ssl;
        listen       127.0.0.1:%%PORT_8980%% xquic;
        server_name  b.example.test;
    }

    server {
        listen       127.0.0.1:%%PORT_8981%% ssl;
        server_name  c.example.test;
    }

    server {
        listen       127.0.0.1:%%PORT_8981%% proxy_protocol;
        server_name  d.example.test;
    }
}

EOF

($ok, $out) = run_capture($Test::Nginx::NGINX, '-t', '-p', "$d/",
	'-c', 'nginx.conf', '-e', 'error.log');
ok($ok, 'configuration check succeeds') or diag($out);

my $xquic = port(8980);
my $tcp = port(8981);
my $warning = qr/protocol options redefined for 127\.0\.0\.1:/;

unlike($out, qr/$warning$xquic\b/, 'matching XQUIC listen options do not warn');
like($out, qr/$warning$tcp\b/, 'conflicting TCP listen options still warn');

###############################################################################

sub run_capture {
	my $pid = open(my $pipe, '-|');
	die "Can't fork: $!" unless defined $pid;

	if (!$pid) {
		open STDERR, '>&', \*STDOUT or die "Can't redirect stderr: $!";
		exec @_ or die "Can't run $_[0]: $!";
	}

	my $out = do { local $/; <$pipe> } // '';
	return (close($pipe), $out);
}

###############################################################################