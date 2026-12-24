#!/bin/bash
# Remove the queue and the driver.
[ "$(id -u)" = 0 ] || { echo "Run: sudo $0"; exit 1; }
lpadmin -x Brother_Labels
rm -f /Library/Printers/TD4210D/rastertotd4 && rmdir /Library/Printers/TD4210D
