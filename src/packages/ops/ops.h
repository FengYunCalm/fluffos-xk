/* this file was manually generated -- don't delete it */

/*
 * eoperators.c
 */
void f_ge(void);
void f_le(void);
void f_lt(void);
void f_gt(void);
void f_and(void);
void f_and_eq(void);
void f_div_eq(void);
void f_eq(void);
void f_lsh(void);
void f_lsh_eq(void);
void f_mod_eq(void);
void f_mult_eq(void);
void f_ne(void);
void f_or(void);
void f_or_eq(void);
void f_parse_command(void);
void f_range(int);
void f_extract_range(int);
void f_rsh(void);
void f_rsh_eq(void);
void f_simul_efun(void);
void f_sub_eq(void);
void f_switch(void);
void f_xor(void);
void f_xor_eq(void);
void f_function_constructor(void);
void f_sscanf(void);

/*
 * Compound-assignment bodies, applied to a destination the caller has already
 * resolved (the standalone F_*_EQ opcodes pop the lvalue and call these, the
 * fused stores pass a local or global slot straight in). The right-hand side is
 * *sp; the result is left in *sp for the rvalue form.
 */
void add_eq_slot(svalue_t*, bool, int);
void and_eq_slot(svalue_t*);
void div_eq_slot(svalue_t*);
void lsh_eq_slot(svalue_t*);
void mod_eq_slot(svalue_t*);
void mult_eq_slot(svalue_t*);
void or_eq_slot(svalue_t*);
void rsh_eq_slot(svalue_t*);
void sub_eq_slot(svalue_t*);
void xor_eq_slot(svalue_t*);
