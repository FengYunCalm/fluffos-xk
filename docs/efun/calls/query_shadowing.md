---
layout: doc
title: calls / query_shadowing
---
# query_shadowing

### NAME

    query_shadowing() - return the object that a given object shadows

### SYNOPSIS

    object query_shadowing( object ob );

### DESCRIPTION

    Returns the object that 'ob' is shadowing, or zero (0) if it is not
    shadowing any object.

    The returned object is an ordinary reference; destructing it or 'ob'
    ends the shadowing relation.

### SEE ALSO

    shadow(3), shadowp(3), objectp(3), valid_shadow(4)
