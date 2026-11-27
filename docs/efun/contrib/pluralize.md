---
layout: doc
title: contrib / pluralize
---
# pluralize

### NAME

    pluralize - pluralize an English phrase

### SYNOPSIS

    string pluralize(string phrase);

### DESCRIPTION

    Returns the plural of `phrase`. Only the last word is pluralized, so
    adjectives and articles survive ("red sword" -> "red swords"). A leading
    "a " or "an " is dropped, and an "X of Y" phrase pluralizes the "X" part.

    A table of built-in exceptions covers the irregular words (child, goose,
    mouse, staff, ...); everything else follows the regular suffix rules. A
    one-letter last word takes 's ("the letter y" -> "the letter y's").
    Mudlibs can add or override entries with `update_pluralize()`.

### SEE ALSO

    update_pluralize(3)
