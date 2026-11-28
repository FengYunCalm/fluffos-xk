---
layout: doc
title: db / db_exec
---
# db_exec

### NAME

    db_exec() - executes an sql statement

### SYNOPSIS

    mixed db_exec( int handle, string sql_query );
    mixed db_exec( int handle, string sql_query, mixed *params );

### DESCRIPTION

    This function will execute the passed sql statement for the given data‐
    base handle.

    Returns the number of rows in result set on success, or an error string
    otherwise. A new execution releases the previous backend result before it
    replaces it. Failed results remain owned until cleanup or db_close(), and
    the diagnostic is copied before a failed connection is released.

### PARAMETERS

    The optional third argument binds values to the statement's `?`
    placeholders, in order, so data never has to be written into the SQL text:

        db_exec(handle, "SELECT id FROM players WHERE name = ?", ({ name }))

    Each element binds as itself: an int, a float, a string or a buffer. Any
    other type raises an error. Placeholders are counted before the statement
    runs, so a list that does not match the statement - too few values, too many
    values, or a statement without placeholders - is refused with an error
    string instead of running with unbound (NULL) values.

    A parameter list covers one statement. Bound parameters cannot be spread
    over several statements in one string.

    Omitting the argument, or passing an empty array, runs the statement exactly
    as written, which is how every existing caller works.

### BACKENDS

    SQLite3 binds with sqlite3_bind_*().

    Postgres sends the values to the server as query parameters (PQexecParams),
    one value per `?`.

    MySQL quotes each value with the client library's own escaping
    (mysql_real_escape_string) and substitutes it for its placeholder; a buffer
    becomes a hex literal (X'..'). The connection-level result set keeps its
    single fetch path, so parameterized and plain statements behave alike.

    mSQL has neither placeholders nor transactions; a parameter list is refused.

### SEE ALSO

    db_commit(3), db_fetch(3), db_rollback(3), async_db_exec(3),
    valid_database(4)
