#!/bin/sh
# Stands in for twotone-print and does everything wrong that it can. BAD_HELPER says what.
# "two" is a good one, with two printers that are always the same, for the tests of the window.
# "office" is the same, but the first one can do a lot. It cannot staple what has two sides.
# "slow" never says whether the settings go together, and prints on one side only. "label" has only
# a tiny paper.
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
        [ $BAD_HELPER != label ] || printf 'paper\tdot\tDot\t100\t100\t0\t0\t0\t0\n'
        [ $BAD_HELPER = label ] || printf 'paper\ta4\tA4\t21000\t29700\t400\t400\t400\t400\n'
        [ $BAD_HELPER != slow ] || offer sides one-sided Sides one-sided Off
        [ $BAD_HELPER != office ] || office
        printf 'usual\ta4\ndone\n' ;;
    aboutsecond) printf 'state\t5\tmedia-empty-error,toner-low-warning\t1\t2\n'
        printf 'paper\tletter\tUS Letter\t21590\t27940\t3000\t400\t400\t400\ndone\n' ;;
    check*) [ $BAD_HELPER != slow ] || return
        case $settings in
        *"finishings=4 "*sides=two*) printf 'conflict\tfinishings\nconflict\tsides\n' ;;
        *sides=two*"finishings=4 "*) printf 'conflict\tsides\nconflict\tfinishings\n' ;;
        esac
        printf 'done\n' ;;
    print*) [ $BAD_HELPER != busy ] || return
        case $printer in
        first) echo printed >> "${HELPER_JOB:-/dev/null}"
            cat <&3 > "${HELPER_JOB:-/dev/null}${HELPER_JOB:+.pdf}"
            printf 'job\t1\ndone\n' ;;
        second) printf 'failed\tThis printer does not exist any more\n' ;;
        esac ;;
    esac
}
offer() { # KEY USUAL LABEL, and pairs of VALUE LABEL
    printf 'option\t%s\t%s\t%s\n' "$1" "$2" "$3"
    shift 3
    while [ $# -gt 0 ]; do printf 'choice\t%s\t%s\n' "$1" "$2"; shift 2; done
}
office() {
    printf 'paper\ta5\tA5\t14800\t21000\t400\t400\t400\t400\n'
    printf 'own\t7600\t12700\t21600\t35600\n'
    offer copies 1 Copies; printf 'range\t1\t99\n'
    offer multiple-document-handling separate-documents-collated-copies Collate \
        separate-documents-collated-copies Yes separate-documents-uncollated-copies No
    offer sides one-sided Sides one-sided Off two-sided-long-edge Long \
        two-sided-short-edge Short
    offer media-source auto Source auto Automatic tray-1 'Tray 1'
    offer media-type stationery Type stationery 'Plain paper' labels Labels
    offer job-hold-until no-hold Hold no-hold No indefinite Yes evening Evening weekend Weekend
    offer job-priority 50 Priority; printf 'range\t1\t100\n'
    offer job-sheets none,none Cover none None standard Standard secret Secret
    offer job-account-id '' Account; printf 'text\n'
    offer print-quality 4 'Print Quality' 3 Draft 4 Normal 5 High
    offer finishings 3 Finishings 3 None 4 Staple
    offer darkness 4 Darkness; printf 'range\t1\t7\n'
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
    two | office | slow | label | busy | late | gone) greet
        while read -r word name rest; do
            case $word in
            list | about | check | print) question=$word printer=$name settings= ;;
            set) settings="$settings$name=$rest "
                [ $question != print ] || echo "$name $rest" >> "${HELPER_JOB:-/dev/null}" ;;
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
                printf 'paper\tdot\tDot\t99\t99\t0\t0\t0\t0\n'
                printf 'own\t5\t5\t4\t4\nown\t1\nown\t5\t5\t99\t99\n'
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
