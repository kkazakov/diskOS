/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host test: Artists-drill album ordering by year (musicdb API).
 * Build/run: make -C tests album_order_test && ./tests/album_order_test */
#include "sqlite3.h"
#include "musicdb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef TEST_DB_PATH
#error "build with -DTEST_DB_PATH=\"/tmp/...\""
#endif

static int fails;
#define CHECK(c) do{ if(!(c)){ fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } }while(0)

static sqlite3 *open_db(void){
    sqlite3 *d = NULL;
    if(sqlite3_open(TEST_DB_PATH, &d) != SQLITE_OK){ fprintf(stderr, "open failed\n"); exit(1); }
    return d;
}
static void exec(sqlite3 *d, const char *sql){
    char *err = NULL;
    if(sqlite3_exec(d, sql, 0, 0, &err) != SQLITE_OK){ fprintf(stderr, "sql: %s\n", err ? err : "?"); exit(1); }
    sqlite3_free(err);
}
static void add_song(sqlite3 *d, int id, const char *path, const char *title, const char *artist,
                     const char *album, const char *genre, const char *year){
    sqlite3_stmt *st = NULL;
    const char *sql =
        "INSERT INTO SONG(ID,PATH,NAME,TITLE,ALBUM,ARTIST,GENRE,DISC,TRACK,IS_CUE,IS_ISO,TITLE_CODE,NAME_CODE,"
        "ARTIST_CODE,ALBUM_CODE,GENRE_CODE,ALBUM_ARTIST,ALBUM_ARTIST_CODE,DURATION,SONG_PRODUCTION_YEAR) "
        "VALUES(?1,?2,?2,?3,?4,?5,?6,1,1,0,0,0,0,0,0,0,NULL,0,180000,?8);";
    if(sqlite3_prepare_v2(d, sql, -1, &st, NULL) != SQLITE_OK){ fprintf(stderr, "prep failed\n"); exit(1); }
    sqlite3_bind_int (st, 1, id);
    sqlite3_bind_text(st, 2, path, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, title, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 4, album, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 5, artist, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 6, genre, -1, SQLITE_STATIC);
    (void)0;
    if(year) sqlite3_bind_text(st, 8, year, -1, SQLITE_STATIC); else sqlite3_bind_null(st, 8);
    if(sqlite3_step(st) != SQLITE_DONE){ fprintf(stderr, "insert failed\n"); exit(1); }
    sqlite3_finalize(st);
}

static char names[8][MDB_STR], artists[8][MDB_STR], buckets[8];
static int counts[8], years[8];

static int scope(const char *key, int kind){
    memset(names, 0, sizeof names); memset(artists, 0, sizeof artists);
    memset(buckets, 0, sizeof buckets); memset(counts, 0, sizeof counts); memset(years, 0, sizeof years);
    return mdb_scope_albums_buckets(kind, key, names, artists, counts, 8, buckets, years);
}
static int name_is(int i, const char *v){ return i >= 0 && i < 8 && !strcmp(names[i], v); }

int main(void){
    unlink(TEST_DB_PATH);
    sqlite3 *d = open_db();
    exec(d, "CREATE TABLE SONG(ID INTEGER PRIMARY KEY,PATH TEXT,NAME TEXT,TITLE TEXT,ALBUM TEXT,ARTIST TEXT,"
            "GENRE TEXT,DISC INT,TRACK INT,IS_CUE INT,IS_ISO INT,TITLE_CODE INT,NAME_CODE INT,ARTIST_CODE INT,"
            "ALBUM_CODE INT,GENRE_CODE INT,ALBUM_ARTIST TEXT,ALBUM_ARTIST_CODE INT,DURATION BIGINT,"
            "SONG_PRODUCTION_YEAR TEXT);");
    /* Artist A: two 2010 tracks, a 2000 album, a 1990 album whose tracks disagree (1985 wins as the album year),
     * and one album with no year at all. Artist B's album must never appear in A's scope. */
    add_song(d, 1, "/sd/a1.mp3", "A1", "Artist A", "Alpha",  "Rock", "2010");
    add_song(d, 2, "/sd/a2.mp3", "A2", "Artist A", "Alpha",  "Rock", "2010-05-01");
    add_song(d, 3, "/sd/m1.mp3", "M1", "Artist A", "Mid",    "Rock", "2000");
    add_song(d, 4, "/sd/z1.mp3", "Z1", "Artist A", "Zeta",   "Jazz", "1990");
    add_song(d, 5, "/sd/z2.mp3", "Z2", "Artist A", "Zeta",   "Jazz", "1985");
    add_song(d, 6, "/sd/u1.mp3", "U1", "Artist A", "Undated","Rock", NULL);
    add_song(d, 7, "/sd/b1.mp3", "B1", "Artist B", "Beta",   "Rock", "2020");
    sqlite3_close(d);

    CHECK(mdb_load() == 7);

    /* Default (mode 0): the historical alphabetical order. */
    CHECK(scope("Artist A", MDB_SCOPE_ARTIST) == 4);
    CHECK(mdb_scope_album_order() == 0);
    CHECK(name_is(0,"Alpha") && name_is(1,"Mid") && name_is(2,"Undated") && name_is(3,"Zeta"));

    mdb_set_scope_album_order(1);                    /* year, newest first — unknown last */
    CHECK(scope("Artist A", MDB_SCOPE_ARTIST) == 4);
    CHECK(name_is(0,"Alpha")  && years[0] == 2010);
    CHECK(name_is(1,"Mid")    && years[1] == 2000);
    CHECK(name_is(2,"Zeta")   && years[2] == 1985);  /* the album year is its EARLIEST year */
    CHECK(name_is(3,"Undated") && years[3] == 0);
    CHECK(counts[0] == 2 && counts[2] == 2);

    mdb_set_scope_album_order(2);                    /* year, oldest first — unknown stays last */
    CHECK(scope("Artist A", MDB_SCOPE_ARTIST) == 4);
    CHECK(name_is(0,"Zeta") && name_is(1,"Mid") && name_is(2,"Alpha") && name_is(3,"Undated"));

    /* Album-artist grouping still scopes correctly with year order on. */
    mdb_set_scope_album_order(1);
    CHECK(scope("Artist B", MDB_SCOPE_ARTIST) == 1 && name_is(0,"Beta") && years[0] == 2020);

    /* Genres keep alphabetical order regardless of the setting. */
    CHECK(scope("Rock", MDB_SCOPE_GENRE) == 4);
    CHECK(name_is(0,"Alpha") && name_is(1,"Beta") && name_is(2,"Mid") && name_is(3,"Undated"));
    CHECK(years[0] == 2010 && years[3] == 0);

    /* Missing/unknown key: no rows. */
    CHECK(scope("Nobody", MDB_SCOPE_ARTIST) == 0);

    /* A database without SONG_PRODUCTION_YEAR loads (years all 0) and keeps the alphabetical order. */
    sqlite3_close(open_db());                         /* no-op close of a fresh handle is safe */
    d = open_db(); exec(d, "ALTER TABLE SONG DROP COLUMN SONG_PRODUCTION_YEAR;"); sqlite3_close(d);
    CHECK(mdb_load() == 7);
    CHECK(scope("Artist A", MDB_SCOPE_ARTIST) == 4);
    CHECK(name_is(0,"Alpha") && years[0] == 0);

    unlink(TEST_DB_PATH);
    if(fails){ fprintf(stderr, "%d check(s) failed\n", fails); return 1; }
    printf("album order: ok\n");
    return 0;
}
