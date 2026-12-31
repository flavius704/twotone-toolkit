#!/bin/sh
# In with-cups.sh: what arrives at the printer, if the usual settings of this printer say
# something else about pages that the library has already arranged.
# Usage: check_helper.sh TEST_PRINTERS
# As the user has set it. CUPS does not care about capital letters, and knows older names, too.
lpoptions -p test -o number-up=2 -o Page-Ranges=1 -o outputorder=reverse -o Landscape=true \
    -o PageSize=Letter -o PageRegion=Letter -o InputSlot=Main -o Duplex=DuplexNoTumble > /dev/null
# For the whole server.
lpadmin -p test -o number-up-default=4 -o page-border-default=single -o mirror-default=true \
    -o fit-to-page-default=true -o page-ranges-default=1 -o orientation-requested-default=4 \
    -o landscape-default=true -o scaling-default=50 -o position-default=top \
    -o page-left-default=100 -o media-default=na_letter_8.5x11in -o print-scaling-default=fill
"$1" real || exit 1
patience=100
until [ -s "$CUPS_ROOT/jobs/1.options" ]; do
    patience=$((patience - 1))
    [ $patience = 0 ] && { echo "The job did not come"; exit 1; }
    sleep 0.1
done
options=" $(cat "$CUPS_ROOT/jobs/1.options") "
echo "$options"
for wanted in number-up=1 page-border=none outputorder=normal nomirror nofit-to-page nolandscape \
    sides=two-sided-short-edge InputSlot=Manual PageSize=A4 copies=2 \
    page-ranges=1-2147483647 orientation-requested=7; do
    case $options in
    *" $wanted "*) ;;
    *) echo "$wanted did not arrive"; exit 1 ;;
    esac
done
case $options in
*Page-Ranges=* | *PageSize=Letter* | *PageRegion=* | *InputSlot=Main* | *Duplex=DuplexNoTumble*)
    echo "An old setting wins against what was chosen"
    exit 1 ;;
esac
# A queue without a driver: the printer gets the settings itself, and has to know them.
lpadmin -p plain -E -v ipp://localhost:9/ipp/print > /dev/null 2>&1 || exit 1
# A class with that one in it.
lpadmin -p plain -c club > /dev/null 2>&1 && cupsenable club && cupsaccept club || exit 1
# The same on another computer, as far as CUPS can tell from its address.
lpadmin -p far -E -v ipp://localhost:9/printers/plain > /dev/null 2>&1 || exit 1
# And with a driver here, but perhaps none there.
lpadmin -p both -E -v ipp://localhost:9/printers/plain -P "$CUPS_ROOT/ppd/test.ppd" \
    > /dev/null 2>&1 || exit 1
mkfifo "$CUPS_ROOT/questions" || exit 1
"$TT_PRINT_HELPER" < "$CUPS_ROOT/questions" 3< "$CUPS_ROOT/sent.pdf" > "$CUPS_ROOT/answers" &
exec 4> "$CUPS_ROOT/questions"
job=1
for name in plain club far both; do
    job=$((job + 1))
    printf 'print\t%s\tPlain\nset\tmedia\tiso_a4_210x297mm\n\n' $name >&4
    patience=100
    until [ -s "$CUPS_ROOT/jobs/$job.options" ]; do
        patience=$((patience - 1))
        [ $patience = 0 ] && { echo "The job without a driver did not come: $name"; exit 1; }
        sleep 0.1
    done
    case " $(cat "$CUPS_ROOT/jobs/$job.options") " in
    *" orientation-requested=3 "*) ;;
    *) cat "$CUPS_ROOT/jobs/$job.options"; echo "A printer may not know this direction"; exit 1 ;;
    esac
    [ $name = both ] || cmp "$CUPS_ROOT/sent.pdf" "$CUPS_ROOT/jobs/$job.data" || exit 1
done
exec 4>&-
command -v pdfinfo > /dev/null || { echo "Not tested: how many pages arrive"; exit 0; }
pages=$(pdfinfo "$CUPS_ROOT/jobs/1.data" | awk '/^Pages:/ { print $2 }')
size=$(pdfinfo "$CUPS_ROOT/jobs/1.data" | awk '/^Page size:/ { print int($3) "x" int($5) }')
echo "$pages pages of $size"
[ "$size" = 595x841 ] || exit 1
# Some filters make the two copies themselves, and some of these give each one an empty last back.
[ "$pages" = 3 ] || [ "$pages" = 6 ] || [ "$pages" = 8 ] || exit 1
command -v pdftoppm > /dev/null || { echo "Not tested: how the pages look"; exit 0; }
cd "$CUPS_ROOT" || exit 1
pdftoppm -r 36 -l 3 sent.pdf sent && pdftoppm -r 36 -l 3 jobs/1.data came || exit 1
cmp -s sent-*1.ppm sent-*2.ppm && { echo "There is nothing on the pages"; exit 1; }
for page in 1 2 3; do
    cmp sent-*$page.ppm came-*$page.ppm || { echo "Page $page arrives in another way"; exit 1; }
done
