/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host test: diskOS album favourites (DISKOS_ALBUM_FAV) through the real musicdb API.
 * Build/run: make -C tests album_fav_test && ./tests/album_fav_test */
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
    if(sqlite3_open(TEST_DB_PATH, &d) != SQLITE_OK){ fprintf(stderr, "open: %s\n", d ? sqlite3_errmsg(d) : "?"); exit(1); }
    return d;
}
static void exec(sqlite3 *d, const char *sql){
    char *err = NULL;
    if(sqlite3_exec(d, sql, 0, 0, &err) != SQLITE_OK){ fprintf(stderr, "sql: %s\n", err ? err : "?"); exit(1); }
    sqlite3_free(err);
}
static void add_song(sqlite3 *d, int id, const char *path, const char *title,
                     const char *artist, const char *album, const char *aa, int track){
    sqlite3_stmt *st = NULL;
    const char *sql =
        "INSERT INTO SONG(ID,PATH,NAME,TITLE,ALBUM,ARTIST,GENRE,DISC,TRACK,IS_CUE,IS_ISO,TITLE_CODE,NAME_CODE,"
        "ARTIST_CODE,ALBUM_CODE,GENRE_CODE,ALBUM_ARTIST,ALBUM_ARTIST_CODE,DURATION) "
        "VALUES(?1,?2,?2,?3,?4,?5,'Rock',1,?6,0,0,?7,?7,?7,?7,?7,?8,?7,180000);";
    if(sqlite3_prepare_v2(d, sql, -1, &st, NULL) != SQLITE_OK){ fprintf(stderr, "prep: %s\n", sqlite3_errmsg(d)); exit(1); }
    sqlite3_bind_int (st, 1, id);
    sqlite3_bind_text(st, 2, path, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, title, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 4, album, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 5, artist, -1, SQLITE_STATIC);
    sqlite3_bind_int (st, 6, track);
    sqlite3_bind_int (st, 7, id);
    if(aa) sqlite3_bind_text(st, 8, aa, -1, SQLITE_STATIC); else sqlite3_bind_null(st, 8);
    if(sqlite3_step(st) != SQLITE_DONE){ fprintf(stderr, "insert: %s\n", sqlite3_errmsg(d)); exit(1); }
    sqlite3_finalize(st);
}

int main(void){
    unlink(TEST_DB_PATH);
    sqlite3 *d = open_db();
    exec(d, "CREATE TABLE SONG(ID INTEGER PRIMARY KEY,PATH TEXT,NAME TEXT,TITLE TEXT,ALBUM TEXT,ARTIST TEXT,"
            "GENRE TEXT,DISC INT,TRACK INT,IS_CUE INT,IS_ISO INT,TITLE_CODE INT,NAME_CODE INT,ARTIST_CODE INT,"
            "ALBUM_CODE INT,GENRE_CODE INT,ALBUM_ARTIST TEXT,ALBUM_ARTIST_CODE INT,DURATION BIGINT);");
    /* Artist A owns two albums (Alpha has 2 songs, Beta 1). The compilation's album artist is "Various Artists" and
     * its second song credits "Artist A" as track artist: it must NOT join A's albums. */
    add_song(d, 1, "/sd/a1.mp3", "A One",   "Artist A", "Alpha", "Artist A", 1);
    add_song(d, 2, "/sd/a2.mp3", "A Two",   "Artist A", "Alpha", "Artist A", 2);
    add_song(d, 3, "/sd/a3.mp3", "A Three", "Artist A", "Beta",  "Artist A", 1);
    add_song(d, 4, "/sd/v1.mp3", "V One",   "Artist B", "Mix",   "Various Artists", 1);
    add_song(d, 5, "/sd/v2.mp3", "V Two",   "Artist A", "Mix",   "Various Artists", 2);
    sqlite3_close(d);

    CHECK(mdb_load() == 5);

    mdb_album_key_t alpha, alpha2, beta, mix, none;
    CHECK(mdb_album_key_by_path("/sd/a1.mp3", &alpha) == 1);
    CHECK(!strcmp(alpha.owner, "Artist A") && !strcmp(alpha.album, "Alpha") && !alpha.owner_null);
    CHECK(mdb_album_key_by_path("/sd/a2.mp3", &alpha2) == 1 && !strcmp(alpha2.album, "Alpha"));
    CHECK(mdb_album_key_by_path("/sd/a3.mp3", &beta) == 1 && !strcmp(beta.album, "Beta"));
    CHECK(mdb_album_key_by_path("/sd/v2.mp3", &mix) == 1);
    CHECK(!strcmp(mix.owner, "Various Artists") && !strcmp(mix.album, "Mix"));
    CHECK(mdb_album_key_by_path("/sd/missing.mp3", &none) == 0);

    /* toggle */
    CHECK(mdb_album_fav_get(&alpha) == 0);
    CHECK(mdb_album_fav_set(&alpha, 1) == 1);
    CHECK(mdb_album_fav_get(&alpha) == 1);
    CHECK(mdb_album_fav_set(&alpha, 0) == 1);
    CHECK(mdb_album_fav_get(&alpha) == 0);

    /* keys are exact: the same album name under another owner is a different favourite */
    CHECK(mdb_album_fav_set(&alpha, 1) == 1);
    CHECK(mdb_album_fav_set(&mix, 1) == 1);
    CHECK(mdb_album_fav_set(&mix, 0) == 1);
    CHECK(mdb_album_fav_get(&alpha) == 1 && mdb_album_fav_get(&mix) == 0);

    /* list: full count even when the caller's cap is smaller; rows carry the album's song count */
    CHECK(mdb_album_fav_list(NULL, NULL, 0) == 1);
    mdb_album_key_t keys[3]; int counts[3] = {0,0,0};
    CHECK(mdb_album_fav_list(keys, counts, 2) == 1);
    CHECK(!strcmp(keys[0].album, "Alpha") && counts[0] == 2);

    CHECK(mdb_album_fav_set(&beta, 1) == 1);   /* Beta, then Alpha: name order */
    CHECK(mdb_album_fav_set(&mix, 1) == 1);    /* Mix */
    CHECK(mdb_album_fav_list(NULL, NULL, 0) == 3);
    CHECK(mdb_album_fav_list(keys, counts, 1) == 3);          /* full count, one row written */
    CHECK(!strcmp(keys[0].album, "Alpha") && counts[0] == 2);
    CHECK(mdb_album_fav_list(keys, counts, 3) == 3);
    CHECK(!strcmp(keys[0].album, "Alpha") && !strcmp(keys[1].album, "Beta") && !strcmp(keys[2].album, "Mix"));

    /* An album that leaves the library drops out of the list but stays stored. */
    d = open_db();
    exec(d, "DELETE FROM SONG WHERE ALBUM='Beta';");
    sqlite3_close(d);
    CHECK(mdb_load() == 4);
    CHECK(mdb_album_fav_list(NULL, NULL, 0) == 2);
    CHECK(mdb_album_fav_get(&beta) == 1);      /* the row survives for a rescan that brings it back */
    CHECK(mdb_album_fav_set(&beta, 0) == 1);
    CHECK(mdb_album_fav_list(NULL, NULL, 0) == 2);

    unlink(TEST_DB_PATH);
    if(fails){ fprintf(stderr, "%d check(s) failed\n", fails); return 1; }
    printf("album favourites: ok\n");
    return 0;
}
