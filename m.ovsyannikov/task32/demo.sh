#!/bin/sh
set -eu

cd "$(dirname "$0")"

perl - "$@" <<'PERL'
use strict;
use warnings;
use Cwd qw(getcwd);
use File::Temp qw(tempdir);
use IPC::Open3;
use Symbol qw(gensym);
use Time::HiRes qw(clock_gettime CLOCK_MONOTONIC);

my $mb = @ARGV ? shift : 4;
my $lines = @ARGV ? shift : 40;

my $both = $ENV{BOTH} || 0;
my $rounds = $both ? 5 : 1;

die "Bad line count\n"
    unless $lines =~ /^\d+$/;

die "Use 1..32 MiB per client\n"
    unless $mb =~ /^\d+$/ && $mb >= 1 && $mb <= 32;

my $root = getcwd();

my $tmp = tempdir(
    "mix32-XXXXXXXX",
    TMPDIR => 1,
    CLEANUP => 1
);

chdir $tmp or die $!;

my $size = 2 * $mb * 1048576;

my ($server, @kids);
my $owner = $$;

$| = 1;

sub stop_all {
    for my $p (@kids, $server) {
        next unless $p;
        kill 'TERM', $p;
        waitpid($p, 0);
    }

    @kids = ();
    undef $server;
}

END {
    if ($$ == $owner) {
        stop_all();
        chdir $root;
    }
}

$SIG{INT} = $SIG{TERM} = sub {
    die "Stopped\n"
};

$SIG{ALRM} = sub {
    die "Timeout\n"
};

srand(31415);

my @expected;

for my $chars (
    "0123456789",
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
) {
    my $block = "";

    $block .= substr($chars, int(rand(length($chars))), 1)
        for 1..65536;

    my $input = $block x (16 * $mb);

    my $id = scalar @expected;

    open my $f, ">", "input$id" or die $!;

    print $f $input or die $!;

    close $f or die $!;

    push @expected, uc($input);
}

sub now {
    clock_gettime(CLOCK_MONOTONIC)
}

my %times;

print "\n";
print "========================================\n";
print " UNIX DOMAIN SOCKET TEST\n";
print "========================================\n";
print "Clients: 2\n";
print "Bytes per run: $size\n";
print "Rounds: $rounds\n";
print "========================================\n";

for my $r (1..$rounds) {

    my @order = $r % 2 ? (31,32) : (32,31);

    @order = (32) unless $both;

    for my $id (@order) {

        my $dir = $id == 31 ? "$root/../task31" : $root;

        my $name = $id == 31 ? "poll" : "SIGIO";

        alarm 90;

        my $err = gensym();

        $server = open3(
            my $in,
            my $out,
            $err,
            "$dir/server"
        );

        close $in;

        my $msg = <$err> || "Server failed\n";

        die $msg unless $msg =~ /Server ready/;

        my $text = "";

        my $start = now();

        for my $i (0,1) {

            my $p = fork();

            die $! unless defined $p;

            if ($p == 0) {
                open STDIN, "<", "input$i" or die $!;
                exec "$dir/client" or die $!;
            }

            push @kids, $p;
        }

        while (length($text) < $size) {

            sysread(
                $out,
                $text,
                65536,
                length($text)
            ) or die "Server stopped early\n";
        }

        my $t = now() - $start;

        while (@kids) {
            waitpid(shift @kids, 0);
            die "Client failed\n" if $?;
        }

        stop_all();

        alarm 0;

        my ($x, $y) = ($text, $text);

        $x =~ tr/0-9//cd;
        $y =~ tr/A-Z//cd;

        die "Bad data\n"
            unless $x eq $expected[0]
                && $y eq $expected[1];

        if ($r == 1) {

            print "\n";
            print "========================================\n";
            print " TASK $id - $name\n";
            print "========================================\n";

            my $len = 80 * $lines;

            $len = $size if $len > $size;

            my $sample = substr(
                $text,
                int(($size-$len)/2),
                $len
            );

            print "$1\n" while $sample =~ /(.{80})/g;

            print "\n";
        }

        $text =~ tr/0-9/0/;
        $text =~ tr/A-Z/1/;
        $text =~ tr/01/01/s;

        printf "Run %d %-5s %9.3f ms   switches=%d   OK\n",
            $r,
            $name,
            1000*$t,
            length($text)-1;

        push @{$times{$name}}, $t;
    }
}

print "\n";
print "========================================\n";
print " FINAL RESULTS\n";
print "========================================\n";

print "Median of $rounds runs:\n" if $both;

for my $name (sort keys %times) {

    my @sorted = sort { $a <=> $b }
        @{$times{$name}};

    my $t = $sorted[int($rounds/2)];

    printf "%-5s %9.3f ms  %8.2f MiB/s\n",
        $name,
        1000*$t,
        2*$mb/$t;
}

print "========================================\n";

PERL
