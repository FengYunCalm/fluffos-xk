---
layout: doc
title: contrib / update_pluralize
---
# update_pluralize

### NAME

    update_pluralize - add, override or remove pluralize() exceptions

### SYNOPSIS

    void update_pluralize(mapping entries);
    void update_pluralize(string word, string plural);
    void update_pluralize(string word);

### DESCRIPTION

    `update_pluralize(mapping)` replaces the whole LPC layer of the exception
    table with `entries`; `update_pluralize(word, plural)` adds or overrides one
    entry; `update_pluralize(word)` removes that entry, so a built-in it
    overrode comes back.

    LPC entries win over the built-ins. Words are matched case-insensitively and
    the caller's own capitalization of the shared prefix is kept ("Octopus" ->
    "Octopodes"). A word and a plural are each at most 64 bytes, a word cannot
    contain a space, and a plural cannot be empty.

    Every call is gated by the master apply `valid_pluralize(caller, what,
    plural)`: it receives the caller, the mapping or word, and the plural (an
    undefined value for the mapping and remove forms). Without approval the call
    raises an error.

    The table it edits is read by `pluralize()` from every core, so
    `update_pluralize()` may only be called on the main thread; a call from an
owner worker raises an error.

### EXAMPLE

```c
// "cow" -> "kine", but only for this word
update_pluralize("cow", "kine");
// load a whole list
update_pluralize(([ "opus": "opera", "sow": "swine" ]));
// drop the LPC layer again
update_pluralize(([]));
```

### SEE ALSO

    pluralize(3)
