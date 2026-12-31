#!/bin/sh
# In with-cups.sh: what arrives at the printer, if the usual settings of this printer say
# something else about pages that the library has already arranged.
# Usage: check_helper.sh TEST_PRINTERS
lpoptions -p test -o number-up=2 -o page-ranges=1 -o outputorder=reverse > /dev/null
lpadmin -p test -o number-up-default=4 -o page-border-default=single -o mirror-default=true \
    -o fit-to-page-default=true
"$1" real || exit 1
patience=100
until [ -s "$CUPS_ROOT/jobs/1.options" ]; do
    patience=$((patience - 1))
    [ $patience = 0 ] && { echo "The job did not come"; exit 1; }
    sleep 0.1
done
options=" $(cat "$CUPS_ROOT/jobs/1.options") "
echo "$options"
for wanted in number-up=1 page-border=none outputorder=normal nomirror nofit-to-page \
    sides=two-sided-short-edge InputSlot=Manual PageSize=A4 copies=2; do
    case $options in
    *" $wanted "*) ;;
    *) echo "$wanted did not arrive"; exit 1 ;;
    esac
done
case $options in *page-ranges*) echo "Only a part is printed"; exit 1 ;; esac
command -v pdfinfo > /dev/null || { echo "Not tested: how many pages arrive"; exit 0; }
pages=$(pdfinfo "$CUPS_ROOT/jobs/1.data" | awk '/^Pages:/ { print $2 }')
echo "$pages pages"
[ "$pages" = 3 ] || [ "$pages" = 6 ] # some filters make the copies themselves
