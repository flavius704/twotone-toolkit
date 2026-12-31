#!/bin/sh
# Stands in for twotone-print and does everything wrong that it can. BAD_HELPER says what.
greet() { echo "twotone-print 1"; }
exec 4<&0
{
    case $BAD_HELPER in
    mute) cat > /dev/null ;;                     # never says anything
    wrong) echo "Welcome to some other program"; cat > /dev/null ;;
    silent) greet; cat > /dev/null ;;            # never answers
    ends) greet; read -r line; echo "printer	one	One"; ;; # and is gone
    endless) greet; yes "printer	x" | tr -d '\n' ;;
    many) greet; read -r line; i=0
        while [ $i -lt 3000 ]; do echo "printer	p$i	Printer $i"; i=$((i + 1)); done
        echo "done"; cat > /dev/null ;;
    noise) greet; read -r line; head -c 200000 /dev/urandom; echo; echo "done"; cat > /dev/null ;;
    liar) greet
        while read -r word name rest; do
            case $word in
            list) printf 'done\n' ;;
            about)
                printf 'choice\ta\tb\nrange\t1\t2\ntext\nusual\tnone\n'
                printf 'state\t99\t\001\377bad\t\t-7\n'
                printf 'paper\t\t\t1\t1\n'
                printf 'paper\tnone\tNo size\t0\t0\t0\t0\t0\t0\n'
                printf 'paper\thuge\tToo large\t99999999999\t10\t0\t0\t0\t0\n'
                printf 'paper\tfull\tOnly margins\t1000\t1000\t500\t500\t0\t0\n'
                printf 'paper\tminus\tMinus\t1000\t1000\t-1\t0\t0\t0\n'
                printf 'paper\tgood\t\377\302\n'
                printf 'paper\tgood\t\377\302\t21000\t29700\t0\t0\t0\t0\tand\tmuch\tmore\tthan\tneeded\n'
                printf 'usual\tgood\n'
                printf 'own\t5\t5\t4\t4\nown\t1\n'
                printf 'option\t\tx\ty\n'
                printf 'option\tspeed\n'
                printf 'range\t9\t1\nrange\tone\ttwo\nrange\t3\t3\n'
                printf 'choice\nchoice\tfast\nconflict\tspeed\nprinter\tx\tx\njob\t7\n'
                printf 'done\ndone\nfailed\tnot asked\nstate\t3\n' ;;
            check) printf 'conflict\nconflict\tspeed\nfailed\n' ;;
            print) printf 'job\t-5\ndone\n' ;;
            esac
        done ;;
    esac
} <&4 &
