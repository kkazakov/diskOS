# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 diskOS contributors
# Off-device host tests for diskOS pure-logic modules (arch#5 harness).
# Native x86-64 build with sanitizers + CFG_* paths pointed at a temp dir. Does NOT touch the
# device build (separate dir, separate Makefile). Run: make -C tests run
CC ?= cc
CFLAGS := -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
TDIR := /tmp/diskos_cfgtest
DEFS := -DCFG_PATH='"$(TDIR)/diskos.conf"' -DCFG_DIR='"$(TDIR)"' \
        -DLEGACY_CONF='"$(TDIR)/nolegacy1"' -DLEGACY_SWIPE='"$(TDIR)/nolegacy2"'

config_test: ../config.c config_test.c ../config.h
	$(CC) $(CFLAGS) $(DEFS) -I.. ../config.c config_test.c -o $@

playstate_test: ../playstate.c playstate_test.c ../playstate.h
	$(CC) $(CFLAGS) -I.. ../playstate.c playstate_test.c -o $@

# Album favourites: the real musicdb API against a throwaway song.db. DB_PATH is overridden so the
# test never touches the device path; --gc-sections drops the unused UI-only database functions.
AFDB := $(TDIR)/album_fav.db
album_fav_test: ../musicdb.c ../sqlite3.c album_fav_test.c ../musicdb.h
	$(CC) $(CFLAGS) -Wno-format-truncation -ffunction-sections -fdata-sections \
	  -DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DEFAULT_MEMSTATUS=0 \
	  -DSQLITE_DQS=0 -DSQLITE_OMIT_DEPRECATED \
	  -DDB_PATH='"$(AFDB)"' -DTEST_DB_PATH='"$(AFDB)"' -I.. \
	  ../musicdb.c ../sqlite3.c album_fav_test.c -o $@ -Wl,--gc-sections -lm -lpthread

# Year extraction from every tag container the scanner reads (the test includes scanner.c, so --gc-sections
# drops the DB/walk half of the scanner and only the tag readers survive).
year_tags_test: ../scanner.c ../sqlite3.c year_tags_test.c ../scanner.h
	$(CC) $(CFLAGS) -Wno-format-truncation -ffunction-sections -fdata-sections \
	  -DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DEFAULT_MEMSTATUS=0 \
	  -DSQLITE_DQS=0 -DSQLITE_OMIT_DEPRECATED -I.. \
	  ../sqlite3.c year_tags_test.c -o $@ -Wl,--gc-sections -lm

# Artists-drill album ordering: the real musicdb API over a throwaway song.db.
AODB := $(TDIR)/album_order.db
album_order_test: ../musicdb.c ../sqlite3.c album_order_test.c ../musicdb.h
	$(CC) $(CFLAGS) -Wno-format-truncation -ffunction-sections -fdata-sections \
	  -DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DEFAULT_MEMSTATUS=0 \
	  -DSQLITE_DQS=0 -DSQLITE_OMIT_DEPRECATED \
	  -DDB_PATH='"$(AODB)"' -DTEST_DB_PATH='"$(AODB)"' -I.. \
	  ../musicdb.c ../sqlite3.c album_order_test.c -o $@ -Wl,--gc-sections -lm -lpthread

.PHONY: run clean
run: config_test playstate_test album_fav_test year_tags_test album_order_test
	./config_test
	@echo "--- playstate ---"
	./playstate_test
	@echo "--- album favourites ---"
	./album_fav_test
	@echo "--- scanner years ---"
	./year_tags_test
	@echo "--- album order ---"
	./album_order_test

clean:
	rm -f config_test playstate_test album_fav_test year_tags_test album_order_test
