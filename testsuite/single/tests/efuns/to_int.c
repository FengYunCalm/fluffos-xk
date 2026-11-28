// Truncating a float into an int is the behaviour under test here, so the
// "Float value truncated to int" warning is silenced on purpose.
#pragma no_warnings

void do_tests() {
  int i = 5;
  float f = 6.7;

  i = to_int(f);
  ASSERT(i == 6);

  i = f;
  ASSERT(i == 6);

  i = to_int("7");
  ASSERT(i == 7);

  i = to_int("ajdfj");
  ASSERT(i == 0);
}
