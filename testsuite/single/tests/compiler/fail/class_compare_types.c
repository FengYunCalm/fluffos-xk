// A comparison with a class on either side must be rejected by the type
// checker. compatible_types() used to shift by TYPE_MOD_CLASS for a class on
// the right-hand side only, which is an out-of-range shift (UB).
class Point {
  int x;
}

int compare_left(class Point p) {
  return p < 1;
}

int compare_right(class Point p) {
  return 1 < p;
}
