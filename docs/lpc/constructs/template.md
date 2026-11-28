---
layout: doc
title: constructs / template
---
# template literal

A backtick quotes a template literal: ordinary text with interpolated values.

```c
string name = "bob";
int hp = 7;

write(`<${name}> has ${hp} hp\n`);
// writes: <bob> has 7 hp
```

Everything that is not an interpolation is literal text. `${` starts an
interpolation, which holds any expression; its `}` closes it. Braces inside the
expression do not end the interpolation early, so an array or mapping literal
can be interpolated directly:

```c
write(`${([ "k": 1 ])["k"]}`);
```

An interpolation evaluates where it is written, left to right, and the value is
converted to a string:

| value | text |
| --- | --- |
| string | the string itself, unquoted |
| int | decimal, as `%d` |
| float | as `%g`, so a whole value prints without trailing zeros |
| anything else | the same literal form `sprintf("%O", value)` prints |

The driver coerces at run time, so the same template may see different types:
`${hp}` prints `7` now and `7.5` if `hp` later becomes a float.

## Escapes

Escape sequences behave as they do in an ordinary string, plus two that only
matter inside a template:

| you write | you get |
| --- | --- |
| `\n` `\t` `\\` `\"` | the usual characters |
| `` \` `` | a literal backtick |
| `\${` | a literal `${`, with no interpolation |
| `$` without `{` | a literal `$` |

A bare newline inside the literal text is **dropped**. This lets a long template
wrap without putting a newline into the result:

```c
write(`a very long message
that wraps in the source`);
// writes: a very long message that wraps in the source
```

Use `\n` when a newline is wanted. Note that the indentation of a continuation
line is still literal text.

## Notes

- A template is a string value: it concatenates with `+` and compares like any
  other string.
- Templates nest: an interpolation may contain a template literal.
- A template may appear anywhere a string literal may, including as a macro
  argument. The preprocessor copies macro arguments back into the token stream,
  so the template keeps its own text.

## See also

`types / strings` — string values, substrings and escapes
