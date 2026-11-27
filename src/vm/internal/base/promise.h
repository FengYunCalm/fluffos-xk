#ifndef LPC_PROMISE_H
#define LPC_PROMISE_H

/* It is usually better to include "lpc_incl.h" instead of including this
 directly */

#include <utility>
#include <vector>

#include "vm/internal/base/svalue.h"

/*
 * Native LPC promises (issue #1319 phase 1).
 *
 * A promise is a first-class, ref-counted LPC value (T_PROMISE) holding the
 * eventual result of an asynchronous operation. Settlement is delivered on a
 * later gametick (the resolve()/DNS "pending table + next-tick callback"
 * idiom), never synchronously from promise_resolve()/promise_reject(), so
 * handler ordering is deterministic and re-entrancy safe.
 *
 * Ownership model:
 *  - a promise owns its pending reactions (handler funptr refs, the chained
 *    promise ref, the captured command_giver ref);
 *  - a queued (settled) reaction additionally owns a ref on its source
 *    promise until delivered;
 *  - dropping the last reference to a pending promise frees its reactions:
 *    the awaiting side simply never runs, same as an abandoned callback.
 *
 * Fulfilled results are never T_PROMISE: promise_resolve_with() adopts a
 * promise value (flattening) instead of storing it. Rejection reasons may be
 * any value.
 */

enum : uint8_t {
  PROMISE_PENDING = 0,
  PROMISE_FULFILLED = 1,
  PROMISE_REJECTED = 2,
};

/* A driver-side reaction: C++ that must observe a settlement without an LPC
 * closure. The combinators (promise_all/any/race/all_settled) and the timeout
 * race are its only users. Refcounted because a record may be shared by
 * several reactions and must outlive whichever settles first.
 *
 * `release` runs exactly once, when the last reference is dropped, and owns the
 * memory: the record is normally the first member of a larger allocation, so
 * the hook frees the owner (nothing is freed here). */
struct promise_native_reaction_t {
  uint32_t ref;
  void (*deliver)(struct promise_t* source, int rejected, svalue_t* value,
                  struct promise_native_reaction_t* self);
  void (*release)(struct promise_native_reaction_t* self);
  /* Report LPC values the reaction keeps (a partial result array) to
   * reclaim_objects(); null when the reaction holds none. */
  void (*visit)(struct promise_native_reaction_t* self, void* visitor);
  /* Same values for the DEBUGMALLOC ref checker; null when there are none. */
  void (*mark)(struct promise_native_reaction_t* self);
};

struct promise_reaction_t {
  struct funptr_t* on_fulfilled;  /* ref held; may be null (pass-through) */
  struct funptr_t* on_rejected;   /* ref held; may be null (pass-through) */
  struct promise_t* next;         /* ref held; chained promise to settle; may be null */
  struct object_t* command_giver; /* ref held; may be null */
  struct lpc_coroutine_t* coro;   /* owned; a parked await to resume; may be null */
  /* native reaction (one ref held); when set, the fields above are unused */
  struct promise_native_reaction_t* native;
};

struct promise_t {
  /* first element must be 'ref' (refed_t aliasing: generic svalue
   * ref-counting in assign_svalue_no_free/int_free_svalue). */
  uint32_t ref;
#ifdef DEBUGMALLOC_EXTENSIONS
  int extra_ref;
#endif
  uint8_t state; /* PROMISE_* */
  /* a rejection was (or will be) observed: a reaction was attached, or
   * promise_result() read the rejected value. Unhandled rejections are
   * reported when the promise is deallocated. */
  bool handled;
  /* promise_resolve(p, q) with q still pending leaves p PENDING while it
   * adopts q -- but its fate is committed. This flag makes a second
   * promise_resolve()/promise_reject() error deterministically instead of
   * racing the adoption's delivery (with silent last-write-wins on one
   * ordering). JS's [[AlreadyResolved]], with an error instead of a
   * silent ignore, matching the settled-guard convention. */
  bool resolving;
  /* This promise is an async function body's result channel: only the body
   * settles it, when it returns or fails. promise_resolve()/promise_reject()
   * refuse it, because "first settle wins" would otherwise DISCARD the body's
   * return value with no error -- and the body would run to completion
   * anyway, so it never was the cancellation it looked like. JS keeps this
   * state unreachable by never handing out an async function's resolver;
   * here promises are first-class, so the refusal has to be explicit. */
  bool body_owned;
  /* the declared payload tag of an `async T f()`'s promise, as the runtime
   * T_* mask (0 = unannotated, e.g. promise_create()). The authoritative
   * copy lives in the svalue's subtype -- this is the record that survives
   * when a promise is handed out by a path that builds a fresh svalue
   * (async_info()'s mapping), so the same promise never renders two
   * different ways. */
  unsigned short value_type;
  svalue_t result;                            /* valid when state != PROMISE_PENDING */
  std::vector<promise_reaction_t>* reactions; /* pending only; else null */
  /* Where this promise was REJECTED ("/obj/thing:42"), for the unhandled-
   * rejection report. Captured at rejection, not creation: an unhandled
   * rejection is reported when the promise is finally deallocated, which can
   * be arbitrarily far from either, and of the two the site that produced the
   * failure is the one worth naming. Only rejections pay for it -- a fulfilled
   * promise never allocates this. Malloced (FREE_MSTR), null if unknown. */
  char* reject_origin;
  /* Optional: notified once if this promise is rejected, or deallocated
   * while still pending. Efuns that own external work (a child process,
   * a timer) use it to stop that work when the caller cancels via
   * promise_reject(). Not called on fulfillment. Cleared before the
   * efun's own settle so it does not re-enter. */
  void (*on_cancel)(void* data);
  void* cancel_data;
};

void promise_set_cancel_handler(promise_t* p, void (*fn)(void*), void* data);
void promise_clear_cancel_handler(promise_t* p);

promise_t* promise_alloc();
void free_promise(promise_t* p);
/* internal: ref has reached zero (called via free_compound / int_free_svalue) */
void dealloc_promise(promise_t* p);

/* First settle wins: returns 1 if this call settled the promise, 0 if it was
 * already settled (the value is not consumed in that case). */
int promise_settle(promise_t* p, svalue_t* value, int rejected);
/* Fulfill with a plain value, or adopt the eventual state of a promise value
 * (flattening). Self-resolution rejects the promise. */
void promise_resolve_with(promise_t* p, svalue_t* value);
/* Attach a reaction. All passed refs (funptrs, next, command_giver) are
 * TRANSFERRED to the promise machinery. Delivers on a later gametick if the
 * promise is already settled. */
size_t pending_promise_deliveries();
void promise_add_reaction(promise_t* p, funptr_t* on_fulfilled, funptr_t* on_rejected,
                          promise_t* next, object_t* giver);
/* Attach a native reaction. TRANSFERS one reference on `native`. */
void promise_add_native_reaction(promise_t* p, promise_native_reaction_t* native);
void promise_native_ref(promise_native_reaction_t* native);
void promise_native_unref(promise_native_reaction_t* native);

void push_refed_promise(promise_t* p);

/* Internal object-reclamation visitor. Promise reactions and the microtask
 * queue hold references outside ordinary LPC svalue roots, so reclaim_objects
 * must traverse these records without recursing through the compound graph. */
enum class promise_reclaim_object_role : uint8_t {
  kReactionCommandGiver,
  kCoroutineObject,
  kCoroutinePreviousObject,
  kCoroutineCommandGiver,
};

struct promise_reclaim_visitor_t {
  void (*visit_svalue)(svalue_t* value, void* data);
  void (*visit_object)(object_t** object, promise_reclaim_object_role role, void* data);
  void (*visit_funptr)(funptr_t* function, void* data);
  void* data;
};

void promise_visit_reclaimable_values(promise_t* promise, const promise_reclaim_visitor_t& visitor);
void promise_visit_reclaim_roots(const promise_reclaim_visitor_t& visitor);

/* A promise fulfilled with 0 on the next pass of the event loop -- after the
 * driver has polled sockets, queued commands and fired due timers. This is
 * the cooperative preemption point for a long async function: `await
 * async_yield();` parks the frame at a suspension point that is safe by
 * construction and resumes it on a later drain turn.
 *
 * It is NOT the same as awaiting an already-settled promise, which parks but
 * re-queues into the SAME drain turn (deliberately: that is what lets a
 * sequential await loop run at full speed instead of paying an event-loop
 * turn per iteration). Only this reaches the poll.
 *
 * Returns a promise with one reference for the caller. */
promise_t* promise_async_yield();

/*
 * async/await coroutines (issue #1319).
 *
 * An async function body runs inside its own eval_instruction() invocation
 * (run_async_function(), entered from every call path once the call frame --
 * marked FRAME_ASYNC -- is set up). `await` on a pending promise parks the
 * body: the single frame's value-stack slice, resume pc, and any acatch()
 * region markers are copied into an lpc_coroutine_t owned by the awaited
 * promise's reaction list, and the nested eval_instruction() returns. When
 * the promise settles, the frame is rebuilt on the (empty, top-level) stacks
 * and execution continues; a rejection re-enters at the innermost acatch()
 * continuation, or rejects the coroutine's own result promise if there is
 * none.
 */

/* one saved acatch() region marker of a parked coroutine */
struct lpc_coroutine_acatch_t {
  int pc_offset; /* continuation (code after the region), relative to prog->program */
  int sp_offset; /* value-stack top at region entry, relative to fp */
  struct defer_list* defers;
};

struct lpc_coroutine_t {
  uint64_t id; /* stable identity for async_info() */
  /* the promise being awaited: NOT ref-held (it owns this coroutine, via
   * its reaction list or the microtask queue, so it always outlives it) */
  promise_t* awaiting;
  promise_t* result_promise;      /* ref held; settled when the body finishes */
  struct object_t* ob;            /* ref held */
  struct object_t* prev_ob;       /* ref held; may be null */
  struct object_t* command_giver; /* ref held; may be null */
  struct program_t* prog;         /* reference_prog() held; the DEFINING program
                              * (setup_new_frame() points current_prog at the
                              * base for an inherited function), which is what
                              * pc_offset / the index offsets are relative to */
  /* the OWNER's top-level program at park time, i.e. current_object->prog.
   * It has its own reference below. This is distinct from `prog`: for an async
   * function defined in an inherited file those differ, so comparing ob->prog
   * against `prog` would reject every inherited coroutine. Keeping this pin
   * also makes the replace_program() pointer comparison safe after the old
   * owner program is detached from the object. */
  struct program_t* object_prog; /* reference_prog() held independently */
  uint64_t prog_generation;      /* hot-reload guard (cf. funptr owner_gen) */
  int pc_offset;                 /* resume point, relative to prog->program */
  short caller_type;
  int function_index_offset;
  int variable_index_offset;
  long table_index; /* csp->fr.table_index of the async frame (traces) */
  int num_local_variables;
  /* Temporaries live on the stack at park time (a `foreach` loop keeps its
   * container, cursor and loop-variable slots there). The interpreter's
   * statement-boundary check keys on this, so a resumed frame must restore it
   * or the check fires on the first statement after the await. */
  int stack_temporaries;
  struct defer_list* defers; /* the async frame's defers */
  svalue_t* frame;           /* owned bitwise copy of [fp .. sp] */
  int frame_size;
  /* True from the moment a settle hands this coroutine to the microtask queue
   * until the delivery consumes it. Ownership has moved to the queue by then,
   * so destruct-time abandonment must leave it alone -- freeing it would
   * strand the queued delivery. Kept as a flag rather than derived by
   * scanning the queue, because that scan made every destruct_object() in the
   * driver cost O(pending deliveries). */
  bool queued;
  /* Set when destruct-time abandonment found this frame already handed to the
   * microtask queue (so it could not be freed there) and the delivery will
   * abandon it on arrival. The frame is dead from that moment: it can never
   * resume, so async_info() must not list it and it must not hold one of the
   * `max suspended async functions` slots against live frames -- otherwise a
   * burst of destructs both reports phantom suspensions and can push a
   * perfectly ordinary `await` over the ceiling until the next drain.
   * Implies `queued`: a frame that is NOT queued is freed outright at
   * destruct rather than marked. */
  bool abandoned;
  /* Mirrors membership of g_live_coroutines, maintained at the same two
   * points. Lets suspended_coroutine_count() answer "is this one still
   * registered?" without a map lookup -- it runs on the await path, where
   * its own comment promised O(1) while two .count() calls made it
   * O(log n). */
  bool registered;
  std::vector<lpc_coroutine_acatch_t> markers; /* outermost first */
  /* `foreach` keeps its loop variable on the value stack as a T_LVALUE aimed
   * at one of the frame's own slots. The frame is rebuilt at a different
   * address on resume, so the target is recorded as an offset here and the
   * pointer is rebased after the copy. {slot index, target offset from fp} */
  std::vector<std::pair<int, int>> frame_lvalues;
  /* `foreach` over a string keeps its cursor in a process-global iterator,
   * owned by whichever frame is running. Parking hands it over: the owner
   * slot offset and the codepoint index are saved here and the iterator is
   * rebuilt on resume, so two suspended loops never share one. */
  bool string_iterator_saved;
  int string_iterator_owner_offset;
  int string_iterator_index;
};

/* Run an async function body whose call frame (FRAME_ASYNC) is already set
 * up and whose args/locals are on the stack. Pushes the result promise on
 * the caller's stack before returning. */
void run_async_function(char* entry_pc, const struct function_t* funp);
/* F_AWAIT on a pending promise: park the current async frame as a reaction
 * on `awaited`. On return the caller must return out of eval_instruction().
 * error()s (nothing parked) if the current frame cannot be suspended. */
void coroutine_await_pending(promise_t* awaited);

/* Abandon every frame parked inside `ob` (destruct_object()). Rejects each
 * frame's promise; without it a frame awaiting a promise that never settles
 * stays suspended forever. */
void abandon_coroutines_of_object(struct object_t* ob);

/* One mapping per live suspended coroutine, oldest first (async_info()). */
struct array_t* build_async_info();
/* Scheduler counters (async_info(1)): queue depth and drain deferrals. The
 * deferral count is the only portable way to observe that the drain yielded
 * -- wall-clock gaps cannot see it on a target whose host drives a virtual
 * clock, as the wasm test runner does. */
struct mapping_t* build_async_scheduler_info();

#ifdef DEBUGMALLOC_EXTENSIONS
void mark_coroutine(lpc_coroutine_t* coro);
#endif

/* error_handler()/throw_error() treat an error unwinding to this context
 * (the innermost running coroutine body boundary) like a caught one. */
extern struct error_context_t* g_coroutine_econ;

#ifdef DEBUGMALLOC_EXTENSIONS
/* Count one incoming reference; the allocator marks contents separately. */
void mark_promise(promise_t* p);
void mark_promise_contents(promise_t* p);
/* mark the microtask delivery queue's direct references (mark phase hook) */
void mark_promise_queue();
#endif

/* Register a promise a driver timer holds, so the shutdown path and the memory
 * checker both see it. This is live state in every build, not a debug aid. */
void promise_register_async_root(promise_t* promise);
void promise_unregister_async_root(promise_t* promise);

/* shutdown: drop queued deliveries (before clear_tick_events()) */
void promise_cleanup();

#endif /* LPC_PROMISE_H */
