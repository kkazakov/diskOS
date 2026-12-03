/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host test: year extraction from every tag container the scanner reads.
 * Build/run: make -C tests year_tags_test && ./tests/year_tags_test */
#include "../scanner.c"
#include <assert.h>

static int fails;
#define CHECK(c) do{ if(!(c)){ fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } }while(0)

static const char *tmp_path(const char *name){
    static char p[512];
    snprintf(p, sizeof p, "/tmp/diskos_year_%s", name);
    return p;
}
static void put(FILE *f, const void *b, size_t n){
    if(fwrite(b, 1, n, f) != n){ fprintf(stderr, "write failed\n"); exit(1); }
}
static void put32le(FILE *f, unsigned v){ unsigned char b[4] = { v & 255, (v >> 8) & 255, (v >> 16) & 255, (v >> 24) & 255 }; put(f, b, 4); }
static void put32be(FILE *f, unsigned v){ unsigned char b[4] = { (v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255 }; put(f, b, 4); }
static void synch32out(FILE *f, unsigned v){ unsigned char b[4] = { (v >> 21) & 127, (v >> 14) & 127, (v >> 7) & 127, v & 127 }; put(f, b, 4); }

/* Read back title/year through the scanner's own dispatcher. */
static int read_year(const char *path, const char *ext, int *year){
    char name[256]; snprintf(name, sizeof name, "file%s", ext);
    char title[TAGLEN], artist[TAGLEN], album[TAGLEN], genre[TAGLEN], aa[TAGLEN];
    int track = 0, disc = 0, y = 0, tt = 0; long long dur = 0;
    int rc = tags_with_provenance(path, name, title, artist, album, genre, aa, &track, &disc, &y, &dur, &tt);
    *year = y;
    return rc;
}

static void make_id3v24(const char *path, const char *date){
    unsigned flen = 1 + (unsigned)strlen(date);
    unsigned tsize = 10 + flen;
    FILE *f = fopen(path, "wb"); assert(f);
    put(f, "ID3", 3); put(f, "\x04\x00\x00", 3);   /* v2.4, no flags */
    synch32out(f, tsize);
    put(f, "TDRC", 4); synch32out(f, flen); put(f, "\x00\x00", 2);
    put(f, "\x03", 1); put(f, date, strlen(date));
    put(f, "\x00\x00\x00\x00", 4);                 /* a little audio-ish tail */
    fclose(f);
}
static void make_id3v1(const char *path, const char *year){
    FILE *f = fopen(path, "wb"); assert(f);
    unsigned char tag[128] = {0};
    memcpy(tag, "TAG", 3);
    memcpy(tag + 3, "Old Title", 9);
    memcpy(tag + 33, "Old Artist", 10);
    memcpy(tag + 63, "Old Album", 9);
    memcpy(tag + 93, year, 4);
    tag[127] = 12;                                 /* genre */
    put(f, tag, 128);
    fclose(f);
}
static void make_flac(const char *path, const char *date){
    char kv[256]; int n = snprintf(kv, sizeof kv, "DATE=%s", date);
    FILE *f = fopen(path, "wb"); assert(f);
    put(f, "fLaC", 4);
    unsigned body = 4 + 4 + 4 + (unsigned)n;       /* vendor len + vendor + count + one comment */
    unsigned char hdr[4] = { 0x80 | 4, (body >> 16) & 255, (body >> 8) & 255, body & 255 };   /* last block, VORBIS_COMMENT */
    put(f, hdr, 4);
    put32le(f, 0); put32le(f, 1); put32le(f, (unsigned)n);
    put(f, kv, (size_t)n);
    fclose(f);
}
static unsigned char *mp4_udta(const char *year, unsigned *out_n){
    /* ilst > (c)day > data(flags+locale + text) */
    unsigned char data[512]; unsigned dn = 8;
    memset(data, 0, 8); memcpy(data + 8, year, strlen(year)); dn += (unsigned)strlen(year);
    unsigned char databox[600]; unsigned dbn = 8 + dn;
    databox[0] = (dbn >> 24) & 255; databox[1] = (dbn >> 16) & 255; databox[2] = (dbn >> 8) & 255; databox[3] = dbn & 255;
    memcpy(databox + 4, "data", 4); memcpy(databox + 8, data, dn);
    unsigned char itembox[700]; unsigned ibn = 8 + dbn;
    itembox[0] = (ibn >> 24) & 255; itembox[1] = (ibn >> 16) & 255; itembox[2] = (ibn >> 8) & 255; itembox[3] = ibn & 255;
    itembox[4] = 0xA9; memcpy(itembox + 5, "day", 3); memcpy(itembox + 8, databox, dbn);
    unsigned char ilst[800]; unsigned iln = 8 + ibn;
    ilst[0] = (iln >> 24) & 255; ilst[1] = (iln >> 16) & 255; ilst[2] = (iln >> 8) & 255; ilst[3] = iln & 255;
    memcpy(ilst + 4, "ilst", 4); memcpy(ilst + 8, itembox, ibn);
    unsigned char *ud = calloc(1, 1200); unsigned un = 0;
    unsigned int metasz = 8 + 4 + iln;              /* size + "meta" + 4 full-box bytes + ilst */
    ud[un++] = (metasz >> 24) & 255; ud[un++] = (metasz >> 16) & 255; ud[un++] = (metasz >> 8) & 255; ud[un++] = metasz & 255;
    memcpy(ud + un, "meta", 4); un += 4;
    memset(ud + un, 0, 4); un += 4;                 /* version/flags */
    memcpy(ud + un, ilst, iln); un += iln;
    *out_n = un;
    return ud;
}
static void make_m4a(const char *path, const char *year){
    unsigned un; unsigned char *ud = mp4_udta(year, &un);
    FILE *f = fopen(path, "wb"); assert(f);
    unsigned udta_sz = 8 + un;
    unsigned moov_sz = 8 + udta_sz;
    put32be(f, moov_sz); put(f, "moov", 4);
    put32be(f, udta_sz); put(f, "udta", 4); put(f, ud, un);
    free(ud);
    fclose(f);
}
static void make_wav(const char *path, const char *date){
    /* RIFF > LIST/INFO > ICRD */
    unsigned char buf[512]; unsigned n = 0;
    unsigned dlen = (unsigned)strlen(date);
    unsigned item = 8 + dlen + (dlen & 1);
    unsigned list = 8 + 4 + item;
    unsigned total = 12 + list;                     /* RIFF hdr + WAVE + LIST */
    memcpy(buf + n, "RIFF", 4); n += 4;
    buf[n++] = (total - 8) & 255; buf[n++] = ((total - 8) >> 8) & 255; buf[n++] = ((total - 8) >> 16) & 255; buf[n++] = ((total - 8) >> 24) & 255;
    memcpy(buf + n, "WAVE", 4); n += 4;
    memcpy(buf + n, "LIST", 4); n += 4;
    buf[n++] = list - 8; buf[n++] = (list - 8) >> 8; buf[n++] = (list - 8) >> 16; buf[n++] = (list - 8) >> 24;
    memcpy(buf + n, "INFO", 4); n += 4;
    memcpy(buf + n, "ICRD", 4); n += 4;
    buf[n++] = dlen; buf[n++] = dlen >> 8; buf[n++] = dlen >> 16; buf[n++] = dlen >> 24;
    memcpy(buf + n, date, dlen); n += dlen;
    if(dlen & 1) buf[n++] = 0;
    FILE *f = fopen(path, "wb"); assert(f); put(f, buf, n); fclose(f);
}
static void make_ape(const char *path, const char *year){
    /* item: value size LE, flags LE, key NUL, value; then a 32-byte footer */
    unsigned char item[64]; unsigned n = 0;
    unsigned vlen = (unsigned)strlen(year);
    item[n++] = vlen; item[n++] = vlen >> 8; item[n++] = vlen >> 16; item[n++] = vlen >> 24;
    item[n++] = 0; item[n++] = 0; item[n++] = 0; item[n++] = 0;   /* text, read-only flags */
    memcpy(item + n, "Year", 5); n += 5;
    memcpy(item + n, year, vlen); n += vlen;
    unsigned size = n + 32;
    unsigned char footer[32] = {0};
    memcpy(footer, "APETAGEX", 8);
    footer[8] = 0xD0; footer[9] = 0x07;            /* version 2000 LE */
    footer[12] = size & 255; footer[13] = (size >> 8) & 255; footer[14] = (size >> 16) & 255; footer[15] = (size >> 24) & 255;
    footer[16] = 1;                                /* one item */
    FILE *f = fopen(path, "wb"); assert(f); put(f, item, n); put(f, footer, 32); fclose(f);
}

/* ---- the scanner's DB write: year lands in SONG_PRODUCTION_YEAR (insert and merge-update) ---------- */
static sqlite3 *year_db_open(void){
    const char *path = "/tmp/diskos_year_tags.db";
    remove(path);
    sqlite3 *d = NULL;
    assert(sqlite3_open(path, &d) == SQLITE_OK);
    assert(sqlite3_exec(d, "BEGIN IMMEDIATE;", 0, 0, 0) == SQLITE_OK);
    assert(sqlite3_exec(d, SCHEMA_SONG, 0, 0, 0) == SQLITE_OK);
    sqlite3_exec(d, "ALTER TABLE SONG ADD COLUMN ACCENT INTEGER DEFAULT 0;", 0, 0, 0);
    assert(libsort_setup(d));
    assert(sqlite3_prepare_v2(d, INS_SONG, -1, &g_ins, NULL) == SQLITE_OK);
    assert(sqlite3_prepare_v2(d, UPD_SONG, -1, &g_upd, NULL) == SQLITE_OK);
    assert(sqlite3_prepare_v2(d, CUE_CHECK, -1, &g_cuechk, NULL) == SQLITE_OK);
    assert(sqlite3_exec(d, SEEN_DDL, 0, 0, 0) == SQLITE_OK);
    assert(sqlite3_prepare_v2(d, SEEN_INS, -1, &g_seen, NULL) == SQLITE_OK);
    assert(sqlite3_exec(d, PROTECT_DDL, 0, 0, 0) == SQLITE_OK);
    assert(sqlite3_prepare_v2(d, "INSERT OR IGNORE INTO protected_roots(ROOT,SUBTREE) VALUES(?1,?2);",
                              -1, &g_protect, NULL) == SQLITE_OK);
    g_db = d; g_scan_err = 0;
    return d;
}
static int stored_year(const char *path){
    sqlite3_stmt *st = NULL; int y = -1;
    if(sqlite3_prepare_v2(g_db, "SELECT SONG_PRODUCTION_YEAR FROM SONG WHERE PATH=?1 ORDER BY ID LIMIT 1;",
                          -1, &st, NULL) != SQLITE_OK) return -1;
    sqlite3_bind_text(st, 1, path, -1, SQLITE_TRANSIENT);
    if(sqlite3_step(st) == SQLITE_ROW){
        const unsigned char *t = sqlite3_column_text(st, 0);
        y = t ? year_of((const char *)t) : 0;
    }
    sqlite3_finalize(st);
    return y;
}
static int stored_null_year(const char *path){
    sqlite3_stmt *st = NULL; int isnull = 0;
    if(sqlite3_prepare_v2(g_db, "SELECT SONG_PRODUCTION_YEAR IS NULL FROM SONG WHERE PATH=?1 LIMIT 1;",
                          -1, &st, NULL) != SQLITE_OK) return -1;
    sqlite3_bind_text(st, 1, path, -1, SQLITE_TRANSIENT);
    if(sqlite3_step(st) == SQLITE_ROW) isnull = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return isnull;
}
static void check_db_write(void){
    const char *p = tmp_path("write.flac");
    make_flac(p, "2003");
    sqlite3 *d = year_db_open();
    upsert_song(p, "write.flac");
    CHECK(!g_scan_err);
    CHECK(stored_year(p) == 2003);

    /* a later scan that reads NO year must keep the stored one (merge-update, never clobber with NULL) */
    make_flac(p, "");
    upsert_song(p, "write.flac");
    CHECK(!g_scan_err);
    CHECK(stored_year(p) == 2003);

    /* a new file with no year stores NULL, not a bogus 0 */
    const char *q = tmp_path("noyear.flac");
    make_flac(q, "");
    upsert_song(q, "noyear.flac");
    CHECK(!g_scan_err);
    CHECK(stored_null_year(q) == 1);

    sqlite3_exec(d, "COMMIT;", 0, 0, 0);
    sqlite3_finalize(g_ins);  g_ins = NULL;
    sqlite3_finalize(g_upd);  g_upd = NULL;
    sqlite3_finalize(g_seen); g_seen = NULL;
    sqlite3_finalize(g_cuechk); g_cuechk = NULL;
    sqlite3_finalize(g_protect); g_protect = NULL;
    sqlite3_close(d); g_db = NULL;
    remove(p); remove(q);
    remove("/tmp/diskos_year_tags.db");
}

int main(void){
    int y = 0;
    /* year_of itself: 4-digit runs only, never the first four of a longer number */
    CHECK(year_of("2005") == 2005);
    CHECK(year_of("2005-03-01") == 2005);
    CHECK(year_of("01/02/2005") == 2005);
    CHECK(year_of("12005") == 0);
    CHECK(year_of("0000") == 0);
    CHECK(year_of("") == 0);
    CHECK(year_of(NULL) == 0);

    const char *p;
    p = tmp_path("id3v24.mp3"); make_id3v24(p, "2005-03-01");
    CHECK(read_year(p, ".mp3", &y) == 1 && y == 2005); remove(p);

    p = tmp_path("id3v1.mp3"); make_id3v1(p, "1999");
    CHECK(read_year(p, ".mp3", &y) == 1 && y == 1999); remove(p);

    p = tmp_path("tags.flac"); make_flac(p, "2001");
    CHECK(read_year(p, ".flac", &y) == 1 && y == 2001); remove(p);

    p = tmp_path("tags.m4a"); make_m4a(p, "2010");
    CHECK(read_year(p, ".m4a", &y) == 1 && y == 2010); remove(p);

    p = tmp_path("tags.wav"); make_wav(p, "1997-01-01");
    CHECK(read_year(p, ".wav", &y) == 1 && y == 1997); remove(p);

    p = tmp_path("tags.ape"); make_ape(p, "1988");
    CHECK(read_year(p, ".ape", &y) == 1 && y == 1988); remove(p);

    check_db_write();

    if(fails){ fprintf(stderr, "%d check(s) failed\n", fails); return 1; }
    printf("scanner years: ok\n");
    return 0;
}
