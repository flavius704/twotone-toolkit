#!/bin/sh
# Stands in for twotone-print and does everything wrong that it can. BAD_HELPER says what.
# "two" is a good one, with two printers that are always the same, for the tests of the window.
# "late" and "gone" need a second for the answer about the first printer, and it is another one.
# What it prints is in $HELPER_JOB.pdf, and the settings in $HELPER_JOB, if that is set.
greet() { echo "twotone-print 1"; }
answer() {
    case $question$printer in
    list) printf 'printer\tsecond\tThe second\t0\n'
        printf 'printer\tfirst\tThe first, \304\205\t1\ndone\n' ;;
    aboutfirst) [ $BAD_HELPER != late ] || { sleep 1; printer=second; answer; return; }
        [ $BAD_HELPER != gone ] || { sleep 1; printf 'failed\tIt cannot be reached\n'; return; }
        printf 'state\t3\tnone\t1\t0\n'
        printf 'paper\ta4\tA4\t21000\t29700\t400\t400\t400\t400\n'
        printf 'usual\ta4\ndone\n' ;;
    aboutsecond) printf 'state\t5\tmedia-empty-error,toner-low-warning\t1\t2\n'
        printf 'paper\tletter\tUS Letter\t21590\t27940\t3000\t400\t400\t400\ndone\n' ;;
    print*) [ $BAD_HELPER != busy ] || return
        case $printer in
        first) echo printed >> "${HELPER_JOB:-/dev/null}"
            cat <&3 > "${HELPER_JOB:-/dev/null}${HELPER_JOB:+.pdf}"
            printf 'job\t1\ndone\n' ;;
        second) printf 'failed\tThis printer does not exist any more\n' ;;
        esac ;;
    esac
}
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
    flood) greet; read -r line; read -r line; yes "gone	x" ;; # never stops
    two | busy | late | gone) greet
        while read -r word name rest; do
            case $word in
            list | about | print) question=$word printer=$name ;;
            set) echo "$name $rest" >> "${HELPER_JOB:-/dev/null}" ;;
            '') answer ;; # Only now is the question complete.
            esac
        done ;;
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
