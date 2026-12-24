#!/bin/bash
# test/run.sh file.pdf outprefix "options": PDF -> macOS rasteriser -> our filter
here=$(cd "$(dirname "$0")/.." && pwd); export PPD=$here/build/td4210d.ppd
export CONTENT_TYPE=application/pdf FINAL_CONTENT_TYPE=printer/x PRINTER=test CUPS_SERVERROOT=/etc/cups
F=/usr/libexec/cups/filter
$F/cgpdftopdf 1 me t "${4:-1}" "$3" "$1" 2>$2.log | $F/cgpdftoraster 1 me t 1 "$3" 2>>$2.log >$2.ras
"$here/build/rastertotd4" 1 me t 1 "$3" "$2.ras" >$2.prn 2>>$2.log; echo "exit $?"; grep -E '^(ERROR|WARNING)' $2.log; ls -l $2.ras $2.prn | awk '{print $5,$9}'
