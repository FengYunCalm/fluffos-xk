---
layout: doc
title: async / async_db_exec
---
# async_db_exec

### NAME

    async_db_exec() - executes an sql statement then executes a callback

### SYNOPSIS

    mixed async_db_exec( int handle, string sql_query, function callback );
    promise async_db_exec( int handle, string sql_query );
    promise async_db_exec( int handle, string sql_query, mixed *params );
    promise async_db_exec_promise( int handle, string sql_query, mixed *params );

### DESCRIPTION

    This function will execute the passed sql statement for the given data‐
    base handle.

    The integer handle is captured together with an internal connection
    generation when the request is admitted. If the handle was closed and
    reused before the worker starts, the request is rejected with the error
    string `stale database connection`; it is never executed on the new
    connection. The callback receives that string as its single argument.

    Returns the database handle to the callback function provided.

    The callback should follow this format:

    ```c
    async_db_exec(
        handle,
        sql_query, 
        function (int rows) { // number of matched rows
            mixed *results = db_fetch(handle, 1);
            db_close(handle);
        }
    );
    ```

### Promise form

    Called with only the handle and the statement, the same round trip is
    returned as a promise instead of delivered to a callback:

    ```c
    mixed rows = await async_db_exec(handle, "select * from players");
    ```

    The promise fulfils with the statement's row count (the same value the
    callback receives) and rejects with the database error string. The callback
    form is unchanged and returns 0; `async_db_exec_promise()` remains the
    explicit spelling of the promise form.

    A third argument that is an array is the parameter list of db_exec(3): the
    values are copied before the request is handed to a worker thread, so the
    statement never reads a live LPC value there.

    ```c
    mixed rows = await async_db_exec(handle, "INSERT INTO log (who, what) VALUES (?, ?)",
                                     ({ "bob", "entered" }));
    ```

    The callback form takes no parameter list: its third argument is the
    function pointer, and anything after it belongs to the callback.

### SEE ALSO

    async_db_exec_promise(3), db_commit(3), db_exec(3), db_fetch(3),
    db_rollback(3), valid_database(4)

