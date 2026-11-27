#include "base/std.h"

#include "base/internal/tracing.h"
#include "vm/context.h"
#include "vm/vm.h"
#include "vm/internal/base/machine.h"
#include "vm/internal/base/object.h"
#include "vm/internal/recompile.h"
#include "vm/internal/base/promise.h"
#include "vm/internal/lpc_vm_profile.h"
#include "compiler/internal/lex.h"  // for instrs, FIXME

#include "packages/core/replace_program.h"
#include "backward.hpp"

void initialize_funp_header(funptr_t* fp, short type, object_t* owner, bool retain_owner_ref) {
  fp->hdr.ref = 1;
  fp->hdr.type = type;
  fp->hdr.owner = owner;
  fp->hdr.args = nullptr;
  fp->hdr.owner_gen = owner ? owner->prog_generation : 0;
  fp->hdr.state = funptr_hdr_t::lifecycle_state::Live;
  fp->hdr.registry_linked = false;
  fp->hdr.registry_prev = nullptr;
  fp->hdr.registry_next = nullptr;
  fp->hdr.birth_context = nullptr;
  fp->hdr.birth_prev = nullptr;
  fp->hdr.birth_next = nullptr;
  fp->hdr.transaction_pin_context = nullptr;
  fp->hdr.transaction_pin_prev = nullptr;
  fp->hdr.transaction_pin_next = nullptr;
  if (owner && retain_owner_ref) {
    add_ref(owner, "initialize_funp_header");
  }
}

void funptr_unlink(funptr_t* fp) noexcept {
  if (!fp || !fp->hdr.registry_linked) {
    return;
  }
  object_t* owner = fp->hdr.owner;
  if (fp->hdr.registry_prev) {
    fp->hdr.registry_prev->hdr.registry_next = fp->hdr.registry_next;
  } else if (owner && owner->funptr_registry_head == fp) {
    owner->funptr_registry_head = fp->hdr.registry_next;
  }
  if (fp->hdr.registry_next) {
    fp->hdr.registry_next->hdr.registry_prev = fp->hdr.registry_prev;
  }
  fp->hdr.registry_linked = false;
  fp->hdr.registry_prev = nullptr;
  fp->hdr.registry_next = nullptr;
}

void funptr_register(funptr_t* fp) noexcept {
  if (!fp || fp->hdr.registry_linked) {
    return;
  }
  object_t* owner = fp->hdr.owner;
  if (owner) {
    fp->hdr.registry_prev = nullptr;
    fp->hdr.registry_next = owner->funptr_registry_head;
    if (fp->hdr.registry_next) {
      fp->hdr.registry_next->hdr.registry_prev = fp;
    }
    owner->funptr_registry_head = fp;
    fp->hdr.registry_linked = true;
  }

  auto* context = vm_recompile_execution_context();
  if (context && context->phase() == RecompileExecutionPhase::Swapped) {
    if (fp->hdr.state == funptr_hdr_t::lifecycle_state::Live) {
      fp->hdr.state = funptr_hdr_t::lifecycle_state::StagedBorn;
    }
    context->record_funptr_birth(fp);
  }
}

void funptr_detach_owner(funptr_t* fp) noexcept {
  if (!fp || !fp->hdr.owner) {
    return;
  }
  funptr_unlink(fp);
  object_t* owner = fp->hdr.owner;
  fp->hdr.owner = nullptr;
  free_object(&owner, "reclaim_objects");
}

void funptr_detach_all_for_object(object_t* owner) noexcept {
  if (!owner) {
    return;
  }
  while (owner->funptr_registry_head) {
    funptr_t* fp = owner->funptr_registry_head;
    funptr_unlink(fp);
    fp->hdr.owner = nullptr;
  }
}

// Named function pointers are values, not handles: `(: foo :)` written twice
// must compare equal and be findable with member_array(). Anonymous closures
// stay distinct, and bound arguments make two pointers different values.
bool funptr_same_value(const funptr_t* a, const funptr_t* b) {
  if (a == b) {
    return true;
  }
  if (a->hdr.type != b->hdr.type || a->hdr.owner != b->hdr.owner) {
    return false;
  }
  if (a->hdr.args != nullptr || b->hdr.args != nullptr) {
    return false;
  }
  switch (a->hdr.type & FP_MASK) {
    case FP_LOCAL:
      return a->f.local.index == b->f.local.index && a->f.local.prog == b->f.local.prog;
    case FP_SIMUL:
      return a->f.simul.index == b->f.simul.index && a->f.simul.prog == b->f.simul.prog;
    case FP_EFUN:
      return a->f.efun.index == b->f.efun.index;
    default:
      // FP_FUNCTIONAL / FP_ANONYMOUS / variable pointers keep handle identity.
      return false;
  }
}

void dealloc_funp(funptr_t* fp) {
  funptr_unlink(fp);
  program_t* prog = nullptr;

  switch (fp->hdr.type) {
    case FP_LOCAL | FP_NOT_BINDABLE:
      /* E3 P2: decrement the creation-time program, never the owner's
       * current program (recompile_object() may have swapped it). */
      prog = fp->f.local.prog;
      break;
    case FP_FUNCTIONAL:
    case FP_FUNCTIONAL | FP_NOT_BINDABLE:
      prog = fp->f.functional.prog;
      break;
  }

  if (fp->hdr.owner) {
    free_object(&fp->hdr.owner, "free_funp");
  }
  if (fp->hdr.args) {
    free_array(fp->hdr.args);
  }

  if (prog) {
    prog->func_ref--;
    debug(d_flag, "subtr func ref /%s: now %i\n", prog->filename, prog->func_ref);
    if (!prog->func_ref && !prog->ref) {
      deallocate_program(prog);
    }
  }

  FREE(fp);
}

void free_funp(funptr_t* fp) {
  fp->hdr.ref--;
  if (fp->hdr.ref > 0) {
    return;
  }
  dealloc_funp(fp);
}

void push_refed_funp(funptr_t* fp) {
  STACK_INC;
  sp->type = T_FUNCTION;
  sp->u.fp = fp;
}

void push_funp(funptr_t* fp) {
  STACK_INC;
  sp->type = T_FUNCTION;
  sp->u.fp = fp;
  fp->hdr.ref++;
}

/* num_arg args are on the stack, and the args from the array vec should be
 * put in front of them.  This is so that the order of arguments is logical.
 *
 * evaluate( (: f, a :), b) -> f(a,b) and not f(b, a) which would happen
 * if we simply pushed the args from vec at this point.  (Note that the
 * old function pointers are broken in this regard)
 */
int merge_arg_lists(int num_arg, array_t* arr, int start) {
  int num_arr_arg = arr->size - start;
  svalue_t* sptr;

  if (num_arr_arg) {
    CHECK_STACK_OVERFLOW(num_arr_arg);
    sptr = (sp += num_arr_arg);
    if (num_arg) {
      /* We need to do some stack movement so that the order
         of arguments is logical */
      while (num_arg--) {
        *sptr = *(sptr - num_arr_arg);
        sptr--;
      }
    }
    num_arg = arr->size;
    while (--num_arg >= start) {
      assign_svalue_no_free(sptr--, &arr->item[num_arg]);
    }
    /* could just return num_arr_arg if num_arg is 0 but .... -Sym */
    return (sp - sptr);
  }
  return num_arg;
}

/* A named function pointer is a value: `(: foo :)` written twice must be the
 * same pointer, or == / member_array() / mapping keys disagree about it. Named,
 * unbound pointers are therefore interned in their owner's registry; bound
 * arguments and closures are always fresh. */
static funptr_t* intern_named_funp(funptr_t* fresh) {
  object_t* owner = fresh->hdr.owner;
  if (owner == nullptr || fresh->hdr.args != nullptr) {
    return fresh;
  }
  const short kind = fresh->hdr.type;
  for (funptr_t* it = owner->funptr_registry_head; it != nullptr; it = it->hdr.registry_next) {
    if (it == fresh || it->hdr.type != kind || it->hdr.args != nullptr ||
        it->hdr.state != funptr_hdr_t::lifecycle_state::Live) {
      continue;
    }
    bool same = false;
    switch (kind & FP_MASK) {
      case FP_LOCAL:
        same = it->f.local.index == fresh->f.local.index && it->f.local.prog == fresh->f.local.prog;
        break;
      case FP_SIMUL:
        same = it->f.simul.index == fresh->f.simul.index && it->f.simul.prog == fresh->f.simul.prog;
        break;
      case FP_EFUN:
        same = it->f.efun.index == fresh->f.efun.index && it->f.efun.prog == fresh->f.efun.prog;
        break;
      default:
        break;
    }
    if (!same) {
      continue;
    }
    it->hdr.ref++;
    // The duplicate never entered the registry; release the owner reference and
    // program func_ref it acquired while being built.
    dealloc_funp(fresh);
    return it;
  }
  return fresh;
}

funptr_t* make_efun_funp(int opcode, svalue_t* args) {
  funptr_t* fp;

  fp = reinterpret_cast<funptr_t*>(DMALLOC(sizeof(funptr_t), TAG_FUNP, "make_efun_funp"));
  initialize_funp_header(fp, FP_EFUN, current_object);

  fp->f.efun.index = opcode;
  // An efun pointer is not tied to a program; keep the slot deterministic so
  // value comparison and interning never read stale bytes.
  fp->f.efun.prog = nullptr;

  if (args->type == T_ARRAY) {
    fp->hdr.args = args->u.arr;
    args->u.arr->ref++;
  } else {
    fp->hdr.args = nullptr;
  }

  funptr_register(fp);
  return intern_named_funp(fp);
}

funptr_t* make_lfun_funp(int index, svalue_t* args) {
  funptr_t* fp;
  int newindex;

  if (replace_program_pending(current_object)) {
    error(
        "cannot bind an lfun fp to an object with a pending "
        "replace_program()\n");
  }

  fp = reinterpret_cast<funptr_t*>(DMALLOC(sizeof(funptr_t), TAG_FUNP, "make_lfun_funp"));
  initialize_funp_header(fp, FP_LOCAL | FP_NOT_BINDABLE, current_object);

  /* E3 P2: snapshot the creation-time program and generation. The program
   * pointer is the func_ref accounting object for this funptr. */
  fp->f.local.prog = fp->hdr.owner->prog;
  fp->f.local.prog->func_ref++;
  debug(d_flag, "add func ref /%s: now %i\n", fp->f.local.prog->filename,
        fp->f.local.prog->func_ref);

  newindex = index + function_index_offset;
  if (current_object->prog->function_flags[newindex] & FUNC_ALIAS) {
    newindex = current_object->prog->function_flags[newindex] & ~FUNC_ALIAS;
  }
  fp->f.local.index = newindex;

  if (args->type == T_ARRAY) {
    fp->hdr.args = args->u.arr;
    args->u.arr->ref++;
  } else {
    fp->hdr.args = nullptr;
  }

  funptr_register(fp);
  return intern_named_funp(fp);
}

funptr_t* make_simul_funp(int index, svalue_t* args) {
  funptr_t* fp;

  fp = reinterpret_cast<funptr_t*>(DMALLOC(sizeof(funptr_t), TAG_FUNP, "make_simul_funp"));
  initialize_funp_header(fp, FP_SIMUL, current_object);

  fp->f.simul.index = index;
  // A simul_efun pointer is identified by its index alone (the simul_efun
  // program is global), so the program slot stays null.
  fp->f.simul.prog = nullptr;

  if (args->type == T_ARRAY) {
    fp->hdr.args = args->u.arr;
    args->u.arr->ref++;
  } else {
    fp->hdr.args = nullptr;
  }

  funptr_register(fp);
  return intern_named_funp(fp);
}

funptr_t* make_functional_funp(short num_arg, short num_local, short len, svalue_t* args,
                               int flag) {
  funptr_t* fp;

  if (replace_program_pending(current_object)) {
    error(
        "cannot bind a functional to an object with a pending "
        "replace_program()\n");
  }

  fp = reinterpret_cast<funptr_t*>(DMALLOC(sizeof(funptr_t), TAG_FUNP, "make_functional_funp"));
  initialize_funp_header(fp, FP_FUNCTIONAL + flag, current_object);

  current_prog->func_ref++;
  debug(d_flag, "add func ref /%s: now %i\n", current_prog->filename, current_prog->func_ref);

  fp->f.functional.prog = current_prog;
  fp->f.functional.offset = pc - current_prog->program;
  fp->f.functional.num_arg = num_arg;
  fp->f.functional.num_local = num_local;
  fp->f.functional.fio = function_index_offset;
  fp->f.functional.vio = variable_index_offset;
  pc += len;

  if (args && args->type == T_ARRAY) {
    fp->hdr.args = args->u.arr;
    args->u.arr->ref++;
    fp->f.functional.num_arg += args->u.arr->size;
  } else {
    fp->hdr.args = nullptr;
  }

  md_record_ref_journal(PTR_TO_NODET(fp), true, 1, "make_functional_funp");
  funptr_register(fp);
  return fp;
}

typedef void (*func_t)(void);
extern func_t efun_table[];

svalue_t* call_function_pointer(funptr_t* funp, int num_arg) {
  array_t* v;

  lpc_vm_profile_record_function_pointer_dispatch(funp->hdr.type == FP_EFUN);

  if (!funp->hdr.owner || (funp->hdr.owner->flags & O_DESTRUCTED)) {
    error("Owner (/%s) of function pointer is destructed.\n",
          (funp->hdr.owner ? funp->hdr.owner->obname : "(null)"));
  }
  if (funp->hdr.state == funptr_hdr_t::lifecycle_state::Invalid) {
    error("stale function pointer: the target program was recompiled\n");
  }
  switch (funp->hdr.type & FP_MASK) {
    case FP_LOCAL:
    case FP_FUNCTIONAL:
      if (funp->hdr.owner_gen != funp->hdr.owner->prog_generation) {
        error("stale function pointer: the target program was recompiled\n");
      }
      break;
  }
  setup_fake_frame(funp);
  if ((v = funp->hdr.args)) {
    check_for_destr(v);
    num_arg = merge_arg_lists(num_arg, v, 0);
  }

  switch (funp->hdr.type) {
    case FP_SIMUL:
      call_simul_efun(funp->f.simul.index, num_arg);
      break;
    case FP_EFUN: {
      int i, def;
      fp = sp - num_arg + 1;

      i = funp->f.efun.index;
      if (num_arg == instrs[i].min_arg - 1 && ((def = instrs[i].Default) != DEFAULT_NONE)) {
        if (def == DEFAULT_THIS_OBJECT) {
          push_object(current_object);
        } else {
          push_number(def);
        }
        num_arg++;
      } else if (num_arg < instrs[i].min_arg) {
        error("Too few arguments to efun %s in efun pointer.\n", query_instr_name(i));
      } else if (num_arg > instrs[i].max_arg && instrs[i].max_arg != -1) {
        error("Too many arguments to efun %s in efun pointer.\n", query_instr_name(i));
      }
      /* possibly we should add TRACE, OPC, etc here;
         also on eval_cost here, which is ok for just 1 efun */
      {
        int j, n = num_arg;
        st_num_arg = num_arg;

        if (n >= 4 || instrs[i].max_arg == -1) {
          n = instrs[i].min_arg;
        }

        for (j = 0; j < n; j++) {
          CHECK_TYPES(sp - num_arg + j + 1, instrs[i].type[j], j + 1, i);
        }

        {
          ScopedTracer _efun_tracer(instrs[i].name, EventCategory::LPC_EFUN, [&] {
            json trace_context = {};

            json args = json::array();
            for (int i = st_num_arg; i > 0; i--) {
              args.push_back(svalue_to_json_summary(sp - i + 1));
            }
            trace_context["args"] = args;
            return trace_context;
          });

          (*efun_table[i - EFUN_BASE])();
        }

        free_svalue(&apply_ret_value, "call_function_pointer");
        if (instrs[i].ret_type == TYPE_NOVALUE) {
          apply_ret_value = const0;
        } else {
          apply_ret_value = *sp--;
        }
        remove_fake_frame();
        return &apply_ret_value;
      }
    }
    case FP_LOCAL | FP_NOT_BINDABLE: {
      function_t* func;

      /* E3 P2: the generation check above runs before fake-frame setup, so
       * this index is never re-resolved against a swapped owner program. The
       * old program stays alive via local.prog's func_ref for deallocation. */
      if (current_object->prog->function_flags[funp->f.local.index] &
          (FUNC_PROTOTYPE | FUNC_UNDEFINED)) {
        error("Undefined lfun pointer called: %s\n",
              function_name(current_object->prog, funp->f.local.index));
      }
      /* Function-pointer calls must fill default arguments like a direct
       * call -- `(: foo :)()` used to run foo with zeros instead of its
       * declared defaults. Fill BEFORE fp is set: the helpers push the
       * missing values as ordinary arguments. Resolve aliases here too;
       * the aliased entry carries the async flag and the default-argument
       * contract of the implementation that will actually run. */
      bool local_is_async = false;
      {
        auto* cprog = current_object->prog;
        int roff = funp->f.local.index;
        if (cprog->function_flags[roff] & FUNC_ALIAS) {
          roff = cprog->function_flags[roff] & ~FUNC_ALIAS;
        }
        auto const resolved_flags = cprog->function_flags[roff];
        local_is_async = (resolved_flags & FUNC_ASYNC) != 0;
        auto result = get_function_at_index(cprog, roff);
        if (result.first != nullptr) {
          num_arg = fill_default_args(result.first, &result.first->function_table[result.second],
                                      resolved_flags, num_arg);
        }
      }

      fp = sp - num_arg + 1;

      push_control_stack(FRAME_FUNCTION);
      vm_context_set_current_program(vm_context(), funp->hdr.owner->prog);

      vm_context_set_caller_type(vm_context(), ORIGIN_LOCAL);

      csp->num_local_variables = num_arg;
      func = setup_new_frame(funp->f.local.index);

      if (local_is_async) {
        run_async_function(current_prog->program + func->address, func);
      } else {
        call_program(current_prog, func->address);
      }
      break;
    }
    case FP_FUNCTIONAL:
    case FP_FUNCTIONAL | FP_NOT_BINDABLE: {
      fp = sp - num_arg + 1;
      push_control_stack(FRAME_FUNP);
      vm_context_set_current_program(vm_context(), funp->f.functional.prog);
      csp->fr.funp = funp;

      vm_context_set_caller_type(vm_context(), ORIGIN_FUNCTIONAL);

      setup_variables(num_arg, funp->f.functional.num_local, funp->f.functional.num_arg);

      vm_context_set_inherit_offsets(vm_context(), funp->f.functional.fio, funp->f.functional.vio);
      call_program(funp->f.functional.prog, funp->f.functional.offset);
      break;
    }
    default:
      error("Unsupported function pointer type.\n");
  }
  free_svalue(&apply_ret_value, "call_function_pointer");
  apply_ret_value = *sp--;
  remove_fake_frame();
  return &apply_ret_value;
}

svalue_t* safe_call_function_pointer(funptr_t* funp, int num_arg) {
  svalue_t* ret;

  error_context_t econ;
  save_context(&econ);
  try {
    ret = call_function_pointer(funp, num_arg);
  } catch (const char*) {
    restore_context(&econ);
    /* condition was restored to where it was when we came in */
    pop_n_elems(num_arg);
    ret = nullptr;
  }
  pop_context(&econ);
  return ret;
}
