#include "base/package_api.h"

#include <cstddef>
#include <memory>
#include <string>

#include "backend.h"
#include "vm/internal/base/promise.h"

#include "packages/core/call_out.h"

static promise_t* require_promise(svalue_t* value, const char* efun) {
  if (value == nullptr || value->type != T_PROMISE || value->u.prom == nullptr) {
    error("%s: expected a promise.\\n", efun);
  }
  return value->u.prom;
}

static funptr_t* require_handler(svalue_t* value, const char* efun) {
  if (value == nullptr || value->type != T_FUNCTION || value->u.fp == nullptr) {
    error("%s: expected a function handler.\\n", efun);
  }
  return value->u.fp;
}

/* Holds one reference on a native reaction for as long as its captured state
 * exists, so destroying a pending timer releases the reference. */
struct NativeRefGuard {
  promise_native_reaction_t* native{nullptr};

  ~NativeRefGuard() {
    promise_native_unref(native);
  }
};

/*
 * Promise efuns (issue #1319 phase 1). The T_PROMISE machinery itself lives
 * in vm/internal/base/promise.cc; these are the LPC-visible entry points.
 *
 * The generated package signatures remain `mixed` because make_func describes
 * legacy scalar efun types; these entry points perform their own runtime tag
 * checks while LPC source can use the `promise<T>` type for async values.
 */

#ifdef F_PROMISE_CREATE
void f_promise_create() {
  push_refed_promise(promise_alloc());
}
#endif

#ifdef F_PROMISE_RESOLVE
void f_promise_resolve() {
  int const num_arg = st_num_arg;
  svalue_t* parg = sp - num_arg + 1;
  promise_t* p = require_promise(parg, "promise_resolve");

  if (p->state != PROMISE_PENDING || p->resolving) {
    /* `resolving`: a prior resolve with a still-pending promise committed
     * this promise's fate to the adoption; without the check, a second
     * resolve/reject would race the adoption's delivery, silently
     * discarding one of them depending on tick timing. */
    error("promise_resolve: promise is already settled.\n");
  }
  if (p->body_owned) {
    /* checked after the settled guard: a body that already returned is more
     * usefully reported as "already settled" */
    error(
        "promise_resolve: promise belongs to an async function; only its body "
        "can settle it.\n");
  }
  svalue_t* value = (num_arg > 1) ? sp : &const0;
  if (value->type == T_PROMISE && value->u.prom == p) {
    error("promise_resolve: cannot resolve a promise with itself.\n");
  }
  promise_resolve_with(p, value);
  pop_n_elems(num_arg);
}
#endif

#ifdef F_PROMISE_REJECT
void f_promise_reject() {
  int const num_arg = st_num_arg;
  svalue_t* parg = sp - num_arg + 1;
  promise_t* p = require_promise(parg, "promise_reject");

  if (p->state != PROMISE_PENDING || p->resolving) {
    /* see promise_resolve: an in-flight adoption already commits the fate */
    error("promise_reject: promise is already settled.\n");
  }
  if (p->body_owned) {
    /* see promise_resolve: settling a running body's promise would silently
     * discard whatever it returns, and would not stop it running */
    error(
        "promise_reject: promise belongs to an async function; only its body "
        "can settle it.\n");
  }
  /* mirror promise_resolve's guard: a promise holding itself is a cycle no
   * collector here can break (%O itself is depth-bounded, so it prints
   * fine -- the problem is the leak, not the printing) */
  if (num_arg > 1 && sp->type == T_PROMISE && sp->u.prom == p) {
    error("promise_reject: cannot reject a promise with itself.\n");
  }
  /* A rejection reason must be TRUTHY by default. acatch(), like catch(),
   * signals failure by yielding the reason and success by yielding 0, so a
   * falsy reason is indistinguishable from success -- `mixed err =
   * acatch(await p); if (err) ...` would take the success branch on a real
   * rejection, which is the idiom async.md itself documents. catch() never
   * has this problem because the driver always produces a "*..." string, so
   * a bare promise_reject() now does the same. An explicitly falsy reason
   * (promise_reject(p, 0)) is still the caller's choice, and still
   * ambiguous -- promise_status() is the unambiguous test. */
  svalue_t default_reason;
  default_reason.type = T_STRING;
  default_reason.subtype = STRING_CONSTANT;
  default_reason.u.string = "*promise rejected";
  promise_settle(p, (num_arg > 1) ? sp : &default_reason, 1);
  pop_n_elems(num_arg);
}
#endif

/* shared body of promise_then() / promise_catch() */
static void promise_then_common(int num_arg, funptr_t* on_fulfilled, funptr_t* on_rejected) {
  svalue_t* parg = sp - num_arg + 1;
  promise_t* p = require_promise(parg, "promise_then");

  /* Refuse to register more work when the delivery queue is already
   * saturated. Without this a handler that attaches more reactions than the
   * drain retires grows g_promise_microtasks without bound -- one call to a
   * two-reaction self-feeding function reached 2.3 million queued deliveries
   * in a couple of seconds here, and aborts the driver with std::bad_alloc
   * once memory runs out. There is no LPC frame to blame and no eval budget
   * to exceed: every delivery is armed with a fresh one.
   *
   * `call_out(0) nest level` refuses exactly this shape for same-tick
   * call_outs (call_out.cc); promises reached it again with no guard. Checked
   * HERE, at the top of the efun before anything is allocated or ref'd, so
   * the error unwinds with nothing half-built (AGENTS.md section 4). */
  {
    LPC_INT const limit = CONFIG_INT(__RC_MAX_PENDING_DELIVERIES__);
    if (limit > 0 && (LPC_INT)pending_promise_deliveries() >= limit) {
      error("promise_then: too many promise deliveries already pending (limit %d).\n", (int)limit);
    }
  }

  object_t* giver = nullptr;
  if (CONFIG_INT(__RC_THIS_PLAYER_IN_CALL_OUT__) && command_giver) {
    giver = command_giver;
    add_ref(giver, "promise_then");
  }

  promise_t* chained = promise_alloc();
  chained->ref++; /* one ref for the reaction, one for the return value */
  if (on_fulfilled) {
    on_fulfilled->hdr.ref++;
  }
  if (on_rejected) {
    on_rejected->hdr.ref++;
  }
  promise_add_reaction(p, on_fulfilled, on_rejected, chained, giver);

  pop_n_elems(num_arg);
  push_refed_promise(chained);
}

#ifdef F_PROMISE_THEN
void f_promise_then() {
  int const num_arg = st_num_arg;
  svalue_t* parg = sp - num_arg + 1;
  funptr_t* on_fulfilled = (num_arg > 1) ? require_handler(parg + 1, "promise_then") : nullptr;
  funptr_t* on_rejected = (num_arg > 2) ? require_handler(parg + 2, "promise_then") : nullptr;
  promise_then_common(num_arg, on_fulfilled, on_rejected);
}
#endif

#ifdef F_PROMISE_CATCH
void f_promise_catch() {
  svalue_t* parg = sp - 1;
  require_promise(parg, "promise_catch");
  promise_then_common(2, nullptr, require_handler(sp, "promise_catch"));
}
#endif

#ifdef F_PROMISE_STATUS
void f_promise_status() {
  promise_t* p = require_promise(sp, "promise_status");
  int const state = p->state;
  free_svalue(sp, "f_promise_status");
  put_number(state);
}
#endif

#ifdef F_PROMISE_RESULT
void f_promise_result() {
  promise_t* p = require_promise(sp, "promise_result");
  if (p->state == PROMISE_PENDING) {
    error("promise_result: promise is still pending.\n");
  }
  if (p->state == PROMISE_REJECTED) {
    /* reading a rejection counts as observing it */
    p->handled = true;
  }
  svalue_t result;
  assign_svalue_no_free(&result, &p->result);
  free_svalue(sp, "f_promise_result");
  *sp = result;
}
#endif

#ifdef F_PROMISEP
void f_promisep() {
  /* the argument is `mixed`, so unlike the rest of this file the tag has
   * NOT been validated for us -- that is the question being asked */
  if (sp->type == T_PROMISE) {
    free_promise(sp->u.prom);
    *sp = const1;
  } else {
    free_svalue(sp, "f_promisep");
    *sp = const0;
  }
}
#endif

#ifdef F_ASYNC_YIELD
void f_async_yield() {
  /* No arguments, so nothing to pop: STACK_INC and write the result. */
  push_refed_promise(promise_async_yield());
}
#endif

#ifdef F_ASYNC_INFO
void f_async_info() {
  /* async_info()  -> one mapping per suspended coroutine (the original form)
   * async_info(1) -> scheduler counters, including the drain's yield count,
   *                  which is the only portable way to observe that the
   *                  drain re-posted itself rather than running on. */
  int const want_stats = sp->u.number != 0;
  pop_stack();
  if (want_stats) {
    push_refed_mapping(build_async_scheduler_info());
  } else {
    push_refed_array(build_async_info());
  }
}
#endif

#ifdef F_ASYNC_SLEEP
/*
 * async_sleep(ms): a promise that settles after `ms` milliseconds.
 *
 * The timer keeps its own reference to the promise, so an async function that
 * awaits it cannot lose it. Cancelling the promise (promise_cancel(), or a
 * rejection of it) destroys the pending timer immediately instead of leaving
 * it to fire into nothing: the sleep is the one driver-owned timer an LPC
 * caller can already hold, so it is the one that must be releasable.
 */
void f_async_sleep() {
  const LPC_INT milliseconds = sp->u.number;
  if (milliseconds < 0) {
    error("async_sleep: the delay cannot be negative.\n");
  }
  if (milliseconds > 24LL * 60 * 60 * 1000) {
    error("async_sleep: the delay is longer than a day.\n");
  }

  promise_t* promise = promise_alloc();
  promise->ref++;                       /* the timer below holds this reference */
  promise_register_async_root(promise); /* and it must be visible to the memory checker */

  struct SleepTimer {
    promise_t* promise; /* borrowed: the promise owns the handler lifetime */
    TickEvent* event;
  };
  auto* timer = new SleepTimer{promise, nullptr};
  promise_set_cancel_handler(
      promise,
      [](void* data) {
        auto* t = static_cast<SleepTimer*>(data);
        if (t->event != nullptr) {
          cancel_walltime_event(t->event);
          t->event = nullptr;
        }
        promise_unregister_async_root(t->promise);
        free_promise(t->promise);
        delete t;
      },
      timer);

  timer->event = add_walltime_event(std::chrono::milliseconds(milliseconds),
                                    TickEvent::callback_type([promise, timer] {
                                      if (timer->event != nullptr) {
                                        timer->event = nullptr;
                                      }
                                      promise_clear_cancel_handler(promise);
                                      delete timer;
                                      svalue_t value = {};
                                      value.type = T_NUMBER;
                                      value.u.number = 1;
                                      promise_settle(promise, &value, 0);
                                      promise_unregister_async_root(promise);
                                      free_promise(promise);
                                    }));

  pop_stack();
  push_refed_promise(promise);
}
#endif

#ifdef F_PROMISE_TIMEOUT
/*
 * promise_timeout(promise, ms, reason): a NEW promise that follows `promise`
 * until it settles, and rejects with `reason` once `ms` milliseconds pass
 * first.
 *
 * Returning a derived promise is what makes the call usable from the inside
 * of an async function: the body owns its own promise, so an outside party
 * cannot settle it, but it can always race it. The timer holds one reference
 * and is destroyed as soon as the race is decided either way.
 */
void f_promise_timeout() {
  const int num_arg = st_num_arg;
  svalue_t* args = sp - num_arg + 1;
  promise_t* source = require_promise(args, "promise_timeout");
  const LPC_INT milliseconds = args[1].u.number;
  if (milliseconds < 0) {
    error("promise_timeout: the delay cannot be negative.\n");
  }

  std::string reason_text = "timeout";
  if (num_arg > 2 && args[2].type == T_STRING && args[2].u.string != nullptr) {
    reason_text.assign(args[2].u.string, SVALUE_STRLEN(&args[2]));
  }

  promise_t* derived = promise_alloc();

  struct TimeoutRace {
    promise_native_reaction_t native; /* first */
    promise_t* derived;               /* ref held */
    TickEvent* event;
  };
  auto* race = new TimeoutRace{};
  race->native.ref = 1;
  race->native.deliver = [](promise_t*, int rejected, svalue_t* value,
                            promise_native_reaction_t* self) {
    auto* r = reinterpret_cast<TimeoutRace*>(self);
    /* The race is decided; clear the cancel handler first (releasing its ref
     * if it was still installed) so settling a rejection does not re-enter it,
     * then destroy the pending timer so it releases its reference immediately. */
    if (r->derived->on_cancel != nullptr) {
      promise_clear_cancel_handler(r->derived);
      promise_native_unref(&r->native);
    }
    TickEvent* event = r->event;
    r->event = nullptr;
    cancel_walltime_event(event);
    if (rejected) {
      promise_settle(r->derived, value, 1);
    } else {
      promise_resolve_with(r->derived, value);
    }
  };
#ifdef DEBUGMALLOC_EXTENSIONS
  race->native.mark = [](promise_native_reaction_t* self) {
    /* The race's own reference on the derived promise is invisible to the ref
     * checker unless it is reported here. */
    mark_promise(reinterpret_cast<TimeoutRace*>(self)->derived);
  };
#endif
  race->native.release = [](promise_native_reaction_t* self) {
    auto* r = reinterpret_cast<TimeoutRace*>(self);
    promise_clear_cancel_handler(r->derived);
    TickEvent* event = r->event;
    r->event = nullptr;
    cancel_walltime_event(event);
    free_promise(r->derived);
    delete r;
  };
  race->derived = derived;
  derived->ref++; /* the race holds this reference */

  promise_add_native_reaction(source, &race->native); /* transfers the ref */

  /* Cancelling the derived timeout promise (or dropping its last reference)
   * stops the pending timer right away instead of waiting for the deadline. */
  promise_native_ref(&race->native);
  promise_set_cancel_handler(
      derived,
      [](void* data) {
        auto* r = static_cast<TimeoutRace*>(data);
        TickEvent* event = r->event;
        r->event = nullptr;
        cancel_walltime_event(event);
        promise_native_unref(&r->native);
      },
      race);

  /* The timer holds its own reference through a guard the callback captures,
   * so destroying the pending event -- by the race being decided, cancellation,
   * or driver shutdown -- releases that reference instead of leaking it. */
  promise_native_ref(&race->native);
  auto timer_ref = std::make_shared<NativeRefGuard>();
  timer_ref->native = &race->native;
  race->event = add_walltime_event(std::chrono::milliseconds(milliseconds),
                                   TickEvent::callback_type([timer_ref, reason = reason_text] {
                                     auto* r = reinterpret_cast<TimeoutRace*>(timer_ref->native);
                                     r->event = nullptr;
                                     if (r->derived->on_cancel != nullptr) {
                                       promise_clear_cancel_handler(r->derived);
                                       promise_native_unref(&r->native); /* cancel handler's ref */
                                     }
                                     svalue_t reason_value = {};
                                     reason_value.type = T_STRING;
                                     reason_value.subtype = STRING_MALLOC;
                                     reason_value.u.string =
                                         string_copy(reason.c_str(), "promise_timeout reason");
                                     if (r->derived->state == PROMISE_PENDING) {
                                       promise_settle(r->derived, &reason_value, 1);
                                     }
                                     free_svalue(&reason_value, "promise_timeout reason");
                                   }));

  pop_n_elems(num_arg);
  push_refed_promise(derived);
}
#endif

/* ---------------------------------------------------------------------------
 * Combinators
 *
 * All of them are one derived promise plus one native reaction per input. The
 * shared record is refcounted because the reactions outlive the call and any
 * one of them may be the last to run.
 * ------------------------------------------------------------------------- */

namespace {

enum class AggregateKind { All, AllSettled, Any, Race };

struct Aggregate {
  uint32_t ref;
  AggregateKind kind;
  promise_t* derived; /* ref held */
  int remaining;
  int rejected_count;
  array_t* values;  /* All / AllSettled: slot per input; ref held (borrowed arrays) */
  array_t* reasons; /* Any: rejection reasons; ref held */
};

/* One input's view of the shared aggregate. */
struct AggregateInput {
  promise_native_reaction_t native; /* first */
  Aggregate* aggregate;             /* one ref held */
  int index;
};

void aggregate_release_values(Aggregate* agg) {
  if (agg->values != nullptr) {
    free_array(agg->values);
    agg->values = nullptr;
  }
  if (agg->reasons != nullptr) {
    free_array(agg->reasons);
    agg->reasons = nullptr;
  }
}

void aggregate_unref(Aggregate* agg) {
  if (agg == nullptr || --agg->ref > 0) {
    return;
  }
  aggregate_release_values(agg);
  free_promise(agg->derived);
  delete agg;
}

#ifdef DEBUGMALLOC_EXTENSIONS
void aggregate_mark(promise_native_reaction_t* self) {
  auto* agg = reinterpret_cast<AggregateInput*>(self)->aggregate;
  if (agg->values != nullptr) {
    agg->values->extra_ref++;
  }
  if (agg->reasons != nullptr) {
    agg->reasons->extra_ref++;
  }
  mark_promise(agg->derived);
}
#endif

void aggregate_visit(promise_native_reaction_t* self, void* visitor_data) {
  auto* agg = reinterpret_cast<AggregateInput*>(self)->aggregate;
  auto* visitor = static_cast<const promise_reclaim_visitor_t*>(visitor_data);
  if (agg->values != nullptr) {
    for (int i = 0; i < agg->values->size; i++) {
      visitor->visit_svalue(&agg->values->item[i], visitor->data);
    }
  }
  if (agg->reasons != nullptr) {
    for (int i = 0; i < agg->reasons->size; i++) {
      visitor->visit_svalue(&agg->reasons->item[i], visitor->data);
    }
  }
}

/* Decide the aggregate once every input has been accounted for. */
void aggregate_maybe_finish(Aggregate* agg) {
  if (agg->remaining > 0 || agg->derived->state != PROMISE_PENDING) {
    return;
  }
  if (agg->kind == AggregateKind::Race) {
    return; /* decided by the first delivery, never by counting */
  }

  /* Hand the collected array over: the aggregate's reference becomes the
   * promise's result, so it is dropped after the settle. */
  array_t* result = (agg->kind == AggregateKind::All || agg->kind == AggregateKind::AllSettled)
                        ? agg->values
                        : agg->reasons;
  if (agg->kind == AggregateKind::All || agg->kind == AggregateKind::AllSettled) {
    agg->values = nullptr;
  } else {
    agg->reasons = nullptr;
  }

  svalue_t out = const0;
  out.type = T_ARRAY;
  out.u.arr = result;
  if (agg->kind == AggregateKind::Any) {
    promise_settle(agg->derived, &out, 1);
  } else {
    promise_resolve_with(agg->derived, &out);
  }
  free_svalue(&out, "aggregate result");
}

void aggregate_input_deliver(promise_t*, int rejected, svalue_t* value,
                             promise_native_reaction_t* self) {
  auto* input = reinterpret_cast<AggregateInput*>(self);
  Aggregate* agg = input->aggregate;

  switch (agg->kind) {
    case AggregateKind::Race:
      if (rejected) {
        promise_settle(agg->derived, value, 1);
      } else {
        promise_resolve_with(agg->derived, value);
      }
      break;
    case AggregateKind::All:
      if (rejected) {
        promise_settle(agg->derived, value, 1);
        break;
      }
      assign_svalue_no_free(&agg->values->item[input->index], value);
      break;
    case AggregateKind::AllSettled: {
      array_t* entry = allocate_empty_array(2);
      entry->item[0].type = T_NUMBER;
      entry->item[0].u.number = rejected ? 0 : 1;
      assign_svalue_no_free(&entry->item[1], value);
      agg->values->item[input->index].type = T_ARRAY;
      agg->values->item[input->index].u.arr = entry;
      break;
    }
    case AggregateKind::Any:
      if (!rejected) {
        promise_resolve_with(agg->derived, value);
        break;
      }
      agg->rejected_count++;
      assign_svalue_no_free(&agg->reasons->item[input->index], value);
      break;
  }

  agg->remaining--;
  aggregate_maybe_finish(agg);
}

void aggregate_input_release(promise_native_reaction_t* self) {
  auto* input = reinterpret_cast<AggregateInput*>(self);
  aggregate_unref(input->aggregate);
  delete input;
}

promise_t* start_aggregate(AggregateKind kind, svalue_t* list, const char* efun) {
  if (list->type != T_ARRAY) {
    error("%s: expected an array of promises.\n", efun);
  }
  array_t* inputs = list->u.arr;
  const int count = inputs->size;
  for (int i = 0; i < count; i++) {
    if (inputs->item[i].type != T_PROMISE || inputs->item[i].u.prom == nullptr) {
      error("%s: element %d is not a promise.\n", efun, i);
    }
  }

  promise_t* derived = promise_alloc();
  auto* agg = new Aggregate{};
  agg->ref = 1; /* the call's reference, dropped at the end of this function */
  agg->kind = kind;
  agg->derived = derived;
  agg->remaining = count;
  agg->rejected_count = 0;
  agg->values = (kind == AggregateKind::All || kind == AggregateKind::AllSettled)
                    ? allocate_empty_array(count)
                    : nullptr;
  agg->reasons = (kind == AggregateKind::Any || kind == AggregateKind::Race)
                     ? allocate_empty_array(count)
                     : nullptr;
  derived->ref++; /* the aggregate holds this reference */

  if (count == 0) {
    svalue_t out = const0;
    out.type = T_ARRAY;
    out.u.arr = allocate_empty_array(0);
    if (kind == AggregateKind::Any) {
      promise_settle(derived, &out, 1);
    } else {
      promise_resolve_with(derived, &out);
    }
    free_svalue(&out, "aggregate empty");
    aggregate_unref(agg);
    return derived;
  }

  for (int i = 0; i < count; i++) {
    auto* input = new AggregateInput{};
    input->native.ref = 1;
    input->native.deliver = aggregate_input_deliver;
    input->native.release = aggregate_input_release;
#ifdef DEBUGMALLOC_EXTENSIONS
    input->native.mark = aggregate_mark;
#endif
    input->native.visit = aggregate_visit;
    input->aggregate = agg;
    input->index = i;
    agg->ref++; /* the reaction holds this reference */
    promise_add_native_reaction(inputs->item[i].u.prom, &input->native);
  }
  aggregate_unref(agg); /* the call's own reference */
  return derived;
}

}  // namespace

#ifdef F_PROMISE_ALL
void f_promise_all() {
  promise_t* derived = start_aggregate(AggregateKind::All, sp, "promise_all");
  pop_stack();
  push_refed_promise(derived);
}
#endif

#ifdef F_PROMISE_ALL_SETTLED
void f_promise_all_settled() {
  promise_t* derived = start_aggregate(AggregateKind::AllSettled, sp, "promise_all_settled");
  pop_stack();
  push_refed_promise(derived);
}
#endif

#ifdef F_PROMISE_ANY
void f_promise_any() {
  promise_t* derived = start_aggregate(AggregateKind::Any, sp, "promise_any");
  pop_stack();
  push_refed_promise(derived);
}
#endif

#ifdef F_PROMISE_RACE
void f_promise_race() {
  promise_t* derived = start_aggregate(AggregateKind::Race, sp, "promise_race");
  pop_stack();
  push_refed_promise(derived);
}
#endif

/*
 * promise_cancel(promise, reason?) -- abandon a pending promise.
 *
 * The cancel handler runs first (so a driver-owned timer or child process is
 * released before anyone observes the rejection), then the promise rejects with
 * `reason` or the string "cancelled". Returns 1 when this call cancelled it,
 * 0 when it had already settled. An async function body's own promise is
 * refused: only the body may settle it.
 */
#ifdef F_PROMISE_CANCEL
void f_promise_cancel() {
  const int num_arg = st_num_arg;
  svalue_t* args = sp - num_arg + 1;
  promise_t* promise = require_promise(args, "promise_cancel");
  if (promise->body_owned) {
    error("promise_cancel: promise belongs to an async function; only its body can settle it.\n");
  }
  int cancelled = 0;
  if (promise->state == PROMISE_PENDING) {
    svalue_t reason = {};
    if (num_arg > 1 && args[1].type == T_STRING && args[1].u.string != nullptr) {
      reason.type = T_STRING;
      reason.subtype = STRING_MALLOC;
      reason.u.string = string_copy(args[1].u.string, "promise_cancel reason");
    } else {
      reason.type = T_STRING;
      reason.subtype = STRING_CONSTANT;
      reason.u.string = "cancelled";
    }
    cancelled = promise_settle(promise, &reason, 1);
    if (cancelled) {
      /* Cancellation is a deliberate abandonment, not a failure nobody
       * handled: do not report it as an unhandled rejection on dealloc. */
      promise->handled = true;
    }
    if (reason.subtype == STRING_MALLOC) {
      free_string_svalue(&reason);
    }
  }
  pop_n_elems(num_arg);
  push_number(cancelled);
}
#endif
