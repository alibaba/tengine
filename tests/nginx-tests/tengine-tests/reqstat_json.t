#!/usr/bin/perl

# Tests for req_status_show_format.

###############################################################################

use warnings;
use strict;

use Test::More;

use Socket qw/ CRLF /;

BEGIN { use FindBin; chdir($FindBin::Bin); }

use lib 'lib';
use Test::Nginx qw/ :DEFAULT http_content /;

###############################################################################

select STDERR; $| = 1;
select STDOUT; $| = 1;

eval { require JSON::PP; };
plan(skip_all => "JSON::PP not installed") if $@;

my $t = Test::Nginx->new()->has(qw/http reqstat/)->plan(55);

my $gzip = $t->has_module('gzip') && eval { require IO::Uncompress::Gunzip; };
my $charset = $t->has_module('charset');

my $conf = <<'EOC';

%%TEST_GLOBALS%%

daemon off;

events {
}

http {
    %%TEST_GLOBALS_HTTP%%

    req_status_zone requests "$http_x_key" 1M;
    req_status_zone_key_length requests 640;
    req_status_zone_add_indicator requests $arg_value $arg_other;

    req_status_zone others "$http_x_key" 1M;
    req_status_zone_add_indicator others $arg_other;

    req_status_zone zone_a "$http_x_key" 1M;
    req_status_zone_key_length zone_a %%KEY_LENGTH%%;
    req_status_zone_add_indicator zone_a $arg_a;

    req_status_zone zone_b "$http_x_key" 1M;
    req_status_zone_key_length zone_b 0;
    req_status_zone_add_indicator zone_b $arg_b;

    req_status_zone uris "$uri" 1M;
    req_status_zone_key_length uris 32;

    req_status_zone big "$uri" 1M;
    req_status_zone_key_length big 3000;

    req_status_show_format %%FORMAT%%;

    large_client_header_buffers 4 32k;

    server {
        listen 127.0.0.1:8080;

        location /item {
            req_status requests others;
        }

        location /disjoint {
            req_status zone_a zone_b;
            return 204;
        }

        location /show_disjoint {
            req_status_show zone_a zone_b;
            req_status_show_field req_total $arg_a $ARG_B;
        }

        location /csv_disjoint {
            req_status_show zone_b;
            req_status_show_field req_total $arg_b;
            req_status_show_format csv;
        }

        location /uri/ {
            req_status uris;
            alias %%TESTDIR%%/;
        }

        location /big/ {
            req_status big;
            return 204;
        }

        location /show_big {
            req_status_show big uris;
            req_status_show_field req_total;
        }

        location /others {
            req_status_show others requests;
            req_status_show_field $arg_other;
        }

        location /values {
            req_status_show others requests;
            req_status_show_field $arg_value;
        }

        location /csv {
            req_status_show requests;
            req_status_show_field req_total $arg_value;
            req_status_show_format csv;
        }

        location /json {
            req_status_show requests;
            req_status_show_field req_total $arg_value req_total;
        }

        location /all {
            req_status_show requests;
        }

        location /uris {
            req_status_show uris;
            req_status_show_field req_total;
        }

        location /zones {
            req_status_show uris requests;
            req_status_show_field req_total $arg_other;
        }

        location /used {
            req_status_show;
        }

%%FILTERS%%
    }

    server {
        listen 127.0.0.1:8081;
        req_status_show_format csv;

        location / {
            req_status_show requests;
            req_status_show_field req_total;
        }
    }
}

EOC

my $filters = '';

$filters .= <<'EOC' if $gzip;
        location /gzip {
            gzip on;
            gzip_types application/json;
            gzip_min_length 0;
            req_status_show requests;
        }
EOC

$filters .= <<'EOC' if $charset;
        location /charset {
            charset utf-8;
            charset_types application/json;
            req_status_show requests;
        }
EOC

$conf =~ s/%%FILTERS%%/$filters/;

$conf =~ s/%%KEY_LENGTH%%/300/;

(my $good = $conf) =~ s/%%FORMAT%%/json/;
(my $bad = $conf) =~ s/%%FORMAT%%/xml/;

$t->write_file('item', 'ok');
$t->write_file_expand('nginx.conf', $bad);

my $out = `$Test::Nginx::NGINX -t -p $t->{_testdir}/ -c nginx.conf -e error.log 2>&1`;
like($out, qr/invalid value "xml"/, 'invalid format');

# no zone is in use

$t->write_file_expand('nginx.conf', <<'EOC');

%%TEST_GLOBALS%%

daemon off;

events {
}

http {
    %%TEST_GLOBALS_HTTP%%

    req_status_zone unused "$uri" 1M;

    server {
        listen 127.0.0.1:8080;

        location /csv {
            req_status_show;
        }

        location /json {
            req_status_show;
            req_status_show_format json;
        }
    }
}

EOC

$t->run();

like(http_get('/csv'), qr/^HTTP\/1.1 204 /, 'no zones in csv');

my $r = http_get('/json');
like($r, qr/^HTTP\/1.1 200 .*^Content-Type: application\/json\r?$/ms,
	'no zones in json');
is(http_content($r), "[]\n", 'no zones in json, content');

$t->stop();

###############################################################################

$t->write_file_expand('nginx.conf', $good);
$t->run();

$r = http_get('/json');
like($r, qr/^Content-Type: application\/json\r?$/mi, 'content type');
is_deeply(json($r), [{ zone => 'requests', rows => [] }], 'empty zone');

item('a,b', 'value=7&other=5');

like(http_get('/csv'), qr/\r\n\r\na,b,1,7\n\z/, 'csv overrides inherited json');
like(http_get('/', socket => IO::Socket::INET->new(Proto => 'tcp',
	PeerAddr => '127.0.0.1:' . port(8081))), qr/\r\n\r\na,b,1\n\z/,
	'csv in server');

like(http_get('/json'), qr/"kv":"a,b","req_total":1,"\$arg_value":7\}/,
	'selected fields once and in order');

$r = http_get('/json');
like($r, qr/^Content-Length: @{[ length(http_content($r)) ]}\r?$/m,
	'content length');

my $h = http_head('/json');
like($h, qr/^Content-Length: [1-9]\d*\r?$/m, 'head length');
like($h, qr/\r\n\r\n\z/, 'head has no body');

$h = http_head('/csv');
like($h, qr/^HTTP\/1.1 200 (?!.*Content-Length)/s, 'csv head');
like($h, qr/\r\n\r\n\z/, 'csv head has no body');

my $row = json(http_get('/all'))->[0]{rows}[0];
is(scalar keys %$row, 32, 'all fields');
is($row->{kv}, 'a,b', 'all key');
is($row->{conn_total}, 1, 'all conn_total');
is($row->{req_total}, 1, 'all req_total');
is($row->{http_2xx}, 1, 'all http_2xx');
is($row->{http_200}, 1, 'all http_200');
is($row->{http_404}, 0, 'all http_404');
is($row->{ups_req}, 0, 'all ups_req');
cmp_ok($row->{bytes_in}, '>', 0, 'all bytes_in');
cmp_ok($row->{bytes_out}, '>', 0, 'all bytes_out');
is($row->{'$arg_value'}, 7, 'all first indicator');
is($row->{'$arg_other'}, 5, 'all second indicator');

my $key = 'quote"\\' x 80;
item($key, 'value=3');
is_deeply(rows('/json'), {
	'a,b' => { req_total => 1, '$arg_value' => 7 },
	$key => { req_total => 1, '$arg_value' => 3 }
}, 'quotes and several rows');

# the key of the second zone is $uri, cut at 32 bytes

http_get('/uri/%01%08%09%0a%0c%0d%1f');
http_get('/uri/' . '%01' x 40);
http_get('/uri/%ff');
http_get('/uri/' . 'x' x 26 . '%e4%b8%ad');
http_get('/uri/%e4%b8%ad');

$r = http_get('/uris');
like($r, qr/\\u0001\\b\\t\\n\\f\\r\\u001F/, 'control bytes');

is_deeply([ sort keys %{rows('/uris')} ], [ sort(
	"/uri/\x01\x08\x09\x0a\x0c\x0d\x1f",
	'/uri/' . "\x01" x 27,
	"/uri/\x{fffd}",
	'/uri/' . 'x' x 26 . "\x{fffd}",
	"/uri/\x{4e2d}"
) ], 'keys are valid utf-8');

my $z = json(http_get('/zones'));
is_deeply([ map { $_->{zone} } @$z ], [ 'uris', 'requests' ], 'zone names');
ok(!grep({ exists $_->{'$arg_other'} } @{$z->[0]{rows}}),
	'no field for a missing indicator');
is(scalar grep({ exists $_->{'$arg_other'} } @{$z->[1]{rows}}), 2,
	'field for an existing indicator');

# both zones have indicators, "others" has the second one in the first place

$z = json(http_get('/others'));
is_deeply($z->[0]{rows}[-1], { kv => 'a,b', '$arg_other' => 5 },
	'indicator found by name');
is_deeply($z->[1]{rows}[-1], { kv => 'a,b', '$arg_other' => 5 },
	'indicator found by name, second place');

$z = json(http_get('/values'));
is_deeply($z->[0]{rows}[-1], { kv => 'a,b' }, 'no other indicator instead');
is_deeply($z->[1]{rows}[-1], { kv => 'a,b', '$arg_value' => 7 },
	'indicator of one zone');

is(scalar @{json(http_get('/used'))}, 6, 'zones in use');

# zones with different indicators

is_deeply(json(http_get('/show_disjoint')), [
	{ zone => 'zone_a', rows => [] },
	{ zone => 'zone_b', rows => [] }
], 'different indicators, empty zones');

my $long = 'k' x 300;
http("GET /disjoint?a=3&b=4 HTTP/1.0" . CRLF . "X-Key: $long" . CRLF . CRLF);

$z = json(http_get('/show_disjoint'));
is_deeply($z->[0]{rows}, [ { kv => $long, req_total => 1, '$arg_a' => 3 } ],
	'different indicators, first zone');
is_deeply($z->[1]{rows}, [ { kv => '', req_total => 1, '$arg_b' => 4 } ],
	'different indicators, second zone and empty key');
like(http_get('/csv_disjoint'), qr/\r\n\r\n,1,4\n\z/, 'csv indicator');

# more rows than one buffer can hold, each with a worst-case key

http_get('/uri/' . sprintf('%03d', $_) . '%01' x 24) for (1 .. 200);

my $rows = rows('/uris');
is(scalar keys %$rows, 205, 'several buffers');
is(scalar grep({ $_->{req_total} != 1 } values %$rows), 0,
	'several buffers, counters');

# a row that is larger than one buffer, first and then after other rows

http_get('/big/' . '%01' x 2995);

$z = json(http_get('/show_big'));
is(length $z->[0]{rows}[0]{kv}, 3000, 'row larger than a buffer');
is(scalar @{$z->[1]{rows}}, 205, 'rows after a large row');

http_get('/big/' . $_ . '%01' x 2994) for (1 .. 3);
http_get('/big/small');

$z = json(http_get('/show_big'));
is_deeply([ map { length $_->{kv} } @{$z->[0]{rows}} ],
	[ 10, 3000, 3000, 3000, 3000 ], 'several large rows');
unlike($t->read_file('error.log'), qr/zero size buf/, 'no empty buffers');

SKIP: {
skip 'no charset', 1 unless $charset;

like(http_get('/charset'),
	qr/^Content-Type: application\/json; charset=utf-8\r?$/m,
	'charset_types');

}

SKIP: {
skip 'no gzip or IO::Uncompress::Gunzip', 3 unless $gzip;

$r = http(
	'GET /gzip HTTP/1.1' . CRLF
	. 'Host: localhost' . CRLF
	. 'Connection: close' . CRLF
	. 'Accept-Encoding: gzip' . CRLF . CRLF
);
like($r, qr/^Content-Encoding: gzip\r?$/m, 'gzip_types');
like($r, qr/^Transfer-Encoding: chunked\r?$/m, 'chunked');

my ($gz, $plain) = (http_content($r));
IO::Uncompress::Gunzip::gunzip(\$gz => \$plain);
is(scalar @{JSON::PP::decode_json($plain)->[0]{rows}}, 2, 'gzip content');

}

# keys that were added with a larger key length

(my $short = $good) =~ s/(key_length zone_a) 300/$1 8/;
$t->write_file_expand('nginx.conf', $short);

my $exits = exits($t);
$t->reload();

for (1 .. 50) {
	last if exits($t) > $exits;
	select undef, undef, undef, 0.1;
}

http("GET /disjoint?a=5 HTTP/1.0" . CRLF . "X-Key: " . 'n' x 20
	. CRLF . CRLF);

$z = json(http_get('/show_disjoint'));
is(scalar @{$z->[0]{rows}}, 2, 'rows after reload');
is_deeply($z->[0]{rows}[0], { kv => 'n' x 8, req_total => 1, '$arg_a' => 5 },
	'new key after reload');
is_deeply($z->[0]{rows}[1], { kv => $long, req_total => 1, '$arg_a' => 3 },
	'longer key after reload');

$t->stop();

# an unknown indicator is still an error

(my $unknown = $good) =~ s/\$ARG_B/\$arg_c/;
$t->write_file_expand('nginx.conf', $unknown);

$out = `$Test::Nginx::NGINX -t -p $t->{_testdir}/ -c nginx.conf -e error.log 2>&1`;
like($out, qr/field "arg_c" does not exist/, 'unknown indicator');

###############################################################################

sub exits {
	my ($t) = @_;
	return scalar(() = $t->read_file('error.log') =~ /exited with code/g);
}

sub item {
	my ($key, $args) = @_;
	http("GET /item?$args HTTP/1.0" . CRLF . "X-Key: $key" . CRLF . CRLF);
}

sub json {
	my ($r) = @_;
	return JSON::PP::decode_json(http_content($r));
}

sub rows {
	my ($uri) = @_;
	my %rows;

	for my $row (@{json(http_get($uri))->[0]{rows}}) {
		$rows{delete $row->{kv}} = $row;
	}

	return \%rows;
}

###############################################################################
