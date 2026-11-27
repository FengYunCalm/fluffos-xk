// A break written directly in a catch body would leave the error context
// without restoring the parser state, so the compiler rejects it. A break that
// stays inside a loop written in the catch body is fine (see
// compiler/catch_break_inner.lpc).
void test() {
  int i;

  for (i = 0; i < 2; i++) {
    catch {
      break;
    }
  }
}
