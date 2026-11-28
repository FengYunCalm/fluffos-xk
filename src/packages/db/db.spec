int db_close(int);
int db_commit(int);
int db_connect(string, string, string | void, int | void);
mixed db_exec(int, string, void | mixed *);
mixed *db_fetch(int, int);
int db_rollback(int);
string db_status(void);
