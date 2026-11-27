---
layout: doc
title: general / recompile_object
---
# recompile_object

### NAME

    recompile_object - recompile a blueprint in place

### SYNOPSIS

    int recompile_object(object blueprint);
    mapping recompile_object(object blueprint, int dry_run);

### DESCRIPTION

    Recompiles a blueprint and swaps the new program into every live clone,
    preserving variable values where the layout allows it. The object must be a
    blueprint (not a clone), recompiling must be enabled with the
    `enable recompile object` setting, and the master's
    `valid_recompile_object()` must approve. Returns the number of objects that
    were updated.

    With a non-zero second argument the call is a **rehearsal**: the staging
    compile, the layout classification and the master check all run, but the live
    program, its variables and the dispatch tables are left untouched. The
    result is a report mapping:

    | key | meaning |
    | --- | --- |
    | `ok` | always 1 for a report (a rejected recompile still raises) |
    | `layout_matches` | 1 when the new layout is identical |
    | `migratable` | 1 when a layout change can be migrated |
    | `variables_old`, `variables_new` | variable slot counts |
    | `variables_added`, `variables_removed` | migration work |
    | `first_difference` | first layout difference, empty when identical |
    | `reject_reasons` | why a layout change would be refused |

### SEE ALSO

    valid_recompile_object(4)
