---
layout: doc
title: db / db_commit
---
# db_commit

### NAME

    db_commit() - commits the last transaction

### SYNOPSIS

    int db_commit(int handle );

### DESCRIPTION

    For transactional databases this will commit the last set of actions
    started by db_exec(3, "BEGIN").

    Returns 1 on success, 0 otherwise. Committing without an open transaction
    fails and returns 0.

### BACKENDS

    SQLite3 runs COMMIT on the connection. MySQL calls mysql_commit(). Postgres
    runs COMMIT and reports whether the server accepted it. mSQL has no
    transactions and always returns 0.

### SEE ALSO

    db_exec(3), db_rollback(3), valid_database(4)

