void create() {
  set_notify_destruct(1);
}

void on_destruct() {
  // Append one byte per notification, then re-enter destruct() on ourselves.
  write_file("/data/test_on_destruct_reentry", "x", 0);
  destruct(this_object());
}
