/*
 * reclaim.c
 * loops through all variables in all objects looking for the possibility
 * of freeing up destructed objects (that are still hanging around because
 * of references) -- coded by Blackthorn@Genocide Feb. 1993
 */

#include "base/package_api.h"

#include "packages/core/reclaim.h"

#include <chrono>
#include <cstdint>
#include <unordered_set>
#include <vector>

#include "packages/core/call_out.h"
#include "vm/internal/base/function.h"
#include "vm/internal/base/promise.h"
#include "vm/internal/owner_runtime_coordinator.h"

namespace {

enum class ReclaimCompoundKind : uint8_t {
  kArray,
  kMapping,
  kFunction,
  kPromise,
};

struct ReclaimCompound {
  ReclaimCompoundKind kind;
  void* pointer;

  bool operator==(const ReclaimCompound& other) const {
    return kind == other.kind && pointer == other.pointer;
  }
};

struct ReclaimCompoundHash {
  size_t operator()(const ReclaimCompound& compound) const {
    auto pointer = reinterpret_cast<uintptr_t>(compound.pointer);
    return (pointer >> 4) ^ (static_cast<size_t>(compound.kind) << 1);
  }
};

struct ReclaimContext {
  std::vector<ReclaimCompound> pending;
  std::unordered_set<ReclaimCompound, ReclaimCompoundHash> visited;
  int cleaned = 0;
};

class ReclaimQuiesceScope {
 public:
  explicit ReclaimQuiesceScope(std::chrono::milliseconds timeout)
      : result_(vm_owner_recompile_quiesce_begin(timeout)) {}

  ReclaimQuiesceScope(const ReclaimQuiesceScope&) = delete;
  ReclaimQuiesceScope& operator=(const ReclaimQuiesceScope&) = delete;

  ~ReclaimQuiesceScope() {
    if (result_.ok) {
      vm_owner_recompile_quiesce_end(result_.epoch);
    }
  }

  bool ok() const {
    return result_.ok;
  }

 private:
  OwnerRecompileQuiesceResult result_;
};

void reclaim_svalue(svalue_t* value, ReclaimContext* context);

void enqueue(ReclaimCompoundKind kind, void* pointer, ReclaimContext* context) {
  if (pointer == nullptr) {
    return;
  }
  ReclaimCompound compound{kind, pointer};
  if (context->visited.insert(compound).second) {
    context->pending.push_back(compound);
  }
}

void reclaim_object_ref(object_t** object, promise_reclaim_object_role /*role*/, void* data) {
  auto* context = static_cast<ReclaimContext*>(data);
  if (object != nullptr && *object != nullptr && ((*object)->flags & O_DESTRUCTED)) {
    free_object(object, "reclaim_promise");
    *object = nullptr;
    context->cleaned++;
  }
}

void enqueue_function(funptr_t* function, void* data) {
  enqueue(ReclaimCompoundKind::kFunction, function, static_cast<ReclaimContext*>(data));
}

void reclaim_function(funptr_t* function, ReclaimContext* context) {
  if (function->hdr.owner != nullptr && (function->hdr.owner->flags & O_DESTRUCTED)) {
    /* Keep the owner/program reference pair symmetric. dealloc_funp() owns
     * the program decrement through local.prog. */
    funptr_detach_owner(function);
    context->cleaned++;
  }
  enqueue(ReclaimCompoundKind::kArray, function->hdr.args, context);
}

void reclaim_promise(promise_t* promise, ReclaimContext* context) {
  promise_reclaim_visitor_t visitor{
      .visit_svalue =
          [](svalue_t* value, void* data) {
            reclaim_svalue(value, static_cast<ReclaimContext*>(data));
          },
      .visit_object = reclaim_object_ref,
      .visit_funptr = enqueue_function,
      .data = context,
  };
  promise_visit_reclaimable_values(promise, visitor);
}

void reclaim_mapping(mapping_t* mapping, ReclaimContext* context) {
  if (mapping == nullptr) {
    return;
  }

  /* Destructed mapping keys must be unlinked rather than passed to
   * reclaim_svalue(), because changing a key in place would invalidate the
   * hash table. Other keys and all values are traversed through the same
   * iterative worklist as object variables. */
  mapping_node_t** previous;
  mapping_node_t* element;
  int bucket = mapping->table_size;
  do {
    previous = mapping->table + bucket;
    while ((element = *previous) != nullptr) {
      if (element->values[0].type == T_OBJECT && element->values[0].u.ob != nullptr &&
          (element->values[0].u.ob->flags & O_DESTRUCTED)) {
        free_object(&element->values[0].u.ob, "gc_mapping");
        element->values[0].u.ob = nullptr;
        if (!(*previous = element->next) && !mapping->table[bucket]) {
          mapping->unfilled++;
        }
        context->cleaned++;
        mapping->count--;
        total_mapping_nodes--;
        total_mapping_size -= sizeof(mapping_node_t);
        free_node(mapping, element);
        continue;
      }

      reclaim_svalue(element->values, context);
      reclaim_svalue(element->values + 1, context);
      previous = &element->next;
    }
  } while (bucket--);
}

void reclaim_svalue(svalue_t* value, ReclaimContext* context) {
  if (value == nullptr) {
    return;
  }
  switch (value->type) {
    case T_OBJECT:
      if (value->u.ob != nullptr && (value->u.ob->flags & O_DESTRUCTED)) {
        free_svalue(value, "reclaim_objects");
        *value = const0u;
        context->cleaned++;
      }
      break;
    case T_MAPPING:
      enqueue(ReclaimCompoundKind::kMapping, value->u.map, context);
      break;
    case T_ARRAY:
    case T_CLASS:
      enqueue(ReclaimCompoundKind::kArray, value->u.arr, context);
      break;
    case T_FUNCTION:
      enqueue(ReclaimCompoundKind::kFunction, value->u.fp, context);
      break;
    case T_PROMISE:
      enqueue(ReclaimCompoundKind::kPromise, value->u.prom, context);
      break;
    default:
      break;
  }
}

void drain_worklist(ReclaimContext* context) {
  while (!context->pending.empty()) {
    ReclaimCompound compound = context->pending.back();
    context->pending.pop_back();
    switch (compound.kind) {
      case ReclaimCompoundKind::kArray: {
        auto* array = static_cast<array_t*>(compound.pointer);
        for (int i = 0; i < array->size; ++i) {
          reclaim_svalue(&array->item[i], context);
        }
        break;
      }
      case ReclaimCompoundKind::kMapping:
        reclaim_mapping(static_cast<mapping_t*>(compound.pointer), context);
        break;
      case ReclaimCompoundKind::kFunction:
        reclaim_function(static_cast<funptr_t*>(compound.pointer), context);
        break;
      case ReclaimCompoundKind::kPromise:
        reclaim_promise(static_cast<promise_t*>(compound.pointer), context);
        break;
    }
  }
}

/* One incremental pass over obj_list, suspended between steps. */
struct ReclaimPass {
  bool active{false};
  object_t* cursor{nullptr}; /* next object to scan */
  ReclaimContext context;
  int64_t budget_us{0};
};

ReclaimPass g_reclaim_pass;

int64_t steady_now_us() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// Scans objects from the cursor until the budget elapses, returning true when
// the object list is exhausted.
bool reclaim_pass_scan_objects(ReclaimPass* pass, int64_t started_us) {
  object_t* object = pass->cursor;
  while (object != nullptr) {
    object_t* next = object->next_all;
    if (object->prog != nullptr) {
      for (int i = 0; i < static_cast<int>(object->variables.count); ++i) {
        reclaim_svalue(&object->variables.data[i], &pass->context);
      }
    }
    pass->cursor = next;
    object = next;
    if (pass->budget_us > 0 && steady_now_us() - started_us >= pass->budget_us) {
      /* Drain the worklist AND clear visited before yielding: between steps,
       * LPC may free a compound and allocate a new one at the same address, so
       * retaining raw pointers in visited across slices would falsely skip the
       * newly allocated container on a later step. */
      drain_worklist(&pass->context);
      pass->context.visited.clear();
      return pass->cursor == nullptr;
    }
  }
  return true;
}

void reclaim_promise_roots(ReclaimContext* context) {
  promise_reclaim_visitor_t visitor{
      .visit_svalue =
          [](svalue_t* value, void* data) {
            reclaim_svalue(value, static_cast<ReclaimContext*>(data));
          },
      .visit_object = reclaim_object_ref,
      .visit_funptr = enqueue_function,
      .data = context,
  };
  promise_visit_reclaim_roots(visitor);
  drain_worklist(context);
}

}  // namespace

bool reclaim_sliced_pass_active_for_test() {
  return g_reclaim_pass.active;
}

object_t* reclaim_sliced_cursor_for_test() {
  return g_reclaim_pass.active ? g_reclaim_pass.cursor : nullptr;
}

void reclaim_object_unlinked(object_t* object) {
  if (!g_reclaim_pass.active || g_reclaim_pass.cursor != object) {
    return;
  }
  /* The scan is parked on this object and destruct_object() is about to unlink
   * and free it; step over it now rather than resuming on freed memory. */
  g_reclaim_pass.cursor = object->next_all;
}

void reclaim_reset_sliced_pass() {
  g_reclaim_pass = ReclaimPass{};
}

int reclaim_objects(bool is_auto) {
  if (is_auto) {
    add_gametick_event(time_to_next_gametick(std::chrono::seconds(30 + random_number(30))),
                       TickEvent::callback_type([] {
                         return reclaim_objects(true);
                       }));
  }

  int64_t timeout_ms = CONFIG_INT(__RECOMPILE_OBJECT_QUIESCE_TIMEOUT_MS__);
  if (timeout_ms <= 0) {
    timeout_ms = 2000;
  }
  ReclaimQuiesceScope quiesce{std::chrono::milliseconds(timeout_ms)};
  if (!quiesce.ok()) {
    debug_message("reclaim_objects: owner runtime did not quiesce; skipping object scan\n");
    return 0;
  }

  int64_t budget_us = CONFIG_INT(__RC_RECLAIM_SLICE_BUDGET_US__);
  if (budget_us <= 0) {
    /* Classic behaviour: one uninterruptible pass. */
    reclaim_call_outs();
    ReclaimContext context;
    for (object_t* object = obj_list; object != nullptr; object = object->next_all) {
      if (object->prog == nullptr) {
        continue;
      }
      for (int i = 0; i < static_cast<int>(object->variables.count); ++i) {
        reclaim_svalue(&object->variables.data[i], &context);
      }
    }
    reclaim_promise_roots(&context);
    return context.cleaned;
  }

  /* Sliced: continue a pass already in flight, or start a new one. Only when a
   * fresh pass starts do we arm the next step; if a pass is already running
   * when the next auto tick arrives, let the in-flight pass carry on without
   * spawning a duplicate continuation timer. */
  const bool started_new_pass = !g_reclaim_pass.active;
  if (started_new_pass) {
    reclaim_call_outs();
    g_reclaim_pass = ReclaimPass{};
    g_reclaim_pass.active = true;
    g_reclaim_pass.cursor = obj_list;
    g_reclaim_pass.budget_us = budget_us;
  } else if (is_auto) {
    return g_reclaim_pass.context.cleaned;
  }

  auto const started_us = steady_now_us();
  if (!reclaim_pass_scan_objects(&g_reclaim_pass, started_us)) {
    add_gametick_event(0, TickEvent::callback_type([] {
                         reclaim_objects(false);
                       }));
    return g_reclaim_pass.context.cleaned;
  }

  reclaim_promise_roots(&g_reclaim_pass.context);
  int cleaned = g_reclaim_pass.context.cleaned;
  g_reclaim_pass = ReclaimPass{};
  return cleaned;
}
