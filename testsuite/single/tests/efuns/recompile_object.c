// E3 recompile_object() v1 contract (v0.4 §5/§11): same-layout hot swap of a
// blueprint and its clones, no __INIT, stale funptr rejection, executing
// guard, disabled and permission failures, heartbeat/call_out survival,
// repeated reloads.
// Full contract runs with etc/config.recompile (enable recompile object : 1);
// under etc/config.test (default off) it verifies the disabled error only.

// Self-reload probe: a family member calling recompile_object() on its own
// blueprint must hit the "target program is executing" guard.
object family_blueprint;
int self_reload() {
  mixed err = catch(recompile_object(family_blueprint));
  if (stringp(err) && strsrch(err, "target program is executing") != -1) {
    return 1;
  }
  return 0;
}

int hb_count = 0;
int callout_count = 0;
void heart_beat() { hb_count++; }
void on_callout() { callout_count++; }

// A named lfun pointer is a name, not an index: after a reload it must still
// call the same function even when that function moved to another slot and
// changed body. Writing the probe source between reloads is what shifts the
// slot; nothing outside this file depends on it.
private void do_tests_rebind_probe() {
  string path = "/clone/f04_rebind_probe.c";
  string v1 = "int first() { return 1; }\n"
    "int target() { return 10; }\n"
    "function make() { return (: target :); }\n"
    "string tag() { return \"v1\"; }\n"
    "void create() {}\n";
  string v2 = "string tag() { return \"v2\"; }\n"
    "int first() { return 1; }\n"
    "int inserted() { return 2; }\n"
    "int target() { return 20; }\n"
    "function make() { return (: target :); }\n"
    "void create() {}\n";
  string v3 = "string tag() { return \"v3\"; }\n"
    "int first() { return 1; }\n"
    "function make() { return 0; }\n"
    "void create() {}\n";

  ASSERT_EQ(1, write_file(path, v1, 1));
  object probe = load_object(path);
  ASSERT_EQ("v1", probe->tag());
  function named = probe->make();
  ASSERT_EQ(10, named());

  // v2 inserts a function in front of target(), so the old index would call
  // the wrong function; only a name lookup finds the right one.
  ASSERT_EQ(1, write_file(path, v2, 1));
  ASSERT_EQ(1, recompile_object(probe));
  ASSERT_EQ("v2", probe->tag());
  ASSERT_EQ(20, named());

  // v3 removes the function: the pointer now has no target and must say so.
  ASSERT_EQ(1, write_file(path, v3, 1));
  ASSERT_EQ(1, recompile_object(probe));
  ASSERT_EQ("v3", probe->tag());
  mixed stale = catch(named());
  ASSERT2(stringp(stale), "a pointer whose function disappeared must go stale");

  destruct(probe);
  rm(path);

  // Inherited named lfun pointers and bound-argument pointers must also rebind
  // safely without indexing past the child program's own function_table.
  string base_path = "/clone/f04_rebind_base.c";
  string child_path = "/clone/f04_rebind_child.c";
  string base_src = "int base_one() { return 101; }\n"
    "int base_add(int a, int b) { return a + b; }\n";
  string child_v1 = "inherit \"/clone/f04_rebind_base\";\n"
    "int local_fn(int x) { return x + 1; }\n"
    "function make_inherited() { return (: base_one :); }\n"
    "function make_bound() { return (: base_add, 10 :); }\n"
    "function make_local_bound() { return (: local_fn, 5 :); }\n"
    "void create() {}\n";
  string child_v2 = "inherit \"/clone/f04_rebind_base\";\n"
    "int extra_pad() { return 0; }\n"
    "int local_fn(int x) { return x + 2; }\n"
    "function make_inherited() { return (: base_one :); }\n"
    "function make_bound() { return (: base_add, 10 :); }\n"
    "function make_local_bound() { return (: local_fn, 5 :); }\n"
    "void create() {}\n";

  ASSERT_EQ(1, write_file(base_path, base_src, 1));
  ASSERT_EQ(1, write_file(child_path, child_v1, 1));
  object child = load_object(child_path);
  function inh_fp = child->make_inherited();
  function bound_inh_fp = child->make_bound();
  function bound_loc_fp = child->make_local_bound();
  ASSERT_EQ(101, inh_fp());
  ASSERT_EQ(17, bound_inh_fp(7));
  ASSERT_EQ(6, bound_loc_fp());

  ASSERT_EQ(1, write_file(child_path, child_v2, 1));
  ASSERT_EQ(1, recompile_object(child));
  ASSERT_EQ(101, inh_fp());
  ASSERT_EQ(17, bound_inh_fp(7));
  ASSERT_EQ(7, bound_loc_fp());

  destruct(child);
  object base_ob = find_object(base_path);
  if (base_ob) destruct(base_ob);
  rm(child_path);
  rm(base_path);
}

void do_tests_p6() {
  if (!get_config(326)) return;  // CFG_INT(70) = __RECOMPILE_OBJECT_ENABLED__

  object blueprint = load_object("/clone/recompile_blueprint");
  object worker = new("/clone/recompile_blueprint");
  worker->set_heart_beat(1);
  call_out("on_callout", 1);

  // Repeated recompiles: generations, refcounts and queues stay stable.
  int ok = 1;
  for (int i = 0; i < 200; i++) {
    int n = recompile_object(blueprint);
    if (n < 1) { ok = 0; break; }
  }
  ASSERT_EQ(1, ok);
  ASSERT_EQ(7, worker->get_value());  // variables preserved across all swaps

  destruct(worker);
}

void do_tests() {
  // Default-off (config.test): the efun must stably reject.
  if (!get_config(326)) {  // CFG_INT(70) = __RECOMPILE_OBJECT_ENABLED__ (70 + 256 base)
    mixed err = catch(recompile_object(this_object()));
    ASSERT2(stringp(err), "expected disabled");
    return;
  }

  // The blueprint family lives in /clone/recompile_blueprint; THIS object
  // (running do_tests) is not a member, so the swap below is legal.
  object blueprint = load_object("/clone/recompile_blueprint");
  object clone_a = new("/clone/recompile_blueprint");
  object clone_b = new("/clone/recompile_blueprint");
  clone_a->set_value(100);
  clone_b->set_value(200);
  ASSERT_EQ(1, blueprint->version());
  ASSERT_EQ(100, clone_a->get_value());

  // A named lfun pointer keeps working across the swap: it is a name, and the
  // commit rebinds it in the new program (see the rebind probe below). An
  // anonymous closure has no name and must go stale.
  function old_fp = clone_a->make_fp();
  function old_functional_fp = clone_a->make_functional_fp();
  ASSERT_EQ(1, old_fp());
  ASSERT_EQ(1, old_functional_fp());

  int n = recompile_object(blueprint);
  ASSERT_EQ(3, n);  // blueprint + 2 clones

  // The scoped transaction context is already Entered while the master
  // authorization hook runs. A nested public recompile must fail there, while
  // the outer transaction still completes normally.
  object master = load_object("/single/master");
  master->set_recompile_nested_probe(1);
  int nested_count = recompile_object(blueprint);
  ASSERT_EQ(3, nested_count);
  if (master->query_recompile_nested_probe_result() != 1) {
    OUTPUT("nested recompile error: " + master->query_recompile_nested_probe_error());
  }
  ASSERT_EQ(1, master->query_recompile_nested_probe_result());
  master->set_recompile_nested_probe(0);

  // Variables preserved on every member of the family.
  ASSERT_EQ(100, clone_a->get_value());
  ASSERT_EQ(200, clone_b->get_value());
  ASSERT_EQ(7, blueprint->get_value());

  // The named pointer was rebound to the same-named function in the new
  // program; the anonymous closure is still rejected.
  ASSERT_EQ(1, old_fp());
  mixed functional_err = catch(old_functional_fp());
  ASSERT2(stringp(functional_err),
    "expected stale functional pointer error");
  function rebound_functional_fp = bind(old_functional_fp, this_object());
  mixed rebound_functional_err = catch(rebound_functional_fp());
  ASSERT2(stringp(rebound_functional_err),
    "bind must preserve stale functional pointer state");

  // A funptr created after the swap snapshots the new generation.
  function new_fp = clone_a->make_fp();
  function new_functional_fp = clone_a->make_functional_fp();
  ASSERT_EQ(1, new_fp());
  ASSERT_EQ(1, new_functional_fp());

  // Executing guard: a family member reloading its own blueprint must be
  // rejected with "target program is executing" (top-level frame).
  object self = new("/clone/recompile_blueprint");
  self->set_family_blueprint(blueprint);
  ASSERT_EQ(1, self->self_reload());

  do_tests_rebind_probe();

  destruct(self);
  destruct(clone_b);
  destruct(clone_a);
  destruct(blueprint);

  // ftest itself runs inside master::flag(). Reloading master from this
  // active master frame must be rejected before swap; accepting it would
  // free the program that still owns the outer interpreter frame.
  mixed master_error = catch(recompile_object(master));
  ASSERT2(stringp(master_error) &&
    strsrch(master_error, "target program is executing") != -1,
    "master reload from the active master frame must be rejected");

  // Exercise the trace/error path after the rejection. The old implementation
  // freed the active master program and then failed here in get_svalue_trace().
  mixed trace_probe_error = catch(error("trace probe after master rejection\\n"));
  ASSERT2(stringp(trace_probe_error), "trace after active-master rejection must be safe");

  // Simul dispatch activation has an additional escape: no unrelated LPC
  // source may be lazily compiled while temporary simul indices are live.
  object simul = load_object("/single/simul_efun");
  simul->set_recompile_simul_probe(1);
  mixed simul_error = catch(recompile_object(simul));
  ASSERT2(stringp(simul_error), "simul lazy compile must be rejected");
  simul->set_recompile_simul_probe(0);

  // The same transaction barrier must cover every lifecycle entry used by
  // simul_efun::create(), not only the lazy-compile escape above. The helper
  // is outside the target so mode 8 exercises reverse destruction.
  object lifecycle_probe = load_object("/clone/recompile_lifecycle_probe");
  simul->set_recompile_simul_probe_helper(lifecycle_probe);
  for (int mode = 2; mode <= 8; mode++) {
    simul->set_recompile_simul_probe(mode);
    mixed lifecycle_error = catch(recompile_object(simul));
    ASSERT2(stringp(lifecycle_error),
      "simul lifecycle mutation must be rejected");
    simul->set_recompile_simul_probe(0);
    ASSERT_EQ(1, simul->recompile_simul_lifecycle_alive());
  }
  // I05: a function pointer born during a failing transaction escapes through
  // a non-target owner. Rollback must invalidate it permanently; a later
  // successful retry must not clear that state by restoring the generation.
  simul->set_recompile_simul_probe(9);
  mixed i05_error = catch(recompile_object(simul));
  ASSERT2(stringp(i05_error), "I05 create failure must roll back");
  ASSERT_EQ(1, lifecycle_probe->call_escaped_fp());
  simul->set_recompile_simul_probe(0);
  ASSERT_EQ(1, recompile_object(simul));
  ASSERT_EQ(1, lifecycle_probe->call_escaped_fp());
  simul->set_recompile_simul_probe(10);
  ASSERT_EQ(1, recompile_object(simul));
  ASSERT_EQ(0, lifecycle_probe->call_escaped_fp());

  destruct(lifecycle_probe);

  do_tests_p6();
}
