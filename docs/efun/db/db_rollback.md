---
layout: doc
title: db / db_rollback
---
# db_rollback

### NAME

    db_rollback() - rollback the last transaction

### SYNOPSIS

    int db_rollback( int );

### DESCRIPTION

    For transactional databases this will roll back the last set of actions
    started by db_exec(3, "BEGIN"), so they never reach the database.

    Returns 1 on success, 0 otherwise. Rolling back without an open transaction
    fails and returns 0.

### BACKENDS

    SQLite3 runs ROLLBACK on the connection. MySQL calls mysql_rollback().
    Postgres runs ROLLBACK and reports whether the server accepted it. mSQL has
    no transactions and always returns 0.

### SEE ALSO

    db_commit(3), db_exec(3), valid_database(4)

