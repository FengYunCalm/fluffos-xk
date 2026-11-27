---
layout: doc
title: master / valid_pluralize
---
# valid_pluralize

### NAME

    valid_pluralize - gate update_pluralize()

### SYNOPSIS

    int valid_pluralize(object caller, mixed what, string plural);

### DESCRIPTION

    Called by `update_pluralize()` before it changes the pluralize() exception
    table. `caller` is the object making the call, `what` is the mapping or the
    word being added, overridden or removed, and `plural` is the new plural -- an
    undefined value for the mapping form and for the remove form.

    Return 1 to allow the update and 0 to refuse it; a refused call raises
    "Master object denied permission to update_pluralize()". The efun reads `what`
    after this returns, so edits made to the mapping here are the ones stored.

### SEE ALSO

    update_pluralize(3), pluralize(3)
