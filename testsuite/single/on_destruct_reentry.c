int notify_count;
int destruct_calls;

void create() {
  set_notify_destruct(1);
  notify_count = 0;
  destruct_calls = 0;
}

void on_destruct() {
  int i;

  // One notification only: the nested destruct() calls below must neither
  // re-enter on_destruct() nor leave the object's reference count unbalanced.
  write_file("/data/test_on_destruct_reentry", "x", 0);
  notify_count++;
  for (i = 0; i < 5; i++) {
    destruct_calls++;
    destruct(this_object());
  }
}

int query_notify_count() {
  return notify_count;
}

int query_destruct_calls() {
  return destruct_calls;
}
