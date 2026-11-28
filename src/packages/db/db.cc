/******************************************************************************
 ****
 ****    Database package for the MudOS driver
 ****
 ****    History:
 ****        Sometime:
 ****            Descartes@Nightmare created and added mSQL support
 ****
 ****        Feb 1999:
 ****            Andrew@Nanvaent restructured to add MySQL support and a
 ****            framework for other databases to be added.
 ****
 ****        Jul 2000:
 ****            Andrew@Nanvaent's work included in the MudOS proper
 ****
 ****        Apr 2006:
 ****            Ajandurah@Demonslair added SQLite v3 support, defining
 ****            USE_SQLITE3 in local_options will enable it.
 ****
 ****        Feb 2009:
 ****            Ajandurah@Demonslair added SQLite v2 support, defining
 ****            USE_SQLITE2 in local_options will enable it.
 ****
 ****    Notes:
 ****      . This package has been restructured so that it can be compiled into
 ****        a driver without any database types defined so that you can write
 ****        stuff without necessarily having the database.
 ****
 ****      . No database type has been added that supports commit or rollback,
 ****        so these functions have not been fully implemented, particularly
 ****        with regard to error handling.
 ****
 ****      . Support for multiple database types is present, if obscure.  When
 ****        you have multiple types you should have DEFAULT_DB defined to be
 ****        the default one, and USE_MYSQL/USE_MSQL should be defined to be
 ****        numbers in the local_options file or equivalent, e.g.:
 ****            #define USE_MSQL 1
 ****            #define USE_MYSQL 2
 ****            #define DEFAULT_DB USE_MSQL
 ****
 ****        The value that you defined it to will be that expected when you
 ****        make a call to db_connect( ... ) as the fourth argument.  Without
 ****        the fourth argument, the value used will be that for DEFAULT_DB.
 ****
 ****      . Adding another database type should involve:
 ****        + picking your own define name
 ****        + editing db.h and adding an appropriate member to the dbconn_t
 ****          union
 ****        + adding a dbdefn_t definition for it in this file
 ****        + playing around with the code for deciding between databases in
 ****          f_db_connect()
 ****        + writing all the required interface functions as you've defined
 ****          for the dbdefn_t structure.  Minimum requirements would be
 ****          connect, close, fetch and execute and cleanup if you need to
 ****          cleanup memory allocated between searches.
 ****
 ****    TODO:
 ****      . Decent Error Message reporting
 ****      . Function for showing the current connections (incomplete)
 ****      . Standardise on return values (only db_exec is nonstandard)
 ****      . Documentation
 ****      . Add more databases
 ****
 ******************************************************************************/

#include "base/package_api.h"

#include <cstring>
#include <utility>

#include "packages/db/db.h"

#include "packages/core/file.h"
#include "packages/core/outbuf.h"

#ifdef PACKAGE_ASYNC
#include <pthread.h>
#endif

static int db_conn_alloc, db_conn_used;
static db_t* db_conn_list;

static db_t* find_db_slot(int);
db_t* find_db_conn(int);
static int create_db_conn();
static void free_db_conn(db_t*);

#ifdef PACKAGE_ASYNC
static pthread_mutex_t db_mutex = PTHREAD_MUTEX_INITIALIZER;

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void db_lock_mutex() {
  pthread_mutex_lock(&db_mutex);
}

void db_unlock_mutex() {
  pthread_mutex_unlock(&db_mutex);
}
#endif

#ifdef USE_MSQL
static int msql_connect(dbconn_t*, const char*, const char*, const char*, const char*);
static int msql_close(dbconn_t*);
static int msql_execute(dbconn_t*, const char*, const db_params_t*);
static array_t* msql_fetch(dbconn_t*, int);
static void msql_cleanup(dbconn_t*);
static char* msql_errormsg(dbconn_t*);

/* mSQL has no transactions and no statement parameters, so commit, rollback
 * and a bound parameter list are all unsupported here. */
static db_defn_t msql = {"mSQL", msql_connect, msql_close,   msql_execute, msql_fetch,
                         NULL,   NULL,         msql_cleanup, NULL,         msql_errormsg};
#endif

#ifdef USE_MYSQL
static int MySQL_connect(dbconn_t*, const char*, const char*, const char*, const char*);
static int MySQL_close(dbconn_t*);
static int MySQL_execute(dbconn_t*, const char*, const db_params_t*);
static array_t* MySQL_fetch(dbconn_t*, int);
static int MySQL_commit(dbconn_t*);
static int MySQL_rollback(dbconn_t*);
static void MySQL_cleanup(dbconn_t*);
static char* MySQL_errormsg(dbconn_t*);

static db_defn_t mysql = {"MySQL",     MySQL_connect, MySQL_close,    MySQL_execute,
                          MySQL_fetch, MySQL_commit,  MySQL_rollback, MySQL_cleanup,
                          nullptr,     MySQL_errormsg};
#endif

#ifdef USE_POSTGRES
static int Postgres_connect(dbconn_t*, const char*, const char*, const char*, const char*);
static int Postgres_close(dbconn_t*);
static int Postgres_execute(dbconn_t*, const char*, const db_params_t*);
static array_t* Postgres_fetch(dbconn_t*, int);
static int Postgres_commit(dbconn_t*);
static int Postgres_rollback(dbconn_t*);
static void Postgres_cleanup(dbconn_t*);
static char* Postgres_errormsg(dbconn_t*);

static db_defn_t postgres = {"Postgres",     Postgres_connect, Postgres_close,    Postgres_execute,
                             Postgres_fetch, Postgres_commit,  Postgres_rollback, Postgres_cleanup,
                             NULL,           Postgres_errormsg};
#endif

#ifdef USE_SQLITE3
static int SQLite3_connect(dbconn_t*, const char*, const char*, const char*, const char*);
static int SQLite3_close(dbconn_t*);
static int SQLite3_execute(dbconn_t*, const char*, const db_params_t*);
static array_t* SQLite3_fetch(dbconn_t*, int);
static int SQLite3_commit(dbconn_t*);
static int SQLite3_rollback(dbconn_t*);
static void SQLite3_cleanup(dbconn_t*);
static char* SQLite3_errormsg(dbconn_t*);

static db_defn_t SQLite3 = {"SQLite3",     SQLite3_connect, SQLite3_close,    SQLite3_execute,
                            SQLite3_fetch, SQLite3_commit,  SQLite3_rollback, SQLite3_cleanup,
                            NULL,          SQLite3_errormsg};
#endif

static db_defn_t no_db = {"None",  nullptr, nullptr, nullptr, nullptr,
                          nullptr, nullptr, nullptr, nullptr, nullptr};

/* valid_database
 *
 * Calls APPLY_VALID_DATABASE in the master object to provide some
 * security on which objects can tweak your database (we don't want
 * people doing "DELETE * FROM *" or equivalent for us)
 */
svalue_t* valid_database(const char* action, array_t* info) {
  svalue_t* ret;

  /*
   * Call valid_database(object ob, string action, mixed *info)
   *
   * Return: string - password for access
   *         int    - 1 for no password, accept, 0 deny
   */
  push_object(current_object);
  push_constant_string(action);
  push_refed_array(info);

  ret = apply_master_ob(APPLY_VALID_DATABASE, 3);
  if (ret && (ret == (svalue_t*)-1 ||
              (ret->type == T_STRING || (ret->type == T_NUMBER && ret->u.number)))) {
    return ret;
  }

  error("Database security violation attempted\n");
}

/* Copy an LPC parameter array into backend-neutral values. The copy is what the
 * backends see, so a worker thread executing a statement never reads a VM
 * value. Raises an error for an element that is not an int, float, string or
 * buffer. */
void db_params_from_array(array_t* list, db_params_t* out) {
  out->reserve(list->size);
  for (int i = 0; i < list->size; i++) {
    const svalue_t* value = &list->item[i];
    db_param_t param{};
    switch (value->type) {
      case T_NUMBER:
        param.kind = db_param_t::INTEGER;
        param.integer = value->u.number;
        break;
      case T_REAL:
        param.kind = db_param_t::REAL;
        param.real = static_cast<double>(value->u.real);
        break;
      case T_STRING:
        param.kind = db_param_t::TEXT;
        param.bytes.assign(value->u.string, SVALUE_STRLEN(value));
        break;
      case T_BUFFER:
        param.kind = db_param_t::BLOB;
        param.bytes.assign(reinterpret_cast<const char*>(value->u.buf->item), value->u.buf->size);
        break;
      default:
        error("db_exec: parameter %d must be an int, float, string or buffer\n", i + 1);
    }
    out->push_back(std::move(param));
  }
}

/* int db_close(int handle);
 *
 * Closes the connection to the database represented by the named handle
 *
 * Returns 1 on success, 0 on failure
 */
#ifdef F_DB_CLOSE
void f_db_close() {
  int ret = 0;
  db_t* db;

  valid_database("close", &the_null_array);

#ifdef PACKAGE_ASYNC
  db_lock_mutex();
#endif
  db = find_db_conn(sp->u.number);
  if (!db) {
#ifdef PACKAGE_ASYNC
    db_unlock_mutex();
#endif
    error("Attempt to close an invalid database handle\n");
  }
#ifdef PACKAGE_ASYNC
  DEFER {
    db_unlock_mutex();
  };
#endif

  /* Cleanup any memory structures left around */
  if (db->type->cleanup) {
    db->type->cleanup(&(db->c));
  }

  if (db->type->close) {
    ret = db->type->close(&(db->c));
  }

  /* Remove the entry from the linked list */
  free_db_conn(db);

  sp->u.number = ret;
}
#endif

/* int db_commit(int handle);
 *
 * Commits the last set of transactions to the database
 * NOTE: MSQL does not have transaction logic, so since
 * MSQL is the only thing supported now, this does nothing
 * I have put it in, however, so people can write properly
 * portable LPC code
 *
 * Returns 1 on success, 0 on failure
 */
#ifdef F_DB_COMMIT
void f_db_commit() {
  int ret = 0;
  db_t* db;

  valid_database("commit", &the_null_array);

#ifdef PACKAGE_ASYNC
  db_lock_mutex();
#endif
  db = find_db_conn(sp->u.number);
  if (!db) {
#ifdef PACKAGE_ASYNC
    db_unlock_mutex();
#endif
    error("Attempt to commit an invalid database handle\n");
  }
#ifdef PACKAGE_ASYNC
  DEFER {
    db_unlock_mutex();
  };
#endif

  if (db->type->commit) {
    ret = db->type->commit(&(db->c));
  }

  sp->u.number = ret;
}
#endif

/* int db_connect(string host, string database, string user, int type)
 *
 * Creates a database connection to the database named by the
 * second argument found on the host named by the first argument.
 * Note that this means you can connect to database servers running on
 * machines other than the one on which the mud is running.  It will
 * connect based on settings established at compile time for the
 * user id and password (if required).
 *
 * Returns a new database handle.
 */
#ifdef F_DB_CONNECT
void f_db_connect() {
  char* errormsg = nullptr;
  const char *user = "", *database = "", *host = "";
  db_t* db;
  array_t* info;
  svalue_t* mret;
  int handle, ret = 0, args = 0, type;

#ifdef DEFAULT_DB
  type = DEFAULT_DB;
#else
  type = 0;
#endif

  switch (st_num_arg) {
    case 4:
      type = (sp - (args++))->u.number;
      // fallthrough
    case 3:
      user = (sp - (args++))->u.string;
      // fallthrough
    case 2:
      database = (sp - (args++))->u.string;
      // fallthrough
    case 1:
      host = (sp - (args++))->u.string;
      break;
    default:
      // unreachable
      break;
  }

  info = allocate_empty_array(3);
  info->item[0].type = info->item[1].type = info->item[2].type = T_STRING;
  info->item[0].subtype = info->item[1].subtype = info->item[2].subtype = STRING_MALLOC;
  info->item[0].u.string = string_copy(database, "f_db_connect:1");
  if (*host) {
    info->item[1].u.string = string_copy(host, "f_db_connect:2");
  } else {
    info->item[1] = const0;
  }
  info->item[2].u.string = string_copy(user, "f_db_connect:3");

  mret = valid_database("connect", info);

  handle = create_db_conn();
  if (!handle) {
    pop_n_elems(args);
    push_number(0);
    return;
  }

  db_defn_t* defn = &no_db;
  switch (type) {
    default:
/* fallthrough */
#ifdef USE_MSQL
#if USE_MSQL - 0
    case USE_MSQL:
#endif
      defn = &msql;
      break;
#endif
#ifdef USE_MYSQL
#if USE_MYSQL - 0
    case USE_MYSQL:
#endif
      defn = &mysql;
      break;
#endif
#ifdef USE_SQLITE3
#if USE_SQLITE3 - 0
    case USE_SQLITE3:
#endif
      defn = &SQLite3;
      break;
#endif
#ifdef USE_POSTGRES
#if USE_POSTGRES - 0
    case USE_POSTGRES:
#endif
      defn = &postgres;
      break;
#endif
  }

  // Connect into a local slot copy: the backend's check_valid_path() runs a
  // master apply that may call db_connect() again and resize db_conn_list, so a
  // pointer into the table must not be held across the call.
  dbconn_t conn{};
  if (defn->connect) {
    ret =
        defn->connect(&conn, host, database, user,
                      (mret != (svalue_t*)-1 && mret->type == T_STRING ? mret->u.string : nullptr));
  }

  pop_n_elems(args);

#ifdef PACKAGE_ASYNC
  db_lock_mutex();
#endif
  // Re-resolve the handle; the table may have moved underneath us.
  db = find_db_slot(handle);
  if (!db) {
#ifdef PACKAGE_ASYNC
    db_unlock_mutex();
#endif
    if (defn->cleanup) {
      defn->cleanup(&conn);
    }
    if (defn->close) {
      defn->close(&conn);
    }
    push_number(0);
    return;
  }

  if (!ret) {
    if (defn->error) {
      errormsg = defn->error(&conn);
    }
    if (defn->cleanup) {
      defn->cleanup(&conn);
    }
    if (defn->close) {
      defn->close(&conn);
    }
    free_db_conn(db);
#ifdef PACKAGE_ASYNC
    db_unlock_mutex();
#endif
    if (errormsg) {
      push_malloced_string(errormsg);
    } else {
      push_number(0);
    }
    return;
  }

  db->type = defn;
  db->c = conn;
  db->flags |= DB_FLAG_READY;
#ifdef PACKAGE_ASYNC
  db_unlock_mutex();
#endif
  push_number(handle);
}
#endif

/* mixed db_exec(int handle, string sql, void | mixed *params)
 *
 * Executes the SQL statement passed for the named connection handle.
 * If data needs to be retrieved from this execution, it should be done
 * through db_fetch() after making the call to db_exec()
 *
 * The optional third argument binds values to the statement's '?' placeholders,
 * in order, so a caller can keep data out of the SQL text. Values are copied
 * off the array before the backend runs: int, float, string and buffer bind as
 * themselves, and any other type is an error. Omitting the argument (or
 * passing an empty array) runs the statement exactly as written, which is the
 * behaviour every existing caller relies on.
 *
 * Returns number of rows in result set on success, an error string on failure
 * NOTE: the number of rows on INSERT, UPDATE, and DELETE statements will
 * be zero since there is no result set.
 */
#ifdef F_DB_EXEC
void f_db_exec() {
  int ret = 0;
  db_t* db;
  array_t* info;
  /* Stack layout: handle, sql, params?. The count is taken before
   * valid_database() runs a master apply, which overwrites st_num_arg. */
  int const argc = st_num_arg;
  svalue_t* const sql_value = argc == 3 ? sp - 1 : sp;
  svalue_t* const handle_value = sp - (argc - 1);

  db_params_t params;
  if (argc == 3) {
    db_params_from_array(sp->u.arr, &params);
  }

  info = allocate_empty_array(1);
  info->item[0].type = T_STRING;
  info->item[0].subtype = STRING_MALLOC;
  info->item[0].u.string = string_copy(sql_value->u.string, "f_db_exec");
  valid_database("exec", info);

#ifdef PACKAGE_ASYNC
  db_lock_mutex();
#endif
  db = find_db_conn(handle_value->u.number);
  if (!db) {
#ifdef PACKAGE_ASYNC
    db_unlock_mutex();
#endif
    error("Attempt to exec on an invalid database handle\n");
  }
#ifdef PACKAGE_ASYNC
  DEFER {
    db_unlock_mutex();
  };
#endif

  if (db->type->cleanup) {
    db->type->cleanup(&(db->c));
  }

  if (db->type->execute) {
    ret = db->type->execute(&(db->c), sql_value->u.string, params.empty() ? nullptr : &params);
  }

  pop_n_elems(argc - 1);
  if (ret == -1) {
    if (db->type->error) {
      char* errormsg;

      errormsg = db->type->error(&(db->c));
      put_malloced_string(errormsg);
    } else {
      put_constant_string("Unknown error");
    }
  } else {
    sp->u.number = ret;
  }
}
#endif

/* array db_fetch(int db_handle, int row);
 *
 * Returns the result set from the last database transaction
 * performed through db_exec() on the db handle in question for the row
 * named.  For example, db_exec(10, "SELECT player_name from t_player") might
 * have returned two rows.  Typical code to extract that data might be:
 *     string *res;
 *     mixed rows;
 *     int dbconn, i;
 *
 *     dbconn = db_connect("nightmare.imaginary.com", "db_mud");
 *     if( dbconn < 1 ) return 0;
 *     rows = db_exec(dbconn, "SELECT player_name from t_player");
 *     if( !rows ) write("No rows returned.");
 *     else if( stringp(rows) ) write(rows);
 *     else for(i=1; i<=rows; i++) {
 *         res = db_fetch(dbconn, i);
 *         write(res[0]);
 *     }
 *     db_close(dbconn);
 *     return 1;
 *
 * Returns an array of columns from the named row on success.
 */
#ifdef F_DB_FETCH
void f_db_fetch() {
  db_t* db;
  array_t* ret;

  valid_database("fetch", &the_null_array);

#ifdef PACKAGE_ASYNC
  db_lock_mutex();
#endif
  db = find_db_conn((sp - 1)->u.number);
  if (!db) {
#ifdef PACKAGE_ASYNC
    db_unlock_mutex();
#endif
    error("Attempt to fetch from an invalid database handle\n");
  }
#ifdef PACKAGE_ASYNC
  DEFER {
    db_unlock_mutex();
  };
#endif

  if (db->type->fetch) {
    ret = db->type->fetch(&(db->c), sp->u.number);
  } else {
    ret = &the_null_array;
  }

  pop_stack();
  if (!ret) {
    if (db->type->error) {
      char* errormsg;

      errormsg = db->type->error(&(db->c));
      put_malloced_string(errormsg);
    } else {
      sp->u.number = 0;
    }
  } else {
    put_array(ret);
  }
}
#endif

/* int db_rollback(int handle)
 *
 * Rollsback all db_exec() calls back to the last db_commit() call for the
 * named connection handle.
 * NOTE: MSQL does not support rollbacks
 *
 * Returns 1 on success, 0 on failure
 */
#ifdef F_DB_ROLLBACK
void f_db_rollback() {
  int ret = 0;
  db_t* db;

  valid_database("rollback", &the_null_array);

#ifdef PACKAGE_ASYNC
  db_lock_mutex();
#endif
  db = find_db_conn(sp->u.number);
  if (!db) {
#ifdef PACKAGE_ASYNC
    db_unlock_mutex();
#endif
    error("Attempt to rollback an invalid database handle\n");
  }
#ifdef PACKAGE_ASYNC
  DEFER {
    db_unlock_mutex();
  };
#endif

  if (db->type->rollback) {
    ret = db->type->rollback(&(db->c));
  }

  if (ret > 0) {
    if (db->type->cleanup) {
      db->type->cleanup(&(db->c));
    }
  }

  sp->u.number = ret;
}
#endif

/* string db_status()
 *
 * Returns a string describing the database package's current status
 */
#ifdef F_DB_STATUS
void f_db_status() {
  int i;
  outbuffer_t out;

  outbuf_zero(&out);

#ifdef PACKAGE_ASYNC
  db_lock_mutex();
  DEFER {
    db_unlock_mutex();
  };
#endif
  for (i = 0; i < db_conn_alloc; i++) {
    if (db_conn_list[i].flags & DB_FLAG_EMPTY) {
      continue;
    }

    outbuf_addv(&out, "Handle: %d (%s)\n", i + 1, db_conn_list[i].type->name);
    if (db_conn_list[i].type->status != nullptr) {
      db_conn_list[i].type->status(&(db_conn_list[i].c), &out);
    }
  }

  outbuf_push(&out);
}
#endif

void db_cleanup() {
  int i;

#ifdef PACKAGE_ASYNC
  db_lock_mutex();
  DEFER {
    db_unlock_mutex();
  };
#endif
  for (i = 0; i < db_conn_alloc; i++) {
    if (!(db_conn_list[i].flags & DB_FLAG_EMPTY)) {
      if (db_conn_list[i].type->cleanup) {
        db_conn_list[i].type->cleanup(&(db_conn_list[i].c));
      }

      if (db_conn_list[i].type->close) {
        db_conn_list[i].type->close(&(db_conn_list[i].c));
      }

      free_db_conn(&db_conn_list[i]);
    }
  }
}

int create_db_conn() {
  int i;

#ifdef PACKAGE_ASYNC
  db_lock_mutex();
  DEFER {
    db_unlock_mutex();
  };
#endif

  /* allocate more slots if we need them */
  if (db_conn_alloc == db_conn_used) {
    i = db_conn_alloc;
    db_conn_alloc += 10;
    if (!db_conn_list) {
      db_conn_list = (db_t*)DCALLOC(db_conn_alloc, sizeof(db_t), TAG_DB, "create_db_conn");
    } else {
      db_conn_list = RESIZE(db_conn_list, db_conn_alloc, db_t, TAG_DB, "create_db_conn");
    }
    while (i < db_conn_alloc) {
      std::memset(&db_conn_list[i], 0, sizeof(db_conn_list[i]));
      db_conn_list[i++].flags = DB_FLAG_EMPTY;
    }
  }

  for (i = 0; i < db_conn_alloc; i++) {
    if (db_conn_list[i].flags & DB_FLAG_EMPTY) {
      if (db_conn_list[i].generation == UINT64_MAX) {
        continue;
      }
      db_conn_list[i].generation++;
      std::memset(&db_conn_list[i].c, 0, sizeof(db_conn_list[i].c));
      db_conn_list[i].flags = 0;
      db_conn_list[i].type = &no_db;
      db_conn_used++;
      return i + 1;
    }
  }

  return 0;
}

static db_t* find_db_slot(int handle) {
  if (handle < 1 || handle > db_conn_alloc || (db_conn_list[handle - 1].flags & DB_FLAG_EMPTY)) {
    return nullptr;
  }
  return &(db_conn_list[handle - 1]);
}

db_t* find_db_conn(int handle) {
  auto* db = find_db_slot(handle);
  if (!db || !(db->flags & DB_FLAG_READY)) {
    return nullptr;
  }
  return db;
}

bool db_capture_generation(int handle, uint64_t* generation) {
  auto* db = find_db_conn(handle);
  if (!db || !generation) {
    return false;
  }
  *generation = db->generation;
  return true;
}

bool db_generation_matches(int handle, uint64_t generation) {
  auto* db = find_db_conn(handle);
  return db && db->generation == generation;
}

void free_db_conn(db_t* db) {
  DEBUG_CHECK(db->flags & DB_FLAG_EMPTY, "Freeing DB connection that is already freed\n");
  DEBUG_CHECK(!db_conn_used, "Freeing DB connection when dbConnUsed == 0\n");
  db_conn_used--;
  db->flags = DB_FLAG_EMPTY;
  db->type = &no_db;
  std::memset(&db->c, 0, sizeof(db->c));
}

#ifdef DEBUGMALLOC_EXTENSIONS
void mark_db_conn() {
  auto* node = db_conn_list;
  if (node) {
    DO_MARK(node, TAG_DB);
  }
#ifdef USE_SQLITE3
  // A live SQLite3 connection owns its materialised result set outside the
  // allocation table, so every cached array needs an extra reference or
  // check_memory() reports it as orphaned.
  for (int i = 0; i < db_conn_alloc; i++) {
    if ((db_conn_list[i].flags & DB_FLAG_EMPTY) || db_conn_list[i].type != &SQLite3) {
      continue;
    }
    auto& sqlite = db_conn_list[i].c.SQLite3;
    if (sqlite.columns != nullptr) {
      sqlite.columns->extra_ref++;
    }
    if (sqlite.rows != nullptr) {
      DO_MARK(sqlite.rows, TAG_DB);
      for (int row = 0; row < sqlite.nrows; row++) {
        if (sqlite.rows[row] != nullptr) {
          sqlite.rows[row]->extra_ref++;
        }
      }
    }
  }
#endif
}
#endif

/*
 * MySQL support
 */
#ifdef USE_MYSQL
static void MySQL_cleanup(dbconn_t* c) {
  *(c->mysql.errormsg) = 0;
  if (c->mysql.results) {
    mysql_free_result(c->mysql.results);
    c->mysql.results = nullptr;
  }
}

static char* MySQL_errormsg(dbconn_t* c) {
  if (*(c->mysql.errormsg)) {
    return string_copy(c->mysql.errormsg, "MySQL_errormsg:1");
  }
  if (!c->mysql.handle) {
    return string_copy("MySQL connection is not initialized", "MySQL_errormsg:2");
  }

  const char* message = mysql_error(c->mysql.handle);
  return string_copy(message ? message : "MySQL error", "MySQL_errormsg:3");
}

static int MySQL_close(dbconn_t* c) {
  if (c->mysql.results) {
    mysql_free_result(c->mysql.results);
    c->mysql.results = nullptr;
  }
  if (c->mysql.handle) {
    mysql_close(c->mysql.handle);
    FREE(c->mysql.handle);
    c->mysql.handle = nullptr;
  }

  return 1;
}

/* Render one bound value as a quoted SQL literal. Escaping goes through
 * mysql_real_escape_string(), which honours the connection's charset, so the
 * value can never end the quotes it is placed in. Blobs use a hex literal,
 * which needs no charset at all. Returns false when the value does not fit.
 */
static bool MySQL_quote_value(MYSQL* handle, const db_param_t& param, std::string* out) {
  switch (param.kind) {
    case db_param_t::INTEGER:
      *out = std::to_string(param.integer);
      return true;
    case db_param_t::REAL: {
      char buff[64];
      snprintf(buff, sizeof(buff), "%.17g", param.real);
      *out = buff;
      return true;
    }
    case db_param_t::BLOB: {
      static const char kHex[] = "0123456789abcdef";
      out->assign("X'");
      for (unsigned char byte : param.bytes) {
        out->push_back(kHex[byte >> 4]);
        out->push_back(kHex[byte & 0x0f]);
      }
      out->push_back('\'');
      return true;
    }
    case db_param_t::TEXT: {
      out->assign(1, '\'');
      out->resize(1 + param.bytes.size() * 2 + 2);
      unsigned long const escaped = mysql_real_escape_string(
          handle, &(*out)[1], param.bytes.data(), static_cast<unsigned long>(param.bytes.size()));
      out->resize(1 + escaped);
      out->push_back('\'');
      return true;
    }
  }
  return false;
}

/* MySQL_execute with a parameter list: each '?' outside a string literal,
 * quoted identifier or comment is replaced by its value's literal, because a
 * prepared statement would give the result set its own fetch path. A count
 * mismatch is refused rather than running the statement with '?' left in it. */
static int MySQL_execute_with_params(dbconn_t* c, const char* s, const db_params_t* params) {
  std::string statement;
  statement.reserve(std::strlen(s) + 32);
  size_t used = 0;
  const char* p = s;

  while (*p != '\0') {
    /* Copy a quoted run verbatim: a '?' inside a literal, a quoted identifier
     * or a comment is data, not a placeholder. */
    if (*p == '\'' || *p == '"' || *p == '`') {
      char const quote = *p;
      statement.push_back(*p++);
      while (*p != '\0') {
        if (*p == '\\' && p[1] != '\0') {
          statement.push_back(*p++);
          statement.push_back(*p++);
          continue;
        }
        char const ch = *p++;
        statement.push_back(ch);
        if (ch == quote) {
          break;
        }
      }
      continue;
    }
    if ((*p == '-' && p[1] == '-') || *p == '#') {
      while (*p != '\0') {
        statement.push_back(*p++);
      }
      break;
    }
    if (*p == '/' && p[1] == '*') {
      const char* end = std::strstr(p + 2, "*/");
      if (end == nullptr) {
        snprintf(c->mysql.errormsg, sizeof(c->mysql.errormsg), "unterminated comment in statement");
        return -1;
      }
      statement.append(p, end + 2 - p);
      p = end + 2;
      continue;
    }
    if (*p != '?') {
      statement.push_back(*p++);
      continue;
    }
    if (used >= params->size()) {
      snprintf(c->mysql.errormsg, sizeof(c->mysql.errormsg),
               "statement has more placeholders than the %zu given values", params->size());
      return -1;
    }
    std::string literal;
    if (!MySQL_quote_value(c->mysql.handle, (*params)[used], &literal)) {
      snprintf(c->mysql.errormsg, sizeof(c->mysql.errormsg), "value %zu could not be quoted",
               used + 1);
      return -1;
    }
    used++;
    statement += literal;
    p++;
  }

  if (used != params->size()) {
    snprintf(c->mysql.errormsg, sizeof(c->mysql.errormsg),
             "statement has %zu placeholders but %zu values were given", used, params->size());
    return -1;
  }

  return MySQL_execute(c, statement.c_str(), nullptr);
}

static int MySQL_execute(dbconn_t* c, const char* s, const db_params_t* params) {
  if (params != nullptr) {
    return MySQL_execute_with_params(c, s, params);
  }
  if (!mysql_query(c->mysql.handle, s)) {
    c->mysql.results = mysql_store_result(c->mysql.handle);
    if (c->mysql.results) {
      return mysql_num_rows(c->mysql.results);
    }

    /* Queries returning no input can return a NULL handle */
    if (!mysql_errno(c->mysql.handle)) {
      return 0;
    }
  }

  return -1;
}

static int MySQL_commit(dbconn_t* c) {
  return mysql_commit(c->mysql.handle) == 0 ? 1 : 0;
}

static int MySQL_rollback(dbconn_t* c) {
  return mysql_rollback(c->mysql.handle) == 0 ? 1 : 0;
}

static array_t* MySQL_fetch(dbconn_t* c, int row) {
  array_t* v;
  MYSQL_ROW target_row;
  unsigned int i, num_fields;

  if (!c->mysql.results) {
    return &the_null_array;
  }
  if (row < 0 || row > mysql_num_rows(c->mysql.results)) {
    return &the_null_array;
  }

  num_fields = mysql_num_fields(c->mysql.results);
  if (num_fields < 1) {
    return &the_null_array;
  }

  // #1247 DB-1: per-field byte lengths of the current row; field->max_length
  // is the column-wide maximum across all rows, so using it to size/copy a
  // BLOB over-reads any row whose value is shorter than that maximum.
  unsigned long* target_lengths = nullptr;
  if (row > 0) {
    mysql_data_seek(c->mysql.results, row - 1);
    target_row = mysql_fetch_row(c->mysql.results);
    if (!target_row) {
      return &the_null_array;
    }
    target_lengths = mysql_fetch_lengths(c->mysql.results);
  }

  v = allocate_empty_array(num_fields);
  for (i = 0; i < num_fields; i++) {
    MYSQL_FIELD* field;

    field = mysql_fetch_field(c->mysql.results);

    if (row == 0) {
      if (field == (MYSQL_FIELD*)nullptr) {
        v->item[i] = const0u;
      } else {
        v->item[i].type = T_STRING;
        v->item[i].subtype = STRING_MALLOC;
        v->item[i].u.string = string_copy(field->name, "f_db_fetch");
      }
      continue;
    }

    if (!field || !target_row[i]) {
      v->item[i] = const0u;
    } else {
      switch (field->type) {
        case FIELD_TYPE_TINY:
        case FIELD_TYPE_SHORT:
        case FIELD_TYPE_DECIMAL:
        case FIELD_TYPE_NEWDECIMAL:
        case FIELD_TYPE_LONG:
        case FIELD_TYPE_INT24:
        case FIELD_TYPE_LONGLONG:
          v->item[i].type = T_NUMBER;
          v->item[i].subtype = 0;
          v->item[i].u.number = strtoull(target_row[i], nullptr, 10);
          break;

        case FIELD_TYPE_FLOAT:
        case FIELD_TYPE_DOUBLE:
          v->item[i].type = T_REAL;
          v->item[i].u.real = strtod(target_row[i], nullptr);
          break;

        case FIELD_TYPE_TINY_BLOB:
        case FIELD_TYPE_MEDIUM_BLOB:
        case FIELD_TYPE_LONG_BLOB:
        case FIELD_TYPE_BLOB:
        case FIELD_TYPE_STRING:
        case FIELD_TYPE_VAR_STRING:
          if (field->flags & BINARY_FLAG) {
            // #1247 DB-2: use this row's actual field length, not the
            // column-wide max.
            unsigned long const blen = target_lengths ? target_lengths[i] : 0;
            v->item[i].type = T_BUFFER;
            v->item[i].u.buf = allocate_buffer(blen);
            write_buffer(v->item[i].u.buf, 0, target_row[i], blen);
          } else {
            v->item[i].type = T_STRING;
            if (target_row[i]) {
              v->item[i].subtype = STRING_MALLOC;
              v->item[i].u.string = string_copy(target_row[i], "MySQL_fetch");
            } else {
              v->item[i].subtype = STRING_CONSTANT;
              v->item[i].u.string = "";
            }
          }
          break;

        case FIELD_TYPE_TIMESTAMP:
        case FIELD_TYPE_DATE:
        case FIELD_TYPE_NEWDATE:
        case FIELD_TYPE_DATETIME:
        case FIELD_TYPE_TIME:
        case FIELD_TYPE_YEAR:
          /* Date/time columns come back in their string representation;
           * they used to fall through to default and fetch as 0. */
          v->item[i].type = T_STRING;
          v->item[i].subtype = STRING_MALLOC;
          v->item[i].u.string = string_copy(target_row[i], "MySQL_fetch");
          break;

        default:
          v->item[i] = const0u;
          break;
      }
    }
  }

  mysql_field_seek(c->mysql.results, 0);
  return v;
}

static int MySQL_connect(dbconn_t* c, const char* host, const char* database, const char* username,
                         const char* password) {
  int ret;
  MYSQL* allocated;
  MYSQL* initialized;

  *(c->mysql.errormsg) = 0;
  c->mysql.handle = nullptr;
  c->mysql.results = nullptr;
  allocated = (MYSQL*)DMALLOC(sizeof(MYSQL), TAG_DB, "MySQL_connect");
  if (!allocated) {
    strncpy(c->mysql.errormsg, "mysql allocation failed", sizeof(c->mysql.errormsg));
    c->mysql.errormsg[sizeof(c->mysql.errormsg) - 1] = 0;
    return 0;
  }

  initialized = mysql_init(allocated);
  if (!initialized) {
    strncpy(c->mysql.errormsg, "mysql_init failed", sizeof(c->mysql.errormsg));
    c->mysql.errormsg[sizeof(c->mysql.errormsg) - 1] = 0;
    FREE(allocated);
    return 0;
  }

  c->mysql.handle = initialized;
  c->mysql.handle =
      mysql_real_connect(c->mysql.handle, host, username, password, database, 0, nullptr, 0);
  // c->mysql.handle = mysql_connect(initialized, host, username, password);
  if (!c->mysql.handle) {
    const char* message = mysql_error(initialized);
    strncpy(c->mysql.errormsg, message ? message : "mysql_real_connect failed",
            sizeof(c->mysql.errormsg));
    c->mysql.errormsg[sizeof(c->mysql.errormsg) - 1] = 0;
    c->mysql.handle = initialized;
    return 0;
  }

  ret = mysql_select_db(c->mysql.handle, database);
  if (ret) {
    const char* message = mysql_error(c->mysql.handle);
    strncpy(c->mysql.errormsg, message ? message : "mysql_select_db failed",
            sizeof(c->mysql.errormsg));
    c->mysql.errormsg[sizeof(c->mysql.errormsg) - 1] = 0;
    return 0;
  }

  return 1;
}
#endif

/*
 * mSQL support
 */
#ifdef USE_MSQL
static void msql_cleanup(dbconn_t* c) {
  if (c->msql.result_set) {
    msqlFreeResult(c->msql.result_set);
    c->msql.result_set = 0;
  }
}

static int msql_close(dbconn_t* c) {
  if (c->msql.handle > 0) {
    msqlClose(c->msql.handle);
  }
  c->msql.handle = -1;

  return 1;
}

static int msql_execute(dbconn_t* c, const char* s, const db_params_t* params) {
  if (params != nullptr) {
    /* mSQL has no way to bind a value to a placeholder. */
    return -1;
  }
  if (msqlQuery(c->msql.handle, s) != -1) {
    c->msql.result_set = msqlStoreResult();
    if (!c->msql.result_set) {
      /* Query was an UPDATE or INSERT or DELETE */
      return 0;
    }
    return msqlNumRows(c->msql.result_set);
  }

  return -1;
}

static array_t* msql_fetch(dbconn_t* c, int row) {
  int i, num_fields;
  m_row this_row;
  array_t* v;

  if (!c->msql.result_set) {
    return &the_null_array;
  }
  if (row < 1 || row > msqlNumRows(c->msql.result_set)) {
    return &the_null_array;
  }

  num_fields = msqlNumFields(c->msql.result_set);
  if (num_fields < 1) {
    return &the_null_array;
  }

  msqlDataSeek(c->msql.result_set, row - 1);
  this_row = msqlFetchRow(c->msql.result_set);
  if (!this_row) {
    return &the_null_array;
  }

  v = allocate_empty_array(num_fields);
  for (i = 0; i < num_fields; i++) {
    m_field* field;

    field = msqlFetchField(c->msql.result_set);
    if (!field || !this_row[i]) {
      v->item[i] = const0u;
    } else {
      switch (field->type) {
        case INT_TYPE:
        case UINT_TYPE:
          v->item[i].type = T_NUMBER;
          v->item[i].u.number = atoi(this_row[i]);
          break;

        case REAL_TYPE:
        case MONEY_TYPE:
          v->item[i].type = T_REAL;
          v->item[i].u.real = atof(this_row[i]);
          break;

        case CHAR_TYPE:
        case TEXT_TYPE:
        case DATE_TYPE:
        case TIME_TYPE:
          v->item[i].type = T_STRING;
          v->item[i].subtype = STRING_MALLOC;
          v->item[i].u.string = string_copy(this_row[i], "msql_fetch");
          break;

        default:
          v->item[i] = const0u;
          break;
      }
    }
  }

  msqlFieldSeek(c->msql.result_set, 0);
  return v;
}

static int msql_connect(dbconn_t* c, char* host, char* database, char* username, char* password) {
  c->msql.handle = msqlConnect(host);
  if (c->msql.handle < 1) {
    return 0;
  }

  if (msqlSelectDB(c->msql.handle, database) == -1) {
    msqlClose(c->msql.handle);
    c->msql.handle = -1;
    return 0;
  }

  c->msql.result_set = 0;
  return 1;
}

static char* msql_errormsg(dbconn_t* c) {
  return string_copy(msqlErrMsg, "msql_errormsg");
}
#endif

/*
 * SQLite v3 support
 * ajandurah@demonslair (Mark Lyndoe)
 */
#ifdef USE_SQLITE3
static int SQLite3_connect(dbconn_t* c, const char* host, const char* database,
                           const char* username, const char* password) {
  c->SQLite3.handle = nullptr;
  c->SQLite3.columns = nullptr;
  c->SQLite3.rows = nullptr;
  c->SQLite3.nrows = 0;
  c->SQLite3.errormsg[0] = 0;

  // An empty or denied path used to reach sqlite3_open(nullptr), which opens a
  // private temporary database and reports success, bypassing the permission
  // check entirely.
  const char* filename =
      database ? check_valid_path(database, master_ob, "sqlite3_connect", 1) : nullptr;
  if (!filename || !*filename) {
    strncpy(c->SQLite3.errormsg, "sqlite3_connect: database path is not permitted",
            sizeof(c->SQLite3.errormsg) - 1);
    c->SQLite3.errormsg[sizeof(c->SQLite3.errormsg) - 1] = 0;
    return 0;
  }

  if (sqlite3_open(filename, &c->SQLite3.handle)) {
    if (c->SQLite3.handle) {
      const char* message = sqlite3_errmsg(c->SQLite3.handle);
      strncpy(c->SQLite3.errormsg, message ? message : "sqlite3_open failed",
              sizeof(c->SQLite3.errormsg) - 1);
      sqlite3_close(c->SQLite3.handle);
      c->SQLite3.handle = nullptr;
    } else {
      strncpy(c->SQLite3.errormsg, "sqlite3_open failed", sizeof(c->SQLite3.errormsg) - 1);
    }
    c->SQLite3.errormsg[sizeof(c->SQLite3.errormsg) - 1] = 0;
    return 0;
  }

  /* A contended writer waits instead of failing at once: on a busy database a
   * statement would otherwise return SQLITE_BUSY to LPC code that never asked
   * for it. */
  sqlite3_busy_timeout(c->SQLite3.handle, 5000);

  return 1;
}

static void SQLite3_release_result(dbconn_t* c) {
  if (c->SQLite3.columns) {
    free_array(c->SQLite3.columns);
    c->SQLite3.columns = nullptr;
  }
  if (c->SQLite3.rows) {
    for (int i = 0; i < c->SQLite3.nrows; i++) {
      free_array(c->SQLite3.rows[i]);
    }
    FREE(c->SQLite3.rows);
    c->SQLite3.rows = nullptr;
  }
  c->SQLite3.nrows = 0;
}

static int SQLite3_close(dbconn_t* c) {
  SQLite3_release_result(c);

  if (c->SQLite3.handle) {
    sqlite3_close(c->SQLite3.handle);
    c->SQLite3.handle = nullptr;
  }
  return 1;
}

static void SQLite3_cleanup(dbconn_t* c) {
  SQLite3_release_result(c);
}

/* Bind one statement's '?' placeholders in order. A count mismatch is refused:
 * SQLite reads an unbound placeholder as NULL, so a forgotten value would
 * silently match nothing instead of failing. */
static int SQLite3_bind(dbconn_t* c, sqlite3_stmt* stmt, const db_params_t* params) {
  int const expected = sqlite3_bind_parameter_count(stmt);
  if (expected != static_cast<int>(params->size())) {
    snprintf(c->SQLite3.errormsg, sizeof(c->SQLite3.errormsg),
             "statement expects %d parameters, %zu given", expected, params->size());
    return -1;
  }
  for (size_t i = 0; i < params->size(); i++) {
    const db_param_t& param = (*params)[i];
    int const index = static_cast<int>(i) + 1;
    int rc = SQLITE_OK;
    switch (param.kind) {
      case db_param_t::INTEGER:
        rc = sqlite3_bind_int64(stmt, index, param.integer);
        break;
      case db_param_t::REAL:
        rc = sqlite3_bind_double(stmt, index, param.real);
        break;
      case db_param_t::TEXT:
        rc = sqlite3_bind_text(stmt, index, param.bytes.c_str(),
                               static_cast<int>(param.bytes.size()), SQLITE_TRANSIENT);
        break;
      case db_param_t::BLOB:
        rc = sqlite3_bind_blob(stmt, index, param.bytes.data(),
                               static_cast<int>(param.bytes.size()), SQLITE_TRANSIENT);
        break;
    }
    if (rc != SQLITE_OK) {
      snprintf(c->SQLite3.errormsg, sizeof(c->SQLite3.errormsg),
               "sqlite3_bind failed for parameter %zu: %s", i + 1,
               sqlite3_errmsg(c->SQLite3.handle));
      return -1;
    }
  }
  return 0;
}

/* COMMIT, ROLLBACK and the like: an ordinary statement with no result set. */
static int SQLite3_command(dbconn_t* c, const char* sql) {
  char* message = nullptr;
  if (sqlite3_exec(c->SQLite3.handle, sql, nullptr, nullptr, &message) != SQLITE_OK) {
    snprintf(c->SQLite3.errormsg, sizeof(c->SQLite3.errormsg), "%s",
             message ? message : "sqlite3 command failed");
    sqlite3_free(message);
    return 0;
  }
  return 1;
}

static int SQLite3_commit(dbconn_t* c) {
  return SQLite3_command(c, "COMMIT");
}

static int SQLite3_rollback(dbconn_t* c) {
  return SQLite3_command(c, "ROLLBACK");
}

// Materialise one result row of `stmt`.
static array_t* SQLite3_read_row(sqlite3_stmt* stmt) {
  const int cols = sqlite3_column_count(stmt);
  array_t* row = allocate_empty_array(cols);
  for (int i = 0; i < cols; i++) {
    switch (sqlite3_column_type(stmt, i)) {
      case SQLITE_INTEGER:
        row->item[i].type = T_NUMBER;
        row->item[i].u.number = sqlite3_column_int64(stmt, i);
        break;
      case SQLITE_FLOAT:
        row->item[i].type = T_REAL;
        row->item[i].u.real = sqlite3_column_double(stmt, i);
        break;
      case SQLITE3_TEXT:
        row->item[i].type = T_STRING;
        row->item[i].subtype = STRING_MALLOC;
        row->item[i].u.string = string_copy((char*)sqlite3_column_text(stmt, i), "SQLite3_fetch");
        break;
      case SQLITE_BLOB: {
        const int length = sqlite3_column_bytes(stmt, i);
        row->item[i].type = T_BUFFER;
        row->item[i].u.buf = allocate_buffer(length);
        write_buffer(row->item[i].u.buf, 0, (char*)sqlite3_column_blob(stmt, i), length);
        break;
      }
      default:
        row->item[i] = const0u;
        break;
    }
  }
  return row;
}

static int SQLite3_execute(dbconn_t* c, const char* s, const db_params_t* params) {
  SQLite3_release_result(c);
  if (*(c->SQLite3.errormsg)) {
    c->SQLite3.errormsg[0] = 0;
  }

  const char* tail = s;
  int last_row_count = 0;
  bool params_bound = false;

  for (;;) {
    sqlite3_stmt* stmt = nullptr;
    const char* next = nullptr;
    const int prepare_res = sqlite3_prepare_v2(c->SQLite3.handle, tail, -1, &stmt, &next);
    if (prepare_res != SQLITE_OK) {
      strncpy(c->SQLite3.errormsg, sqlite3_errmsg(c->SQLite3.handle),
              sizeof(c->SQLite3.errormsg) - 1);
      c->SQLite3.errormsg[sizeof(c->SQLite3.errormsg) - 1] = 0;
      if (stmt) {
        sqlite3_finalize(stmt);
      }
      return -1;
    }
    if (stmt == nullptr) {
      // Trailing whitespace or comments only: nothing left to execute.
      break;
    }

    if (params != nullptr) {
      if (params_bound) {
        snprintf(c->SQLite3.errormsg, sizeof(c->SQLite3.errormsg),
                 "parameters bind one statement, but the SQL holds more than one");
        sqlite3_finalize(stmt);
        return -1;
      }
      if (SQLite3_bind(c, stmt, params) != 0) {
        sqlite3_finalize(stmt);
        return -1;
      }
      params_bound = true;
    }

    // The statement is stepped exactly once; the rows are cached so a later
    // db_fetch() never re-runs the query.
    SQLite3_release_result(c);
    array_t* columns = nullptr;
    const int cols = sqlite3_column_count(stmt);
    if (cols > 0) {
      columns = allocate_empty_array(cols);
      for (int i = 0; i < cols; i++) {
        columns->item[i].type = T_STRING;
        columns->item[i].subtype = STRING_MALLOC;
        columns->item[i].u.string =
            string_copy((char*)sqlite3_column_name(stmt, i), "SQLite3_execute");
      }
    }

    int capacity = 0;
    array_t** rows = nullptr;
    int row_count = 0;
    int rc = SQLITE_ROW;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
      if (row_count == capacity) {
        capacity = capacity ? capacity * 2 : 32;
        // debugrealloc() cannot grow a null pointer, so allocate the first block.
        rows = rows ? reinterpret_cast<array_t**>(
                          RESIZE(rows, capacity, array_t*, TAG_DB, "SQLite3_execute: rows"))
                    : reinterpret_cast<array_t**>(
                          DCALLOC(capacity, sizeof(array_t*), TAG_DB, "SQLite3_execute: rows"));
      }
      rows[row_count++] = SQLite3_read_row(stmt);
    }
    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE) {
      strncpy(c->SQLite3.errormsg, sqlite3_errmsg(c->SQLite3.handle),
              sizeof(c->SQLite3.errormsg) - 1);
      c->SQLite3.errormsg[sizeof(c->SQLite3.errormsg) - 1] = 0;
      for (int i = 0; i < row_count; i++) {
        free_array(rows[i]);
      }
      if (rows) {
        FREE(rows);
      }
      if (columns) {
        free_array(columns);
      }
      return -1;
    }

    c->SQLite3.columns = columns;
    c->SQLite3.rows = rows;
    c->SQLite3.nrows = row_count;
    last_row_count = row_count;

    tail = next;
    if (!tail || !*tail) {
      break;
    }
  }

  return last_row_count;
}

static array_t* SQLite3_fetch(dbconn_t* c, int row) {
  if (row < 0 || row > c->SQLite3.nrows) {
    return &the_null_array;
  }
  if (row == 0) {
    if (!c->SQLite3.columns) {
      return &the_null_array;
    }
    c->SQLite3.columns->ref++;
    return c->SQLite3.columns;
  }
  c->SQLite3.rows[row - 1]->ref++;
  return c->SQLite3.rows[row - 1];
}

static char* SQLite3_errormsg(dbconn_t* c) {
  if (*(c->SQLite3.errormsg)) {
    return string_copy((char*)c->SQLite3.errormsg, "SQLite3_errormsg:1");
  }
  if (!c->SQLite3.handle) {
    return string_copy("SQLite3 connection is not initialized", "SQLite3_errormsg:2");
  }

  const char* message = sqlite3_errmsg(c->SQLite3.handle);
  return string_copy(message ? message : "SQLite3 error", "SQLite3_errormsg:3");
}
#endif
/*
 * Postgres support
 */
#ifdef USE_POSTGRES
static void Postgres_cleanup(dbconn_t* c) {
  if (c->postgres.res) {
    PQclear(c->postgres.res);
    c->postgres.res = nullptr;
  }
}

static char* Postgres_errormsg(dbconn_t* c) {
  if (c->postgres.errormsg[0] != '\0') {
    return string_copy(c->postgres.errormsg, "postgresql_errormsg:0");
  }
  if (!c->postgres.conn) {
    return string_copy("Postgres connection is not initialized", "postgresql_errormsg:1");
  }

  const char* message = PQerrorMessage(c->postgres.conn);
  return string_copy(message ? message : "Postgres error", "postgresql_errormsg:2");
}

static int Postgres_close(dbconn_t* c) {
  if (c->postgres.res) {
    PQclear(c->postgres.res);
    c->postgres.res = nullptr;
  }
  if (c->postgres.conn) {
    PQfinish(c->postgres.conn);
    c->postgres.conn = nullptr;
  }
  return 1;
}

/* Translate portable '?' placeholders outside quotes and SQL comments into
 * PostgreSQL's positional '$1', '$2', ... markers, validating that the count
 * matches `expected`. Returns false and populates `errormsg` on mismatch or an
 * unterminated block comment. */
static bool Postgres_translate_placeholders(const char* sql, size_t expected, std::string* out,
                                            char* errormsg, size_t errormsg_size) {
  out->clear();
  out->reserve(std::strlen(sql) + expected * 3 + 16);
  size_t count = 0;
  const char* p = sql;

  while (*p != '\0') {
    if (*p == '\'' || *p == '"') {
      const char quote = *p;
      out->push_back(*p++);
      while (*p != '\0') {
        if (*p == quote && p[1] == quote) {
          out->push_back(*p++);
          out->push_back(*p++);
          continue;
        }
        const char ch = *p++;
        out->push_back(ch);
        if (ch == quote) {
          break;
        }
      }
      continue;
    }
    if (*p == '-' && p[1] == '-') {
      while (*p != '\0' && *p != '\n') {
        out->push_back(*p++);
      }
      continue;
    }
    if (*p == '/' && p[1] == '*') {
      const char* end = std::strstr(p + 2, "*/");
      if (end == nullptr) {
        snprintf(errormsg, errormsg_size, "unterminated comment in statement");
        return false;
      }
      out->append(p, end + 2 - p);
      p = end + 2;
      continue;
    }
    if (*p == '?') {
      count++;
      out->push_back('$');
      *out += std::to_string(count);
      p++;
      continue;
    }
    out->push_back(*p++);
  }

  if (count != expected) {
    snprintf(errormsg, errormsg_size, "statement has %zu placeholders but %zu values were given",
             count, expected);
    return false;
  }
  return true;
}

static int Postgres_execute(dbconn_t* c, const char* s, const db_params_t* params) {
  c->postgres.errormsg[0] = '\0';
  if (params != nullptr) {
    /* Translate portable '?' placeholders into PostgreSQL '$1', '$2', ...
     * markers before calling PQexecParams(). Values travel in their natural
     * format: a number as its decimal text, a string as text, and a buffer as
     * binary. */
    std::string translated;
    if (!Postgres_translate_placeholders(s, params->size(), &translated, c->postgres.errormsg,
                                         sizeof(c->postgres.errormsg))) {
      return -1;
    }
    std::vector<const char*> values(params->size());
    std::vector<int> lengths(params->size(), 0);
    std::vector<int> formats(params->size(), 0);
    std::vector<std::string> texts(params->size());
    for (size_t i = 0; i < params->size(); i++) {
      const db_param_t& param = (*params)[i];
      switch (param.kind) {
        case db_param_t::INTEGER:
          texts[i] = std::to_string(param.integer);
          values[i] = texts[i].c_str();
          break;
        case db_param_t::REAL: {
          char buff[64];
          snprintf(buff, sizeof(buff), "%.17g", param.real);
          texts[i] = buff;
          values[i] = texts[i].c_str();
          break;
        }
        case db_param_t::TEXT:
          values[i] = param.bytes.c_str();
          lengths[i] = static_cast<int>(param.bytes.size());
          break;
        case db_param_t::BLOB:
          values[i] = param.bytes.empty() ? "" : param.bytes.data();
          lengths[i] = static_cast<int>(param.bytes.size());
          formats[i] = 1;
          break;
      }
    }
    c->postgres.res =
        PQexecParams(c->postgres.conn, translated.c_str(), static_cast<int>(params->size()),
                     nullptr, values.data(), lengths.data(), formats.data(), 0);
  } else {
    c->postgres.res = PQexec(c->postgres.conn, s);
  }
  if (!c->postgres.res) {
    return -1;
  }

  const ExecStatusType status = PQresultStatus(c->postgres.res);
  if (status == PGRES_TUPLES_OK) {
    return PQntuples(c->postgres.res);
  }

  if (status == PGRES_COMMAND_OK) {
    return 0;
  }

  debug_message("FT: Query failed: \"%s\"\n", PQresultErrorMessage(c->postgres.res));
  return -1;
}

/* COMMIT and ROLLBACK are ordinary commands; the result only has to report
 * whether the server accepted them. */
static int Postgres_end_transaction(dbconn_t* c, const char* command) {
  Postgres_cleanup(c);
  c->postgres.res = PQexec(c->postgres.conn, command);
  if (!c->postgres.res) {
    return 0;
  }
  return PQresultStatus(c->postgres.res) == PGRES_COMMAND_OK ? 1 : 0;
}

static int Postgres_commit(dbconn_t* c) {
  return Postgres_end_transaction(c, "COMMIT");
}

static int Postgres_rollback(dbconn_t* c) {
  return Postgres_end_transaction(c, "ROLLBACK");
}

static int Postgres_connect(dbconn_t* c, const char* host, const char* database,
                            const char* username, const char* password) {
  const char* keywords[] = {"host", "dbname", "user", "password", nullptr};
  const char* values[] = {host, database, username, password, nullptr};

  c->postgres.errormsg[0] = '\0';
  c->postgres.conn = nullptr;
  c->postgres.res = nullptr;
  c->postgres.conn = PQconnectdbParams(keywords, values, 0);
  if (!c->postgres.conn) {
    return 0;
  }

  return PQstatus(c->postgres.conn) == CONNECTION_OK;
}

static array_t* Postgres_fetch(dbconn_t* c, int row) {
  array_t* v;
  unsigned int i, num_fields;

  if (!c->postgres.res) {
    return &the_null_array;
  }

  num_fields = PQnfields(c->postgres.res);

  // row == -1 asks for the column names; data rows are 0-based, so the highest
  // valid row index is PQntuples() - 1.
  if (row < -1 || row >= PQntuples(c->postgres.res)) {
    return &the_null_array;
  }

  if (num_fields < 1) {
    return &the_null_array;
  }

  v = allocate_empty_array(num_fields);
  for (i = 0; i < num_fields; i++) {
    if (row == -1) {
      v->item[i].type = T_STRING;
      v->item[i].subtype = STRING_MALLOC;
      v->item[i].u.string = string_copy(PQfname(c->postgres.res, i), "f_db_fetch");
    } else if (PQgetisnull(c->postgres.res, row, i)) {
      v->item[i] = const0u;
    } else {
      v->item[i].type = T_STRING;
      v->item[i].subtype = STRING_MALLOC;
      v->item[i].u.string = string_copy(PQgetvalue(c->postgres.res, row, i), "postgres_fetch");
    }
  }
  return v;
}
#endif
