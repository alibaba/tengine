#!/usr/bin/perl

# Tests for req_status_show_json.

use warnings;
use strict;

use Test::More;
use JSON::PP qw/decode_json/;

BEGIN { use FindBin; chdir($FindBin::Bin); }

use lib 'lib';
use Test::Nginx;

my $t = Test::Nginx->new()->has('reqstat')->plan(6);

$t->write_file_expand('nginx.conf', <<'EOF');

%%TEST_GLOBALS%%

events {
}

http {
    %%TEST_GLOBALS_HTTP%%

    req_status_zone requests "$http_x_key" 1M;
    req_status_zone_key_length requests 640;
    req_status_zone_add_indicator requests $arg_value;

    server {
        listen 127.0.0.1:8080;

        location /item {
            req_status requests;
        }

        location /csv {
            req_status_show requests;
            req_status_show_field req_total $arg_value;
        }

        location /json {
            req_status_show requests;
            req_status_show_field req_total $arg_value;
            req_status_show_json on;
        }

        location /all {
            req_status_show requests;
            req_status_show_json on;
        }
    }
}

EOF

$t->write_file('item', 'ok');
$t->run();

my $r = http_get('/json');
like($r, qr/^Content-Type: application\/json\r?$/mi, 'JSON content type');
is_deeply(rows($r), [], 'empty zone');

http("GET /item?value=7 HTTP/1.0\r\nX-Key: a,b\r\n\r\n");
like(http_get('/csv'), qr/\r\n\r\na,b,1,7\n\z/, 'default stays CSV');
is_deeply(rows(http_get('/json')), [['a,b', 1, 7]], 'selected and custom fields');

my $key = 'quote"\\' x 80;
http("GET /item?value=3 HTTP/1.0\r\nX-Key: $key\r\n\r\n");
my @rows = sort { $a->[0] cmp $b->[0] } @{rows(http_get('/json'))};
is_deeply(\@rows, [['a,b', 1, 7], [$key, 1, 3]], 'escaped keys and multiple rows');
is(scalar @{rows(http_get('/all'))->[0]}, 31, 'key, built-in and custom fields');

sub rows {
    my ($response) = @_;
    $response =~ s/^.*?\r\n\r\n//s;
    return decode_json($response);
}
