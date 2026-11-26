// The return value follows the argument types, so the declaration has to be
// mixed: an int-declared function now coerces a float return to int.
mixed percent(mixed num, mixed den) {
  if (floatp(num) || floatp(den)) {
    return num * 100.0 / den;
  } else {
    return num * 100 / den;
  }
}

mixed percent_of(mixed percent, mixed base) {
  if (floatp(percent) || floatp(base)) {
    return percent * base / 100.0;
  } else {
    return percent * base / 100;
  }
}
