#include "base/package_api.h"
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
 * awaits it cannot lose it; a driver shutdown simply runs the timer callbacks
 * before the process exits.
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

  add_walltime_event(std::chrono::milliseconds(milliseconds), TickEvent::callback_type([promise] {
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
 * promise_timeout(promise, ms, reason): reject `promise` when it is still
 * pending after `ms` milliseconds.
 *
 * The rejection is what a timeout means for the awaiting code: it throws.
 * A pending async function body cannot be settled from outside, so a promise
 * owned by a running async function is refused here. The timer keeps its own
 * reference and is released when it fires.
 */
void f_promise_timeout() {
  const int num_arg = st_num_arg;
  svalue_t* args = sp - num_arg + 1;
  promise_t* promise = require_promise(args, "promise_timeout");
  const LPC_INT milliseconds = args[1].u.number;
  if (milliseconds < 0) {
    error("promise_timeout: the delay cannot be negative.\n");
  }
  if (promise->body_owned) {
    error("promise_timeout: promise belongs to an async function; only its body can settle it.\n");
  }
  if (promise->state != PROMISE_PENDING) {
    error("promise_timeout: promise is already settled.\n");
  }

  // The reason is copied: the argument slot may be gone long before the timer
  // fires.
  const bool has_reason = num_arg > 2;
  std::string reason_text = "timeout";
  if (has_reason) {
    if (args[2].type == T_STRING) {
      reason_text.assign(args[2].u.string, SVALUE_STRLEN(&args[2]));
    } else {
      reason_text = "timeout";
    }
  }

  promise->ref++;                       /* the timer below holds this reference */
  promise_register_async_root(promise); /* and it must be visible to the memory checker */
  add_walltime_event(
      std::chrono::milliseconds(milliseconds), TickEvent::callback_type([promise, reason_text] {
        if (promise->state == PROMISE_PENDING) {
          svalue_t reason = {};
          reason.type = T_STRING;
          reason.subtype = STRING_MALLOC;
          reason.u.string = string_copy(reason_text.c_str(), "promise_timeout reason");
          promise_settle(promise, &reason, 1);
          free_svalue(&reason, "promise_timeout reason");
        }
        promise_unregister_async_root(promise);
        free_promise(promise);
      }));

  pop_n_elems(num_arg);
  // Returning the promise gives the caller its own reference: the call site
  // may hold the same promise in a variable already.
  promise->ref++;
  push_refed_promise(promise);
}
#endif
