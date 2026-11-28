#ifndef RECLAIM_H
#define RECLAIM_H

/*
 * reclaim.c
 */
int reclaim_objects(bool);

/* Slice budget is a configuration value: 0 keeps the classic single-shot
 * sweep, anything larger splits the object scan into steps of at most that
 * many microseconds, yielding to the game loop in between. Called from
 * destruct_object() before the object leaves obj_list, so a step that is
 * suspended mid-scan never resumes on an object that no longer exists. */
void reclaim_object_unlinked(object_t* object);

/* Drop any suspended sliced-reclaim pass state on driver shutdown so the
 * cursor cannot dangle past teardown. */
void reclaim_reset_sliced_pass();

/* Test hook: true while a sliced pass is suspended between steps. Not part of
 * the LPC or runtime API. */
bool reclaim_sliced_pass_active_for_test();

/* Test hook: the object the suspended pass will scan next, if any. */
object_t* reclaim_sliced_cursor_for_test();

#endif
