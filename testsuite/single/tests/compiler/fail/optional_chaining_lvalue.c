// Optional chaining short-circuits to 0, so it cannot be a store destination:
// assigning through it is a compile error rather than a silent no-op.
void create() {
  mapping m = ([]);
  m?.key = 1;
}
