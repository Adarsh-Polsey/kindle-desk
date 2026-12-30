#!/bin/sh
# Opens one book: read.sh /mnt/us/books/Book.epub. Ends with 0 when it was closed, 3 when it does not open.
# KOReader's own start script also stops and restarts Amazon's reader, opens a port and looks for updates.
# None of that is needed here, and it took longer than opening the book.
cd /mnt/us/koreader || exit 1
export LC_ALL=en_US.UTF-8 KOREADER_DIR=/mnt/us/koreader STARDICT_DATA_DIR=data/dict EXT_FONT_DIR=/mnt/us/fonts
exec ./reader.lua "$1" >crash.log 2>&1
