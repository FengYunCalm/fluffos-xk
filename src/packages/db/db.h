#ifndef PACKAGES_DB_H
#define PACKAGES_DB_H

#include <cstdint>

struct array_t;

#ifdef USE_POSTGRES
#include <libpq-fe.h>
#endif

#ifdef USE_MYSQL
#define USE_OLD_FUNCTIONS
#include <mysql.h>
#undef USE_OLD_FUNCTIONS
#endif

#ifdef USE_SQLITE3
#include <sqlite3.h>
#endif

union dbconn_t {
#ifdef USE_POSTGRES
  struct tmp_postgres {
    PGconn* conn;
    PGresult* res;
  } postgres;
#endif
#ifdef USE_MYSQL
  struct tmp_mysql {
    char errormsg[256];
    MYSQL* handle;
    MYSQL_RES* results;
  } mysql;
#endif
#ifdef USE_SQLITE3
  struct tmp_sqlite3 {
    struct sqlite3* handle;
    // Result set of the last statement executed by db_exec: columns holds the
    // column names (db_fetch row 0), rows the materialised result rows. The
    // statement itself is finalised as soon as it has been stepped, so a query
    // runs exactly once.
    struct array_t* columns;
    struct array_t** rows;
    int nrows;
    char errormsg[256];
  } SQLite3;
#endif
};

/*
 * Structure so we can have a lookup table for the specific database
 */
struct db_defn_t {
  const char* name;
  int (*connect)(dbconn_t*, const char*, const char*, const char*, const char*);
  int (*close)(dbconn_t*);
  int (*execute)(dbconn_t*, const char*);
  array_t* (*fetch)(dbconn_t*, int);
  int (*commit)(dbconn_t*);
  int (*rollback)(dbconn_t*);
  void (*cleanup)(dbconn_t*);
  void (*status)(dbconn_t*, outbuffer_t*);
  char* (*error)(dbconn_t*);
};

#define DB_FLAG_EMPTY 0x1
#define DB_FLAG_READY 0x2

struct db_t {
  int flags;
  db_defn_t* type;
  uint64_t generation;
  union dbconn_t c;
};

void db_cleanup(void);
svalue_t* valid_database(const char* action, array_t* info);
// These helpers require the caller to hold the database mutex when async I/O
// is enabled. They make handle admission and worker execution use the same
// ready slot and generation.
db_t* find_db_conn(int handle);
bool db_capture_generation(int handle, uint64_t* generation);
bool db_generation_matches(int handle, uint64_t generation);

#ifdef PACKAGE_ASYNC
void db_lock_mutex();
void db_unlock_mutex();
#endif

void mark_db_conn();
#endif /* PACKAGES_DB_H */
