/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison implementation for Yacc-like parsers in C

   Copyright (C) 1984, 1989-1990, 2000-2015, 2018-2021 Free Software Foundation,
   Inc.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.  */

/* As a special exception, you may create a larger work that contains
   part or all of the Bison parser skeleton and distribute that work
   under terms of your choice, so long as that work isn't itself a
   parser generator using the skeleton or a modified version thereof
   as a parser skeleton.  Alternatively, if you modify or redistribute
   the parser skeleton itself, you may (at your option) remove this
   special exception, which will cause the skeleton and the resulting
   Bison output files to be licensed under the GNU General Public
   License without this special exception.

   This special exception was added by the Free Software Foundation in
   version 2.2 of Bison.  */

/* C LALR(1) parser skeleton written by Richard Stallman, by
   simplifying the original so-called "semantic" parser.  */

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

/* All symbols defined below should begin with yy or YY, to avoid
   infringing on user name space.  This should be done even for local
   variables, as they might otherwise be expanded by user macros.
   There are some unavoidable exceptions within include files to
   define necessary library symbols; they are noted "INFRINGES ON
   USER NAME SPACE" below.  */

/* Identify Bison output, and Bison version.  */
#define YYBISON 30802

/* Bison version string.  */
#define YYBISON_VERSION "3.8.2"

/* Skeleton name.  */
#define YYSKELETON_NAME "yacc.c"

/* Pure parsers.  */
#define YYPURE 0

/* Push parsers.  */
#define YYPUSH 0

/* Pull parsers.  */
#define YYPULL 1




/* First part of user prologue.  */
#line 18 "src/compiler/internal/grammar.y"

#include "base/std.h"

#include "compiler/internal/grammar_rules.h"
#include "packages_missing_efuns.autogen.h"
#include "vm/vm.h"
#include "vm/internal/base/machine.h"
#include "compiler/internal/compiler.h"
#include "compiler/internal/lex.h"
#include "compiler/internal/scratchpad.h"
#include "compiler/internal/generate.h"
#include "include/opcodes_extra.h"

extern char *outp;

/*
 * This is the grammar definition of LPC, and its parse tree generator.
 */

/* down to one global :)
   bits:
      SWITCH_CONTEXT     - we're inside a switch
      LOOP_CONTEXT       - we're inside a loop
      SWITCH_STRINGS     - a string case has been found
      SWITCH_NUMBERS     - a non-zero numeric case has been found
      SWITCH_RANGES      - a range has been found
      SWITCH_DEFAULT     - a default has been found
 */
int context;
int num_refs;
int func_present;
int compiling_async_function;
/*
 * bison & yacc don't prototype this in y.tab.h
 */
int yyparse (void);

static const char *missing_efun_package(const char *name) {
  for (const auto &entry : missing_efuns) {
    if (entry.name == nullptr) break;
    if (strcmp(entry.name, name) == 0) return entry.package;
  }
  return nullptr;
}


#line 118 "src/compiler/internal/grammar.autogen.cc"

# ifndef YY_CAST
#  ifdef __cplusplus
#   define YY_CAST(Type, Val) static_cast<Type> (Val)
#   define YY_REINTERPRET_CAST(Type, Val) reinterpret_cast<Type> (Val)
#  else
#   define YY_CAST(Type, Val) ((Type) (Val))
#   define YY_REINTERPRET_CAST(Type, Val) ((Type) (Val))
#  endif
# endif
# ifndef YY_NULLPTR
#  if defined __cplusplus
#   if 201103L <= __cplusplus
#    define YY_NULLPTR nullptr
#   else
#    define YY_NULLPTR 0
#   endif
#  else
#   define YY_NULLPTR ((void*)0)
#  endif
# endif

#include "grammar.autogen.h"
/* Symbol kind.  */
enum yysymbol_kind_t
{
  YYSYMBOL_YYEMPTY = -2,
  YYSYMBOL_YYEOF = 0,                      /* "end of file"  */
  YYSYMBOL_YYerror = 1,                    /* error  */
  YYSYMBOL_YYUNDEF = 2,                    /* "invalid token"  */
  YYSYMBOL_L_STRING = 3,                   /* L_STRING  */
  YYSYMBOL_L_NUMBER = 4,                   /* L_NUMBER  */
  YYSYMBOL_L_REAL = 5,                     /* L_REAL  */
  YYSYMBOL_L_TEMPLATE_HEAD = 6,            /* L_TEMPLATE_HEAD  */
  YYSYMBOL_L_TEMPLATE_MIDDLE = 7,          /* L_TEMPLATE_MIDDLE  */
  YYSYMBOL_L_TEMPLATE_TAIL = 8,            /* L_TEMPLATE_TAIL  */
  YYSYMBOL_L_BASIC_TYPE = 9,               /* L_BASIC_TYPE  */
  YYSYMBOL_L_TYPE_MODIFIER = 10,           /* L_TYPE_MODIFIER  */
  YYSYMBOL_L_DEFINED_NAME = 11,            /* L_DEFINED_NAME  */
  YYSYMBOL_L_IDENTIFIER = 12,              /* L_IDENTIFIER  */
  YYSYMBOL_L_EFUN = 13,                    /* L_EFUN  */
  YYSYMBOL_L_INC = 14,                     /* L_INC  */
  YYSYMBOL_L_DEC = 15,                     /* L_DEC  */
  YYSYMBOL_L_ASSIGN = 16,                  /* L_ASSIGN  */
  YYSYMBOL_L_LAND = 17,                    /* L_LAND  */
  YYSYMBOL_L_LOR = 18,                     /* L_LOR  */
  YYSYMBOL_L_QUESTION_QUESTION = 19,       /* L_QUESTION_QUESTION  */
  YYSYMBOL_L_LSH = 20,                     /* L_LSH  */
  YYSYMBOL_L_RSH = 21,                     /* L_RSH  */
  YYSYMBOL_L_ORDER = 22,                   /* L_ORDER  */
  YYSYMBOL_L_NOT = 23,                     /* L_NOT  */
  YYSYMBOL_L_IF = 24,                      /* L_IF  */
  YYSYMBOL_L_ELSE = 25,                    /* L_ELSE  */
  YYSYMBOL_L_SWITCH = 26,                  /* L_SWITCH  */
  YYSYMBOL_L_CASE = 27,                    /* L_CASE  */
  YYSYMBOL_L_DEFAULT = 28,                 /* L_DEFAULT  */
  YYSYMBOL_L_RANGE = 29,                   /* L_RANGE  */
  YYSYMBOL_L_DOT_DOT_DOT = 30,             /* L_DOT_DOT_DOT  */
  YYSYMBOL_L_WHILE = 31,                   /* L_WHILE  */
  YYSYMBOL_L_DO = 32,                      /* L_DO  */
  YYSYMBOL_L_FOR = 33,                     /* L_FOR  */
  YYSYMBOL_L_FOREACH = 34,                 /* L_FOREACH  */
  YYSYMBOL_L_IN = 35,                      /* L_IN  */
  YYSYMBOL_L_BREAK = 36,                   /* L_BREAK  */
  YYSYMBOL_L_CONTINUE = 37,                /* L_CONTINUE  */
  YYSYMBOL_L_RETURN = 38,                  /* L_RETURN  */
  YYSYMBOL_L_ARROW = 39,                   /* L_ARROW  */
  YYSYMBOL_L_DOT = 40,                     /* L_DOT  */
  YYSYMBOL_L_INHERIT = 41,                 /* L_INHERIT  */
  YYSYMBOL_L_COLON_COLON = 42,             /* L_COLON_COLON  */
  YYSYMBOL_L_OPTIONAL_DOT = 43,            /* L_OPTIONAL_DOT  */
  YYSYMBOL_L_DOT_OPTIONAL = 44,            /* L_DOT_OPTIONAL  */
  YYSYMBOL_L_ARRAY_OPEN = 45,              /* L_ARRAY_OPEN  */
  YYSYMBOL_L_MAPPING_OPEN = 46,            /* L_MAPPING_OPEN  */
  YYSYMBOL_L_FUNCTION_OPEN = 47,           /* L_FUNCTION_OPEN  */
  YYSYMBOL_L_NEW_FUNCTION_OPEN = 48,       /* L_NEW_FUNCTION_OPEN  */
  YYSYMBOL_L_SSCANF = 49,                  /* L_SSCANF  */
  YYSYMBOL_L_CATCH = 50,                   /* L_CATCH  */
  YYSYMBOL_L_ACATCH = 51,                  /* L_ACATCH  */
  YYSYMBOL_L_AWAIT = 52,                   /* L_AWAIT  */
  YYSYMBOL_L_ARRAY = 53,                   /* L_ARRAY  */
  YYSYMBOL_L_PROMISE = 54,                 /* L_PROMISE  */
  YYSYMBOL_L_REF = 55,                     /* L_REF  */
  YYSYMBOL_L_PARSE_COMMAND = 56,           /* L_PARSE_COMMAND  */
  YYSYMBOL_L_TIME_EXPRESSION = 57,         /* L_TIME_EXPRESSION  */
  YYSYMBOL_L_CLASS = 58,                   /* L_CLASS  */
  YYSYMBOL_L_NEW = 59,                     /* L_NEW  */
  YYSYMBOL_L_PARAMETER = 60,               /* L_PARAMETER  */
  YYSYMBOL_L_TREE = 61,                    /* L_TREE  */
  YYSYMBOL_L_PREPROCESSOR_COMMAND = 62,    /* L_PREPROCESSOR_COMMAND  */
  YYSYMBOL_LOWER_THAN_ELSE = 63,           /* LOWER_THAN_ELSE  */
  YYSYMBOL_64_ = 64,                       /* '?'  */
  YYSYMBOL_65_ = 65,                       /* '|'  */
  YYSYMBOL_66_ = 66,                       /* '^'  */
  YYSYMBOL_67_ = 67,                       /* '&'  */
  YYSYMBOL_L_EQ = 68,                      /* L_EQ  */
  YYSYMBOL_L_NE = 69,                      /* L_NE  */
  YYSYMBOL_70_ = 70,                       /* '<'  */
  YYSYMBOL_71_ = 71,                       /* '+'  */
  YYSYMBOL_72_ = 72,                       /* '-'  */
  YYSYMBOL_73_ = 73,                       /* '*'  */
  YYSYMBOL_74_ = 74,                       /* '%'  */
  YYSYMBOL_75_ = 75,                       /* '/'  */
  YYSYMBOL_76_ = 76,                       /* '~'  */
  YYSYMBOL_77_ = 77,                       /* ';'  */
  YYSYMBOL_78_ = 78,                       /* '('  */
  YYSYMBOL_79_ = 79,                       /* ')'  */
  YYSYMBOL_80_ = 80,                       /* ':'  */
  YYSYMBOL_81_ = 81,                       /* ','  */
  YYSYMBOL_82_ = 82,                       /* '{'  */
  YYSYMBOL_83_ = 83,                       /* '}'  */
  YYSYMBOL_84_ = 84,                       /* '$'  */
  YYSYMBOL_85_ = 85,                       /* '['  */
  YYSYMBOL_86_ = 86,                       /* ']'  */
  YYSYMBOL_YYACCEPT = 87,                  /* $accept  */
  YYSYMBOL_all = 88,                       /* all  */
  YYSYMBOL_program = 89,                   /* program  */
  YYSYMBOL_possible_semi_colon = 90,       /* possible_semi_colon  */
  YYSYMBOL_inheritance = 91,               /* inheritance  */
  YYSYMBOL_real = 92,                      /* real  */
  YYSYMBOL_number = 93,                    /* number  */
  YYSYMBOL_optional_star = 94,             /* optional_star  */
  YYSYMBOL_block_or_semi = 95,             /* block_or_semi  */
  YYSYMBOL_identifier = 96,                /* identifier  */
  YYSYMBOL_function = 97,                  /* function  */
  YYSYMBOL_98_1 = 98,                      /* $@1  */
  YYSYMBOL_99_2 = 99,                      /* @2  */
  YYSYMBOL_def = 100,                      /* def  */
  YYSYMBOL_modifier_change = 101,          /* modifier_change  */
  YYSYMBOL_member_name = 102,              /* member_name  */
  YYSYMBOL_member_name_list = 103,         /* member_name_list  */
  YYSYMBOL_member_list = 104,              /* member_list  */
  YYSYMBOL_105_3 = 105,                    /* $@3  */
  YYSYMBOL_type_decl = 106,                /* type_decl  */
  YYSYMBOL_107_4 = 107,                    /* @4  */
  YYSYMBOL_new_local_name = 108,           /* new_local_name  */
  YYSYMBOL_atomic_type = 109,              /* atomic_type  */
  YYSYMBOL_opt_atomic_type = 110,          /* opt_atomic_type  */
  YYSYMBOL_basic_type = 111,               /* basic_type  */
  YYSYMBOL_arg_type = 112,                 /* arg_type  */
  YYSYMBOL_optional_default_arg_value = 113, /* optional_default_arg_value  */
  YYSYMBOL_new_arg = 114,                  /* new_arg  */
  YYSYMBOL_argument = 115,                 /* argument  */
  YYSYMBOL_argument_list = 116,            /* argument_list  */
  YYSYMBOL_type_modifier_list = 117,       /* type_modifier_list  */
  YYSYMBOL_type = 118,                     /* type  */
  YYSYMBOL_cast = 119,                     /* cast  */
  YYSYMBOL_opt_basic_type = 120,           /* opt_basic_type  */
  YYSYMBOL_name_list = 121,                /* name_list  */
  YYSYMBOL_new_name = 122,                 /* new_name  */
  YYSYMBOL_block = 123,                    /* block  */
  YYSYMBOL_124_5 = 124,                    /* @5  */
  YYSYMBOL_decl_block = 125,               /* decl_block  */
  YYSYMBOL_local_declarations = 126,       /* local_declarations  */
  YYSYMBOL_127_6 = 127,                    /* $@6  */
  YYSYMBOL_new_local_def = 128,            /* new_local_def  */
  YYSYMBOL_single_new_local_def = 129,     /* single_new_local_def  */
  YYSYMBOL_single_new_local_def_with_init = 130, /* single_new_local_def_with_init  */
  YYSYMBOL_local_name_list = 131,          /* local_name_list  */
  YYSYMBOL_local_declaration_statement = 132, /* local_declaration_statement  */
  YYSYMBOL_133_7 = 133,                    /* $@7  */
  YYSYMBOL_block_statements = 134,         /* block_statements  */
  YYSYMBOL_statement = 135,                /* statement  */
  YYSYMBOL_while = 136,                    /* while  */
  YYSYMBOL_137_8 = 137,                    /* $@8  */
  YYSYMBOL_do = 138,                       /* do  */
  YYSYMBOL_139_9 = 139,                    /* $@9  */
  YYSYMBOL_for = 140,                      /* for  */
  YYSYMBOL_141_10 = 141,                   /* $@10  */
  YYSYMBOL_foreach_var = 142,              /* foreach_var  */
  YYSYMBOL_foreach_vars = 143,             /* foreach_vars  */
  YYSYMBOL_foreach = 144,                  /* foreach  */
  YYSYMBOL_145_11 = 145,                   /* $@11  */
  YYSYMBOL_for_expr = 146,                 /* for_expr  */
  YYSYMBOL_first_for_expr = 147,           /* first_for_expr  */
  YYSYMBOL_switch = 148,                   /* switch  */
  YYSYMBOL_149_12 = 149,                   /* $@12  */
  YYSYMBOL_switch_block = 150,             /* switch_block  */
  YYSYMBOL_case = 151,                     /* case  */
  YYSYMBOL_case_label = 152,               /* case_label  */
  YYSYMBOL_constant = 153,                 /* constant  */
  YYSYMBOL_comma_expr = 154,               /* comma_expr  */
  YYSYMBOL_ref = 155,                      /* ref  */
  YYSYMBOL_expr0 = 156,                    /* expr0  */
  YYSYMBOL_return = 157,                   /* return  */
  YYSYMBOL_expr_list = 158,                /* expr_list  */
  YYSYMBOL_expr_list_node = 159,           /* expr_list_node  */
  YYSYMBOL_expr_list2 = 160,               /* expr_list2  */
  YYSYMBOL_expr_list3 = 161,               /* expr_list3  */
  YYSYMBOL_expr_list4 = 162,               /* expr_list4  */
  YYSYMBOL_assoc_pair = 163,               /* assoc_pair  */
  YYSYMBOL_lvalue = 164,                   /* lvalue  */
  YYSYMBOL_l_new_function_open = 165,      /* l_new_function_open  */
  YYSYMBOL_expr4 = 166,                    /* expr4  */
  YYSYMBOL_167_13 = 167,                   /* @13  */
  YYSYMBOL_168_14 = 168,                   /* @14  */
  YYSYMBOL_expr_or_block = 169,            /* expr_or_block  */
  YYSYMBOL_catch = 170,                    /* catch  */
  YYSYMBOL_171_15 = 171,                   /* @15  */
  YYSYMBOL_acatch = 172,                   /* acatch  */
  YYSYMBOL_173_16 = 173,                   /* @16  */
  YYSYMBOL_tree = 174,                     /* tree  */
  YYSYMBOL_175_17 = 175,                   /* @17  */
  YYSYMBOL_sscanf = 176,                   /* sscanf  */
  YYSYMBOL_parse_command = 177,            /* parse_command  */
  YYSYMBOL_time_expression = 178,          /* time_expression  */
  YYSYMBOL_179_18 = 179,                   /* @18  */
  YYSYMBOL_lvalue_list = 180,              /* lvalue_list  */
  YYSYMBOL_string = 181,                   /* string  */
  YYSYMBOL_string_like = 182,              /* string_like  */
  YYSYMBOL_template_literal = 183,         /* template_literal  */
  YYSYMBOL_template_parts = 184,           /* template_parts  */
  YYSYMBOL_string_con1 = 185,              /* string_con1  */
  YYSYMBOL_string_con2 = 186,              /* string_con2  */
  YYSYMBOL_class_init = 187,               /* class_init  */
  YYSYMBOL_opt_class_init = 188,           /* opt_class_init  */
  YYSYMBOL_function_call = 189,            /* function_call  */
  YYSYMBOL_190_19 = 190,                   /* @19  */
  YYSYMBOL_191_20 = 191,                   /* @20  */
  YYSYMBOL_192_21 = 192,                   /* @21  */
  YYSYMBOL_193_22 = 193,                   /* @22  */
  YYSYMBOL_194_23 = 194,                   /* @23  */
  YYSYMBOL_195_24 = 195,                   /* @24  */
  YYSYMBOL_196_25 = 196,                   /* @25  */
  YYSYMBOL_efun_override = 197,            /* efun_override  */
  YYSYMBOL_function_name = 198,            /* function_name  */
  YYSYMBOL_cond = 199,                     /* cond  */
  YYSYMBOL_optional_else_part = 200        /* optional_else_part  */
};
typedef enum yysymbol_kind_t yysymbol_kind_t;




#ifdef short
# undef short
#endif

/* On compilers that do not define __PTRDIFF_MAX__ etc., make sure
   <limits.h> and (if available) <stdint.h> are included
   so that the code can choose integer types of a good width.  */

#ifndef __PTRDIFF_MAX__
# include <limits.h> /* INFRINGES ON USER NAME SPACE */
# if defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stdint.h> /* INFRINGES ON USER NAME SPACE */
#  define YY_STDINT_H
# endif
#endif

/* Narrow types that promote to a signed type and that can represent a
   signed or unsigned integer of at least N bits.  In tables they can
   save space and decrease cache pressure.  Promoting to a signed type
   helps avoid bugs in integer arithmetic.  */

#ifdef __INT_LEAST8_MAX__
typedef __INT_LEAST8_TYPE__ yytype_int8;
#elif defined YY_STDINT_H
typedef int_least8_t yytype_int8;
#else
typedef signed char yytype_int8;
#endif

#ifdef __INT_LEAST16_MAX__
typedef __INT_LEAST16_TYPE__ yytype_int16;
#elif defined YY_STDINT_H
typedef int_least16_t yytype_int16;
#else
typedef short yytype_int16;
#endif

/* Work around bug in HP-UX 11.23, which defines these macros
   incorrectly for preprocessor constants.  This workaround can likely
   be removed in 2023, as HPE has promised support for HP-UX 11.23
   (aka HP-UX 11i v2) only through the end of 2022; see Table 2 of
   <https://h20195.www2.hpe.com/V2/getpdf.aspx/4AA4-7673ENW.pdf>.  */
#ifdef __hpux
# undef UINT_LEAST8_MAX
# undef UINT_LEAST16_MAX
# define UINT_LEAST8_MAX 255
# define UINT_LEAST16_MAX 65535
#endif

#if defined __UINT_LEAST8_MAX__ && __UINT_LEAST8_MAX__ <= __INT_MAX__
typedef __UINT_LEAST8_TYPE__ yytype_uint8;
#elif (!defined __UINT_LEAST8_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST8_MAX <= INT_MAX)
typedef uint_least8_t yytype_uint8;
#elif !defined __UINT_LEAST8_MAX__ && UCHAR_MAX <= INT_MAX
typedef unsigned char yytype_uint8;
#else
typedef short yytype_uint8;
#endif

#if defined __UINT_LEAST16_MAX__ && __UINT_LEAST16_MAX__ <= __INT_MAX__
typedef __UINT_LEAST16_TYPE__ yytype_uint16;
#elif (!defined __UINT_LEAST16_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST16_MAX <= INT_MAX)
typedef uint_least16_t yytype_uint16;
#elif !defined __UINT_LEAST16_MAX__ && USHRT_MAX <= INT_MAX
typedef unsigned short yytype_uint16;
#else
typedef int yytype_uint16;
#endif

#ifndef YYPTRDIFF_T
# if defined __PTRDIFF_TYPE__ && defined __PTRDIFF_MAX__
#  define YYPTRDIFF_T __PTRDIFF_TYPE__
#  define YYPTRDIFF_MAXIMUM __PTRDIFF_MAX__
# elif defined PTRDIFF_MAX
#  ifndef ptrdiff_t
#   include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  endif
#  define YYPTRDIFF_T ptrdiff_t
#  define YYPTRDIFF_MAXIMUM PTRDIFF_MAX
# else
#  define YYPTRDIFF_T long
#  define YYPTRDIFF_MAXIMUM LONG_MAX
# endif
#endif

#ifndef YYSIZE_T
# ifdef __SIZE_TYPE__
#  define YYSIZE_T __SIZE_TYPE__
# elif defined size_t
#  define YYSIZE_T size_t
# elif defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  define YYSIZE_T size_t
# else
#  define YYSIZE_T unsigned
# endif
#endif

#define YYSIZE_MAXIMUM                                  \
  YY_CAST (YYPTRDIFF_T,                                 \
           (YYPTRDIFF_MAXIMUM < YY_CAST (YYSIZE_T, -1)  \
            ? YYPTRDIFF_MAXIMUM                         \
            : YY_CAST (YYSIZE_T, -1)))

#define YYSIZEOF(X) YY_CAST (YYPTRDIFF_T, sizeof (X))


/* Stored state numbers (used for stacks). */
typedef yytype_int16 yy_state_t;

/* State numbers in computations.  */
typedef int yy_state_fast_t;

#ifndef YY_
# if defined YYENABLE_NLS && YYENABLE_NLS
#  if ENABLE_NLS
#   include <libintl.h> /* INFRINGES ON USER NAME SPACE */
#   define YY_(Msgid) dgettext ("bison-runtime", Msgid)
#  endif
# endif
# ifndef YY_
#  define YY_(Msgid) Msgid
# endif
#endif


#ifndef YY_ATTRIBUTE_PURE
# if defined __GNUC__ && 2 < __GNUC__ + (96 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_PURE __attribute__ ((__pure__))
# else
#  define YY_ATTRIBUTE_PURE
# endif
#endif

#ifndef YY_ATTRIBUTE_UNUSED
# if defined __GNUC__ && 2 < __GNUC__ + (7 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_UNUSED __attribute__ ((__unused__))
# else
#  define YY_ATTRIBUTE_UNUSED
# endif
#endif

/* Suppress unused-variable warnings by "using" E.  */
#if ! defined lint || defined __GNUC__
# define YY_USE(E) ((void) (E))
#else
# define YY_USE(E) /* empty */
#endif

/* Suppress an incorrect diagnostic about yylval being uninitialized.  */
#if defined __GNUC__ && ! defined __ICC && 406 <= __GNUC__ * 100 + __GNUC_MINOR__
# if __GNUC__ * 100 + __GNUC_MINOR__ < 407
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")
# else
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")              \
    _Pragma ("GCC diagnostic ignored \"-Wmaybe-uninitialized\"")
# endif
# define YY_IGNORE_MAYBE_UNINITIALIZED_END      \
    _Pragma ("GCC diagnostic pop")
#else
# define YY_INITIAL_VALUE(Value) Value
#endif
#ifndef YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_END
#endif
#ifndef YY_INITIAL_VALUE
# define YY_INITIAL_VALUE(Value) /* Nothing. */
#endif

#if defined __cplusplus && defined __GNUC__ && ! defined __ICC && 6 <= __GNUC__
# define YY_IGNORE_USELESS_CAST_BEGIN                          \
    _Pragma ("GCC diagnostic push")                            \
    _Pragma ("GCC diagnostic ignored \"-Wuseless-cast\"")
# define YY_IGNORE_USELESS_CAST_END            \
    _Pragma ("GCC diagnostic pop")
#endif
#ifndef YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_END
#endif


#ifdef NDEBUG
# define YY_ASSERT(E) ((void) (0 && (E)))
#else
# include <assert.h> /* INFRINGES ON USER NAME SPACE */
# define YY_ASSERT(E) assert (E)
#endif


#if 1

/* The parser invokes alloca or malloc; define the necessary symbols.  */

# ifdef YYSTACK_ALLOC
   /* Pacify GCC's 'empty if-body' warning.  */
#  define YYSTACK_FREE(Ptr) do { /* empty */; } while (0)
#  ifndef YYSTACK_ALLOC_MAXIMUM
    /* The OS might guarantee only one guard page at the bottom of the stack,
       and a page size can be as small as 4096 bytes.  So we cannot safely
       invoke alloca (N) if N exceeds 4096.  Use a slightly smaller number
       to allow for a few compiler-allocated temporary stack slots.  */
#   define YYSTACK_ALLOC_MAXIMUM 4032 /* reasonable circa 2006 */
#  endif
# else
#  define YYSTACK_ALLOC YYMALLOC
#  define YYSTACK_FREE YYFREE
#  ifndef YYSTACK_ALLOC_MAXIMUM
#   define YYSTACK_ALLOC_MAXIMUM YYSIZE_MAXIMUM
#  endif
#  if (defined __cplusplus && ! defined EXIT_SUCCESS \
       && ! ((defined YYMALLOC || defined malloc) \
             && (defined YYFREE || defined free)))
#   include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
#   ifndef EXIT_SUCCESS
#    define EXIT_SUCCESS 0
#   endif
#  endif
#  ifndef YYMALLOC
#   define YYMALLOC malloc
#   if ! defined malloc && ! defined EXIT_SUCCESS
void *malloc (YYSIZE_T); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
#  ifndef YYFREE
#   define YYFREE free
#   if ! defined free && ! defined EXIT_SUCCESS
void free (void *); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
# endif
# define YYCOPY_NEEDED 1
#endif /* 1 */

#if (! defined yyoverflow \
     && (! defined __cplusplus \
         || (defined YYSTYPE_IS_TRIVIAL && YYSTYPE_IS_TRIVIAL)))

/* A type that is properly aligned for any stack member.  */
union yyalloc
{
  yy_state_t yyss_alloc;
  YYSTYPE yyvs_alloc;
};

/* The size of the maximum gap between one aligned stack and the next.  */
# define YYSTACK_GAP_MAXIMUM (YYSIZEOF (union yyalloc) - 1)

/* The size of an array large to enough to hold all stacks, each with
   N elements.  */
# define YYSTACK_BYTES(N) \
     ((N) * (YYSIZEOF (yy_state_t) + YYSIZEOF (YYSTYPE)) \
      + YYSTACK_GAP_MAXIMUM)

# define YYCOPY_NEEDED 1

/* Relocate STACK from its old location to the new one.  The
   local variables YYSIZE and YYSTACKSIZE give the old and new number of
   elements in the stack, and YYPTR gives the new location of the
   stack.  Advance YYPTR to a properly aligned location for the next
   stack.  */
# define YYSTACK_RELOCATE(Stack_alloc, Stack)                           \
    do                                                                  \
      {                                                                 \
        YYPTRDIFF_T yynewbytes;                                         \
        YYCOPY (&yyptr->Stack_alloc, Stack, yysize);                    \
        Stack = &yyptr->Stack_alloc;                                    \
        yynewbytes = yystacksize * YYSIZEOF (*Stack) + YYSTACK_GAP_MAXIMUM; \
        yyptr += yynewbytes / YYSIZEOF (*yyptr);                        \
      }                                                                 \
    while (0)

#endif

#if defined YYCOPY_NEEDED && YYCOPY_NEEDED
/* Copy COUNT objects from SRC to DST.  The source and destination do
   not overlap.  */
# ifndef YYCOPY
#  if defined __GNUC__ && 1 < __GNUC__
#   define YYCOPY(Dst, Src, Count) \
      __builtin_memcpy (Dst, Src, YY_CAST (YYSIZE_T, (Count)) * sizeof (*(Src)))
#  else
#   define YYCOPY(Dst, Src, Count)              \
      do                                        \
        {                                       \
          YYPTRDIFF_T yyi;                      \
          for (yyi = 0; yyi < (Count); yyi++)   \
            (Dst)[yyi] = (Src)[yyi];            \
        }                                       \
      while (0)
#  endif
# endif
#endif /* !YYCOPY_NEEDED */

/* YYFINAL -- State number of the termination state.  */
#define YYFINAL  3
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   2230

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  87
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  114
/* YYNRULES -- Number of rules.  */
#define YYNRULES  289
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  546

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   320


/* YYTRANSLATE(TOKEN-NUM) -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex, with out-of-bounds checking.  */
#define YYTRANSLATE(YYX)                                \
  (0 <= (YYX) && (YYX) <= YYMAXUTOK                     \
   ? YY_CAST (yysymbol_kind_t, yytranslate[YYX])        \
   : YYSYMBOL_YYUNDEF)

/* YYTRANSLATE[TOKEN-NUM] -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex.  */
static const yytype_int8 yytranslate[] =
{
       0,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,    84,    74,    67,     2,
      78,    79,    73,    71,    81,    72,     2,    75,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,    80,    77,
      70,     2,     2,    64,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,    85,     2,    86,    66,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,    82,    65,    83,    76,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      15,    16,    17,    18,    19,    20,    21,    22,    23,    24,
      25,    26,    27,    28,    29,    30,    31,    32,    33,    34,
      35,    36,    37,    38,    39,    40,    41,    42,    43,    44,
      45,    46,    47,    48,    49,    50,    51,    52,    53,    54,
      55,    56,    57,    58,    59,    60,    61,    62,    63,    68,
      69
};

#if YYDEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,   244,   244,   248,   249,   252,   254,   258,   262,   266,
     270,   271,   275,   282,   283,   287,   288,   292,   293,   292,
     298,   299,   323,   324,   325,   329,   346,   359,   360,   363,
     365,   365,   370,   370,   375,   376,   386,   387,   391,   400,
     409,   417,   418,   422,   423,   427,   428,   432,   433,   454,
     460,   468,   481,   485,   486,   513,   524,   538,   541,   558,
     566,   573,   575,   581,   582,   586,   619,   675,   674,   686,
     686,   686,   690,   695,   694,   713,   731,   765,   776,   808,
     813,   824,   823,   838,   842,   849,   856,   864,   876,   877,
     878,   879,   880,   881,   886,   890,   912,   925,   924,   938,
     937,   951,   950,   975,   996,  1006,  1023,  1028,  1039,  1038,
    1058,  1061,  1065,  1070,  1079,  1078,  1117,  1123,  1130,  1136,
    1143,  1159,  1173,  1186,  1202,  1216,  1231,  1235,  1239,  1243,
    1247,  1251,  1259,  1263,  1267,  1271,  1275,  1279,  1283,  1289,
    1298,  1302,  1306,  1310,  1314,  1321,  1325,  1332,  1333,  1337,
    1364,  1434,  1439,  1463,  1469,  1475,  1481,  1506,  1510,  1533,
    1555,  1569,  1613,  1650,  1654,  1658,  1828,  1922,  2002,  2006,
    2108,  2129,  2150,  2172,  2182,  2191,  2202,  2226,  2248,  2269,
    2270,  2271,  2272,  2273,  2274,  2278,  2288,  2322,  2325,  2329,
    2336,  2340,  2347,  2352,  2365,  2369,  2373,  2380,  2390,  2408,
    2415,  2535,  2536,  2543,  2544,  2617,  2635,  2640,  2639,  2669,
    2697,  2729,  2738,  2743,  2748,  2759,  2763,  2770,  2777,  2781,
    2785,  2830,  2886,  2887,  2891,  2892,  2893,  2895,  2894,  2951,
    2989,  3084,  3107,  3116,  3128,  3135,  3145,  3144,  3159,  3158,
    3177,  3176,  3195,  3205,  3214,  3225,  3224,  3239,  3244,  3258,
    3270,  3271,  3272,  3278,  3291,  3303,  3307,  3319,  3320,  3324,
    3331,  3332,  3339,  3350,  3353,  3362,  3361,  3375,  3374,  3405,
    3440,  3459,  3458,  3599,  3598,  3672,  3671,  3723,  3722,  3774,
    3773,  3804,  3824,  3840,  3841,  3857,  3872,  3887,  3921,  3925
};
#endif

/** Accessing symbol of state STATE.  */
#define YY_ACCESSING_SYMBOL(State) YY_CAST (yysymbol_kind_t, yystos[State])

#if 1
/* The user-facing name of the symbol whose (internal) number is
   YYSYMBOL.  No bounds checking.  */
static const char *yysymbol_name (yysymbol_kind_t yysymbol) YY_ATTRIBUTE_UNUSED;

static const char *
yysymbol_name (yysymbol_kind_t yysymbol)
{
  static const char *const yy_sname[] =
  {
  "end of file", "error", "invalid token", "L_STRING", "L_NUMBER",
  "L_REAL", "L_TEMPLATE_HEAD", "L_TEMPLATE_MIDDLE", "L_TEMPLATE_TAIL",
  "L_BASIC_TYPE", "L_TYPE_MODIFIER", "L_DEFINED_NAME", "L_IDENTIFIER",
  "L_EFUN", "L_INC", "L_DEC", "L_ASSIGN", "L_LAND", "L_LOR",
  "L_QUESTION_QUESTION", "L_LSH", "L_RSH", "L_ORDER", "L_NOT", "L_IF",
  "L_ELSE", "L_SWITCH", "L_CASE", "L_DEFAULT", "L_RANGE", "L_DOT_DOT_DOT",
  "L_WHILE", "L_DO", "L_FOR", "L_FOREACH", "L_IN", "L_BREAK", "L_CONTINUE",
  "L_RETURN", "L_ARROW", "L_DOT", "L_INHERIT", "L_COLON_COLON",
  "L_OPTIONAL_DOT", "L_DOT_OPTIONAL", "L_ARRAY_OPEN", "L_MAPPING_OPEN",
  "L_FUNCTION_OPEN", "L_NEW_FUNCTION_OPEN", "L_SSCANF", "L_CATCH",
  "L_ACATCH", "L_AWAIT", "L_ARRAY", "L_PROMISE", "L_REF",
  "L_PARSE_COMMAND", "L_TIME_EXPRESSION", "L_CLASS", "L_NEW",
  "L_PARAMETER", "L_TREE", "L_PREPROCESSOR_COMMAND", "LOWER_THAN_ELSE",
  "'?'", "'|'", "'^'", "'&'", "L_EQ", "L_NE", "'<'", "'+'", "'-'", "'*'",
  "'%'", "'/'", "'~'", "';'", "'('", "')'", "':'", "','", "'{'", "'}'",
  "'$'", "'['", "']'", "$accept", "all", "program", "possible_semi_colon",
  "inheritance", "real", "number", "optional_star", "block_or_semi",
  "identifier", "function", "$@1", "@2", "def", "modifier_change",
  "member_name", "member_name_list", "member_list", "$@3", "type_decl",
  "@4", "new_local_name", "atomic_type", "opt_atomic_type", "basic_type",
  "arg_type", "optional_default_arg_value", "new_arg", "argument",
  "argument_list", "type_modifier_list", "type", "cast", "opt_basic_type",
  "name_list", "new_name", "block", "@5", "decl_block",
  "local_declarations", "$@6", "new_local_def", "single_new_local_def",
  "single_new_local_def_with_init", "local_name_list",
  "local_declaration_statement", "$@7", "block_statements", "statement",
  "while", "$@8", "do", "$@9", "for", "$@10", "foreach_var",
  "foreach_vars", "foreach", "$@11", "for_expr", "first_for_expr",
  "switch", "$@12", "switch_block", "case", "case_label", "constant",
  "comma_expr", "ref", "expr0", "return", "expr_list", "expr_list_node",
  "expr_list2", "expr_list3", "expr_list4", "assoc_pair", "lvalue",
  "l_new_function_open", "expr4", "@13", "@14", "expr_or_block", "catch",
  "@15", "acatch", "@16", "tree", "@17", "sscanf", "parse_command",
  "time_expression", "@18", "lvalue_list", "string", "string_like",
  "template_literal", "template_parts", "string_con1", "string_con2",
  "class_init", "opt_class_init", "function_call", "@19", "@20", "@21",
  "@22", "@23", "@24", "@25", "efun_override", "function_name", "cond",
  "optional_else_part", YY_NULLPTR
  };
  return yy_sname[yysymbol];
}
#endif

#define YYPACT_NINF (-421)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-284)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
    -421,    59,    63,  -421,    58,  -421,  -421,    24,  -421,  -421,
      28,     5,  -421,  -421,  -421,  -421,    18,    73,   142,  -421,
     108,   140,  -421,  -421,  -421,   312,   144,   177,  -421,    18,
      74,   207,   130,   185,   190,   193,  -421,  -421,  -421,     1,
    -421,     5,   -36,    18,  -421,  -421,   330,     5,  -421,  1830,
     204,   312,  -421,  -421,  -421,  -421,  -421,   271,  -421,   269,
    -421,  -421,  1830,   254,    98,   122,   260,   364,   364,  1830,
     312,  1274,   630,  1830,  -421,   239,  -421,  -421,  1830,  -421,
     242,  -421,   280,  -421,   291,  -421,  1830,  1830,  1032,   301,
    -421,  -421,   329,  1830,   364,  2128,   265,   316,   209,  -421,
    -421,  -421,  -421,  -421,  -421,  -421,   216,  -421,   207,  -421,
     306,   320,   186,   373,  -421,     6,  1830,   438,   312,   322,
    -421,    50,  1350,  -421,   147,  -421,  -421,  -421,  2114,   249,
    -421,   324,  2017,   344,   369,  -421,   323,  2128,   306,  1830,
     -30,   -30,  -421,  1830,   -30,   389,  1830,   370,  -421,  -421,
     129,  1830,     5,   149,  -421,   312,  -421,  -421,  1830,  1830,
    1830,  1830,  1830,  1830,  1830,  1830,  1830,  1830,  1830,  1830,
    1830,  1830,  1830,  1830,  1830,  1830,  -421,  -421,  1830,   372,
    1830,   312,   312,    46,   368,  1426,  -421,  -421,  -421,  -421,
    -421,  -421,  -421,    33,     5,  -421,   375,    21,  -421,  -421,
    2128,  1830,  -421,  -421,  -421,   186,  1502,  -421,  -421,  -421,
     383,  1190,  1830,   384,   706,   387,  1830,  1898,  1830,  -421,
    -421,  -421,  -421,  1916,  -421,   410,  1502,   160,  -421,   175,
     388,  -421,  1830,  -421,   366,  1238,  1156,   282,   282,   215,
    2034,   596,  1074,  1392,   241,   241,   215,   272,   272,  -421,
    -421,  -421,  2128,  -421,   346,   390,  -421,  1830,  -421,  1830,
    1830,    -9,  1502,  1502,  -421,   417,  -421,  -421,   286,     5,
     438,   392,   393,  -421,  -421,  2128,  -421,  -421,  -421,  2128,
    1830,   220,   782,  1830,  -421,  -421,   396,  -421,   391,  -421,
     229,  1830,   397,  1830,  -421,   -42,    86,    17,   478,   399,
     406,   407,   398,    10,  -421,   312,   413,   418,  -421,   370,
    -421,  1934,  -421,    14,   419,   420,   421,  -421,   422,   436,
     439,   440,  1584,  -421,  -421,  -421,  -421,   782,   432,   782,
    -421,  -421,  -421,  -421,  -421,   169,  -421,  -421,  1999,   270,
     287,  -421,  -421,  -421,  2128,  -421,  1502,  -421,  -421,   554,
    -421,  1830,  -421,    88,  -421,  -421,  -421,   449,  -421,  -421,
    -421,  -421,  -421,  -421,     5,  -421,  -421,   364,   442,   782,
    1830,  1830,  1830,   950,  1108,   294,  -421,  -421,  -421,   174,
       5,  -421,  -421,  -421,  -421,  1830,  -421,   312,  -421,  1502,
     443,  1830,  -421,    96,   127,  -421,  1502,  1830,  -421,   437,
    -421,  -421,   293,   299,   311,   488,     5,   515,  -421,  -421,
     455,   462,  -421,  -421,  -421,   463,   501,  -421,   417,   465,
     470,  1934,   469,  -421,   472,  -421,   134,  -421,  -421,   473,
     363,  -421,   950,  -421,  -421,   475,   417,  1830,  1666,   294,
    1830,   545,     5,  -421,   491,  1830,  -421,  -421,  -421,   492,
     547,   493,   950,  1830,  -421,  2128,   496,  -421,  2098,  1830,
    -421,  -421,  2128,  -421,   950,  -421,  -421,  -421,   314,  1748,
    -421,  2128,  -421,   264,   497,   499,   950,   107,   500,  -421,
     866,  -421,  -421,  -421,  -421,   572,   155,   575,   577,   155,
      25,   520,   511,  -421,     5,   866,   514,   866,   950,  -421,
     503,  -421,  -421,   992,    72,  -421,   133,   133,   133,   133,
     133,   133,   133,   133,   133,   133,   133,   133,   133,   133,
     507,  -421,  -421,  -421,  -421,  -421,  -421,  -421,   518,   133,
     345,   345,   263,   672,  1316,  1468,   256,   256,   263,   290,
     290,  -421,  -421,  -421,  -421,  -421
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_int16 yydefact[] =
{
       4,     0,    57,     1,    57,    22,    20,     5,    24,    23,
      62,    10,    58,     6,     3,    36,     0,    37,     0,    25,
      43,     0,    61,    59,    11,     0,     0,    63,   260,     0,
       0,   257,    42,    39,    40,     0,    44,    15,    16,    65,
      21,    10,     0,     0,     7,   261,     0,    10,    32,     0,
       0,     0,    64,   258,   259,    39,    40,     0,    29,     0,
       9,     8,     0,   227,   204,   205,     0,     0,     0,     0,
       0,     0,     0,     0,   201,     0,   236,   238,     0,   147,
       0,   245,     0,   206,   240,   148,     0,     0,     0,     0,
     184,   183,     0,     0,     0,    66,     0,     0,   179,   224,
     225,   226,   180,   181,   182,   250,   222,   251,   249,   203,
       0,     0,    42,    65,    38,    42,     0,     0,     0,     0,
     271,     0,     0,   171,   200,   172,   174,   284,   190,     0,
     192,   188,     0,     0,   195,   197,     0,   145,   202,     0,
       0,     0,   173,     0,     0,   267,     0,     0,   176,   175,
      36,     0,    10,     0,   207,     0,   170,   149,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,   177,   178,     0,     0,
       0,     0,     0,     0,     0,     0,   252,   253,   265,   273,
      35,    34,    51,    45,    10,    55,     0,    53,    33,    30,
     151,     0,   255,   254,   285,    42,     0,   282,   281,   191,
       0,     0,     0,     0,     0,     0,     0,     0,     0,    67,
     234,   237,   239,     0,   246,     0,     0,     0,   241,     0,
       0,   223,     0,   286,   155,   154,   153,   163,   164,   161,
       0,   156,   157,   158,   159,   160,   162,   165,   166,   167,
     168,   169,   150,   229,     0,   209,   210,     0,   211,     0,
       0,     0,     0,     0,    46,    49,    18,    54,    42,    10,
       0,     0,     0,   233,   193,   199,   232,   198,   231,   146,
       0,     0,     0,     0,   263,   263,     0,   242,     0,    60,
       0,     0,     0,     0,   277,     0,     0,     0,     0,   221,
       0,     0,    47,     0,    56,     0,    27,     0,   256,     0,
     272,   247,   235,     0,     0,     0,     0,    99,     0,     0,
       0,     0,     0,    94,    81,    69,    93,     0,     0,     0,
      89,    90,    70,    71,    91,     0,    92,    88,     0,     0,
       0,   268,   279,   208,   152,   230,     0,   212,   213,     0,
     220,     0,   218,     0,   275,   266,   274,     0,    50,    14,
      13,    19,    12,    26,    10,    31,   228,     0,     0,     0,
       0,     0,     0,     0,     0,    42,    95,    96,   185,     0,
      10,    85,    68,    84,    87,     0,   269,     0,   270,     0,
       0,     0,   219,     0,     0,   214,     0,     0,    28,   247,
     243,    86,     0,     0,     0,     0,    10,     0,   113,   112,
       0,   111,   103,   105,   104,   106,     0,   186,     0,    79,
       0,   247,     0,   264,     0,   278,     0,   215,   217,     0,
       0,   248,     0,   114,    97,     0,     0,     0,     0,    42,
       0,    75,    10,    82,     0,     0,   280,   216,   276,     0,
     288,     0,     0,     0,    77,    78,     0,   107,     0,     0,
      80,   244,   262,    48,     0,   287,    72,    98,     0,     0,
     108,    76,   289,    42,     0,     0,     0,     0,     0,    73,
       0,   100,   101,   109,   141,     0,     0,     0,     0,     0,
       0,   124,   125,   123,    10,     0,     0,     0,     0,   143,
       0,   142,   144,     0,     0,   119,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,   117,   115,   116,   102,   122,   140,   121,     0,     0,
     133,   134,   131,   126,   127,   128,   129,   130,   132,   135,
     136,   137,   138,   139,    74,   120
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -421,  -421,  -421,  -421,  -421,  -421,  -421,    -5,  -421,    20,
    -421,  -421,  -421,  -421,  -421,  -421,   243,  -421,  -421,  -421,
    -421,  -255,  -421,  -421,    -8,  -356,  -421,   340,   414,  -421,
     608,  -421,  -421,  -421,   579,  -421,   -91,  -421,  -421,  -421,
    -421,  -421,   248,  -421,  -420,  -421,  -421,  -223,  -238,  -421,
    -421,  -421,  -421,  -421,  -421,   184,  -421,  -421,  -421,  -296,
    -421,  -421,  -421,  -291,   152,  -419,  1701,    11,   434,   -46,
    -421,  -197,  -199,   448,  -421,  -421,   415,   -63,  -421,   -60,
    -421,  -421,   125,  -421,  -421,  -421,  -421,  -421,  -421,  -421,
    -421,  -421,  -421,  -366,   531,  -421,   540,   377,   -15,   -16,
    -421,   365,  -421,  -421,  -421,  -421,  -421,  -421,  -421,  -421,
     576,  -421,  -421,  -421
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_int16 yydefgoto[] =
{
       0,     1,     2,    14,     5,    90,    91,   418,   361,    92,
       6,    50,   303,     7,     8,   306,   307,   115,   269,     9,
      58,   192,    20,    21,   193,   194,   358,   195,   196,   197,
      10,    11,    93,    23,    26,    27,   325,   282,   326,   473,
     494,   419,   414,   408,   420,   327,   380,   328,   329,   330,
     452,   331,   373,   332,   498,   415,   416,   333,   476,   409,
     410,   334,   451,   496,   497,   490,   491,   335,    94,   137,
     336,   129,   130,   131,   133,   134,   135,    96,    97,    98,
     232,   119,   221,    99,   140,   100,   141,   101,   147,   102,
     103,   104,   144,   368,   105,   106,   107,   203,   492,   108,
     423,   339,   109,   262,   226,   206,   263,   396,   346,   389,
     110,   111,   337,   465
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
      31,    30,    22,    95,   123,   125,    25,   124,   124,   272,
     302,   359,   274,    31,    42,    15,   117,    49,   406,   406,
     298,    28,   460,   126,    47,   128,   132,    31,    54,   286,
     116,   157,   142,   431,   124,    43,    51,    15,    35,   216,
     148,   149,    57,    53,   347,    39,   349,   156,   218,   220,
     220,   267,   219,   220,   504,   444,   228,    37,    38,     3,
      17,    37,    38,    -2,    46,   300,   301,   500,     4,    16,
     200,   113,   216,     4,   520,    28,   484,   299,    24,   -17,
     152,   -42,    17,   406,   136,   528,    18,   360,    79,   198,
     127,   369,   219,   217,   274,   485,    29,   223,   216,   153,
      85,    13,   268,   350,   381,   505,   383,   199,    19,   207,
      28,   484,   234,   235,   236,   237,   238,   239,   240,   241,
     242,   243,   244,   245,   246,   247,   248,   249,   250,   251,
     485,   257,   252,   153,   128,   405,   486,   484,   204,    15,
     -15,   208,   456,    32,   487,    43,   401,   230,   488,   390,
     489,    44,   527,    33,    34,   270,   485,   227,    28,   484,
     128,   -41,   229,   441,   -16,   128,   275,   216,   132,   216,
     279,   118,   348,   475,   395,   233,   120,   216,   485,   487,
     128,   454,   427,   488,    17,   489,   181,   182,    46,   265,
     183,   184,   424,    36,   450,    15,   261,   190,   191,   429,
    -283,   255,   256,   258,   521,   487,   523,  -227,   216,   488,
      45,   529,   362,   428,   467,   216,   128,   128,   366,    28,
     447,    40,    62,  -200,  -200,  -200,   472,   487,   231,   281,
     216,   488,   185,   489,   311,   161,   162,   338,   483,   287,
      17,   216,   495,   290,    46,   344,   384,   128,   181,   182,
     216,   417,   183,   184,   288,   216,   216,   495,    41,   495,
     524,   161,   162,   163,   305,   -52,   222,   -15,   295,   224,
     296,   297,   -16,    15,   324,    48,   506,   507,   508,   176,
     177,   178,   112,   506,   507,   116,   171,   172,   173,   174,
     175,   477,   478,   114,   185,    15,   118,   190,   191,   312,
     128,   216,   121,    15,   399,   412,   413,   124,   343,   353,
     216,   170,   171,   172,   173,   174,   175,   139,    17,   324,
     143,   324,    46,    37,    38,   363,   514,   515,   516,   517,
     518,   519,   210,   379,   515,   516,   517,   518,   519,   421,
      17,    55,    56,   128,    46,   173,   174,   175,    17,   386,
     128,   387,    46,   171,   172,   173,   174,   175,   145,   305,
     393,   324,   394,   517,   518,   519,   388,    28,   387,   146,
      62,   155,   432,    63,   216,    64,    65,    66,   433,   154,
     216,   402,   403,   404,   188,   411,   161,   162,   163,    49,
     434,   455,   216,   474,   458,   216,   179,   180,   189,   462,
     205,   436,   426,   215,   216,   211,    70,   422,   430,    71,
      72,    73,    74,   471,    76,    77,   515,   516,   517,   518,
     519,   284,   285,    82,    83,    84,   292,   293,   190,   191,
     213,   165,   166,   167,   168,   169,   170,   171,   172,   173,
     174,   175,   122,   449,   216,   201,   202,   225,    89,   411,
     214,   253,   219,   259,   266,   158,   159,   160,   161,   162,
     163,    31,   273,   276,   468,   479,   278,   289,   294,   342,
      31,   309,   310,    31,    42,   341,   345,   354,   357,    59,
     411,    28,    60,    61,    62,   355,   356,    63,    31,    64,
      65,    66,    67,    68,   364,   365,   397,   370,   371,   372,
     374,    69,   164,   165,   166,   167,   168,   169,   170,   171,
     172,   173,   174,   175,   375,   382,   376,   377,   367,   435,
      70,   400,   425,    71,    72,    73,    74,    75,    76,    77,
      78,   437,   438,    79,    80,    81,   440,    82,    83,    84,
     506,   507,   508,   216,   439,    85,   442,   443,   351,   445,
      86,   446,   448,   453,    87,    59,    88,    28,    60,    61,
      62,   459,    89,    63,   352,    64,    65,    66,    67,    68,
     461,   463,   464,   469,   481,   466,   499,    69,   482,   501,
     493,   502,    43,   525,   544,   509,   510,   511,   512,   513,
     514,   515,   516,   517,   518,   519,    70,   522,   545,    71,
      72,    73,    74,    75,    76,    77,    78,   398,   304,    79,
      80,    81,    12,    82,    83,    84,   161,   162,   163,   271,
      52,    85,   407,   457,   391,   480,    86,   264,   254,   277,
      87,    59,    88,    28,    60,    61,    62,   186,    89,    63,
     392,    64,    65,    66,    67,    68,   187,   308,     0,   138,
     340,     0,     0,    69,     0,     0,     0,     0,     0,     0,
       0,     0,   166,   167,   168,   169,   170,   171,   172,   173,
     174,   175,    70,     0,     0,    71,    72,    73,    74,    75,
      76,    77,    78,     0,     0,    79,    80,    81,     0,    82,
      83,    84,   506,   507,   508,     0,     0,    85,     0,     0,
       0,     0,    86,     0,     0,     0,    87,    59,    88,    28,
      60,    61,    62,     0,    89,    63,  -194,    64,    65,    66,
      67,    68,     0,     0,     0,     0,     0,     0,     0,    69,
       0,     0,     0,     0,     0,     0,     0,     0,   510,   511,
     512,   513,   514,   515,   516,   517,   518,   519,    70,     0,
       0,    71,    72,    73,    74,    75,    76,    77,    78,     0,
       0,    79,    80,    81,     0,    82,    83,    84,     0,     0,
       0,     0,     0,    85,     0,     0,     0,     0,    86,     0,
       0,     0,    87,   313,    88,    28,    60,    61,    62,     0,
      89,   150,  -196,    64,    65,    66,    67,    68,     0,     0,
       0,     0,     0,     0,     0,    69,   314,     0,   315,     0,
       0,     0,     0,   316,   317,   318,   319,     0,   320,   321,
     322,     0,     0,     0,    70,     0,     0,    71,    72,    73,
      74,    75,    76,    77,    78,   -42,    17,    79,    80,    81,
      46,    82,    83,    84,     0,     0,     0,     0,     0,    85,
       0,     0,     0,     0,    86,     0,     0,     0,    87,   323,
      88,     0,     0,     0,   219,   -83,    89,    59,     0,    28,
      60,    61,    62,     0,     0,    63,     0,    64,    65,    66,
      67,    68,     0,     0,     0,     0,     0,     0,     0,    69,
     314,     0,   315,   477,   478,     0,     0,   316,   317,   318,
     319,     0,   320,   321,   322,     0,     0,     0,    70,     0,
       0,    71,    72,    73,    74,    75,    76,    77,    78,     0,
       0,    79,    80,    81,     0,    82,    83,    84,     0,     0,
       0,     0,     0,    85,     0,     0,     0,     0,    86,     0,
       0,     0,    87,   323,    88,     0,     0,     0,   219,  -118,
      89,    59,     0,    28,    60,    61,    62,     0,     0,    63,
       0,    64,    65,    66,    67,    68,     0,     0,     0,     0,
       0,     0,     0,    69,   314,     0,   315,     0,     0,     0,
       0,   316,   317,   318,   319,     0,   320,   321,   322,     0,
       0,     0,    70,     0,     0,    71,    72,    73,    74,    75,
      76,    77,    78,     0,     0,    79,    80,    81,     0,    82,
      83,    84,   506,   507,   508,     0,     0,    85,     0,     0,
       0,     0,    86,     0,     0,     0,    87,   323,    88,     0,
       0,     0,   219,    59,    89,    28,    60,    61,    62,     0,
       0,   150,     0,    64,    65,    66,    67,    68,     0,     0,
       0,     0,     0,     0,     0,    69,     0,   509,   510,   511,
     512,   513,   514,   515,   516,   517,   518,   519,     0,     0,
       0,   526,     0,     0,    70,     0,     0,    71,    72,    73,
      74,    75,    76,    77,    78,   -42,    17,    79,    80,    81,
      46,    82,    83,    84,   161,   162,   163,     0,     0,    85,
       0,     0,     0,     0,    86,   151,     0,     0,    87,    59,
      88,    28,    60,    61,    62,     0,    89,   150,     0,    64,
      65,    66,    67,    68,     0,     0,     0,     0,     0,     0,
       0,    69,     0,     0,     0,     0,     0,     0,     0,     0,
       0,   167,   168,   169,   170,   171,   172,   173,   174,   175,
      70,     0,     0,    71,    72,    73,    74,    75,    76,    77,
      78,   -42,    17,    79,    80,    81,    46,    82,    83,    84,
       0,     0,     0,   158,   159,    85,   161,   162,   163,     0,
      86,     0,     0,     0,    87,  -110,    88,     0,     0,     0,
       0,    59,    89,    28,    60,    61,    62,     0,     0,    63,
       0,    64,    65,    66,    67,    68,     0,     0,     0,     0,
       0,     0,     0,    69,     0,     0,     0,     0,     0,     0,
       0,   165,   166,   167,   168,   169,   170,   171,   172,   173,
     174,   175,    70,     0,     0,    71,    72,    73,    74,    75,
      76,    77,    78,     0,     0,    79,    80,    81,     0,    82,
      83,    84,     0,     0,     0,   158,     0,    85,   161,   162,
     163,     0,    86,     0,     0,     0,    87,     0,    88,  -189,
       0,     0,     0,  -189,    89,    59,     0,    28,    60,    61,
      62,     0,     0,    63,     0,    64,    65,    66,    67,    68,
       0,     0,     0,     0,     0,     0,     0,    69,     0,     0,
       0,     0,     0,   165,   166,   167,   168,   169,   170,   171,
     172,   173,   174,   175,     0,     0,    70,     0,     0,    71,
      72,    73,    74,    75,    76,    77,    78,     0,     0,    79,
      80,    81,     0,    82,    83,    84,   506,   507,   508,     0,
       0,    85,     0,     0,     0,     0,    86,     0,     0,     0,
      87,    59,    88,    28,    60,    61,    62,  -187,    89,    63,
       0,    64,    65,    66,    67,    68,     0,     0,     0,     0,
       0,     0,     0,    69,     0,     0,     0,     0,     0,     0,
       0,     0,     0,   511,   512,   513,   514,   515,   516,   517,
     518,   519,    70,     0,     0,    71,    72,    73,    74,    75,
      76,    77,    78,     0,     0,    79,    80,    81,     0,    82,
      83,    84,   161,   162,   163,     0,     0,    85,     0,     0,
       0,     0,    86,   151,     0,     0,    87,    59,    88,    28,
      60,    61,    62,     0,    89,    63,     0,    64,    65,    66,
      67,    68,     0,     0,     0,     0,     0,     0,     0,    69,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
     168,   169,   170,   171,   172,   173,   174,   175,    70,     0,
       0,    71,    72,    73,    74,    75,    76,    77,    78,     0,
       0,    79,    80,    81,     0,    82,    83,    84,   506,   507,
     508,     0,     0,    85,     0,     0,   260,     0,    86,     0,
       0,     0,    87,    59,    88,    28,    60,    61,    62,     0,
      89,    63,     0,    64,    65,    66,    67,    68,     0,     0,
       0,     0,     0,     0,     0,    69,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,   512,   513,   514,   515,
     516,   517,   518,   519,    70,     0,     0,    71,    72,    73,
      74,    75,    76,    77,    78,     0,     0,    79,    80,    81,
       0,    82,    83,    84,     0,     0,     0,     0,     0,    85,
       0,     0,     0,     0,    86,     0,     0,     0,    87,     0,
      88,  -187,     0,     0,     0,    59,    89,    28,    60,    61,
      62,     0,     0,    63,     0,    64,    65,    66,    67,    68,
       0,     0,     0,     0,     0,     0,     0,    69,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,    70,     0,     0,    71,
      72,    73,    74,    75,    76,    77,    78,     0,     0,    79,
      80,    81,     0,    82,    83,    84,     0,     0,     0,     0,
       0,    85,     0,     0,     0,     0,    86,     0,     0,     0,
      87,   378,    88,     0,     0,     0,     0,    59,    89,    28,
      60,    61,    62,     0,     0,    63,     0,    64,    65,    66,
      67,    68,     0,     0,     0,     0,     0,     0,     0,    69,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,    70,     0,
       0,    71,    72,    73,    74,    75,    76,    77,    78,     0,
       0,    79,    80,    81,     0,    82,    83,    84,     0,     0,
       0,     0,     0,    85,     0,     0,     0,     0,    86,     0,
       0,     0,    87,  -110,    88,     0,     0,     0,     0,    59,
      89,    28,    60,    61,    62,     0,     0,    63,     0,    64,
      65,    66,    67,    68,     0,     0,     0,     0,     0,     0,
       0,    69,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
      70,     0,     0,    71,    72,    73,    74,    75,    76,    77,
      78,     0,     0,    79,    80,    81,     0,    82,    83,    84,
       0,     0,     0,     0,     0,    85,     0,     0,     0,     0,
      86,     0,     0,     0,    87,     0,    88,  -110,     0,     0,
       0,    59,    89,    28,    60,    61,    62,     0,     0,    63,
       0,    64,    65,    66,    67,    68,     0,     0,     0,     0,
       0,     0,     0,    69,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,    70,     0,     0,    71,    72,    73,    74,    75,
      76,    77,    78,     0,     0,    79,    80,    81,     0,    82,
      83,    84,     0,     0,     0,     0,     0,    85,     0,     0,
       0,     0,    86,     0,     0,     0,    87,     0,    88,     0,
       0,     0,     0,     0,    89,   158,   159,   160,   161,   162,
     163,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,   158,   159,   160,   161,   162,   163,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,   158,   159,   160,   161,   162,   163,     0,     0,     0,
       0,     0,   164,   165,   166,   167,   168,   169,   170,   171,
     172,   173,   174,   175,     0,     0,     0,     0,     0,   280,
     164,   165,   166,   167,   168,   169,   170,   171,   172,   173,
     174,   175,     0,     0,     0,     0,     0,   283,   164,   165,
     166,   167,   168,   169,   170,   171,   172,   173,   174,   175,
       0,     0,     0,     0,     0,   367,   158,   159,   160,   161,
     162,   163,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,   158,   159,   160,   161,   162,   163,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,   158,   159,   160,   161,   162,   163,     0,     0,     0,
       0,     0,     0,   164,   165,   166,   167,   168,   169,   170,
     171,   172,   173,   174,   175,     0,     0,     0,     0,     0,
     385,   164,   165,   166,   167,   168,   169,   170,   171,   172,
     173,   174,   175,     0,     0,     0,     0,   212,   164,   165,
     166,   167,   168,   169,   170,   171,   172,   173,   174,   175,
       0,     0,     0,     0,   291,   158,   159,   160,   161,   162,
     163,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,   158,   159,   160,   161,   162,   163,     0,     0,     0,
       0,     0,     0,     0,   209,   158,   159,   160,   161,   162,
     163,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,   164,   165,   166,   167,   168,   169,   170,   171,
     172,   173,   174,   175,     0,     0,     0,   470,   164,   165,
     166,   167,   168,   169,   170,   171,   172,   173,   174,   175,
     503,     0,   164,   165,   166,   167,   168,   169,   170,   171,
     172,   173,   174,   175,     0,     0,     0,   530,   531,   532,
     533,   534,   535,   536,   537,   538,   539,   540,   541,   542,
     543,     0,     0,     0,     0,     0,     0,     0,     0,     0,
     503
};

static const yytype_int16 yycheck[] =
{
      16,    16,    10,    49,    67,    68,    11,    67,    68,   206,
     265,     1,   211,    29,    29,     9,    62,    16,   374,   375,
      29,     3,   442,    69,    32,    71,    72,    43,    43,   226,
      16,    94,    78,   399,    94,    71,    41,     9,    18,    81,
      86,    87,    47,    79,    86,    25,    29,    93,    78,   140,
     141,    30,    82,   144,    29,   421,   147,    11,    12,     0,
      54,    11,    12,     0,    58,   262,   263,   486,    10,    41,
     116,    51,    81,    10,   494,     3,     4,    86,    73,    78,
      88,    53,    54,   439,    73,   504,    58,    77,    55,    83,
      70,    77,    82,   139,   293,    23,    78,   143,    81,    88,
      67,    77,    81,    86,   327,    80,   329,   115,    80,    59,
       3,     4,   158,   159,   160,   161,   162,   163,   164,   165,
     166,   167,   168,   169,   170,   171,   172,   173,   174,   175,
      23,    85,   178,   122,   180,   373,    29,     4,   118,     9,
      42,   121,   438,    70,    72,    71,   369,   152,    76,   346,
      78,    77,    80,    11,    12,   201,    23,   146,     3,     4,
     206,    53,   151,   418,    42,   211,   212,    81,   214,    81,
     216,    42,    86,   469,    86,   155,    78,    81,    23,    72,
     226,   436,    86,    76,    54,    78,    39,    40,    58,   194,
      43,    44,   389,    53,   432,     9,   185,    11,    12,   396,
      78,   181,   182,   183,   495,    72,   497,    78,    81,    76,
       3,    78,   303,    86,   452,    81,   262,   263,   309,     3,
      86,    77,     6,    14,    15,    16,   464,    72,    79,   218,
      81,    76,    85,    78,   280,    20,    21,   283,   476,    79,
      54,    81,   480,   232,    58,   291,    77,   293,    39,    40,
      81,    77,    43,    44,    79,    81,    81,   495,    81,   497,
     498,    20,    21,    22,   269,    79,   141,    82,   257,   144,
     259,   260,    82,     9,   282,    82,    20,    21,    22,    14,
      15,    16,    78,    20,    21,    16,    71,    72,    73,    74,
      75,    27,    28,    22,    85,     9,    42,    11,    12,    79,
     346,    81,    42,     9,   367,    11,    12,   367,    79,   298,
      81,    70,    71,    72,    73,    74,    75,    78,    54,   327,
      78,   329,    58,    11,    12,   305,    70,    71,    72,    73,
      74,    75,    83,   322,    71,    72,    73,    74,    75,   385,
      54,    11,    12,   389,    58,    73,    74,    75,    54,    79,
     396,    81,    58,    71,    72,    73,    74,    75,    78,   364,
     349,   369,   351,    73,    74,    75,    79,     3,    81,    78,
       6,    42,    79,     9,    81,    11,    12,    13,    79,    78,
      81,   370,   371,   372,    78,   374,    20,    21,    22,    16,
      79,   437,    81,    79,   440,    81,    80,    81,    78,   445,
      78,   406,   391,    80,    81,    81,    42,   387,   397,    45,
      46,    47,    48,   459,    50,    51,    71,    72,    73,    74,
      75,    11,    12,    59,    60,    61,    80,    81,    11,    12,
      86,    65,    66,    67,    68,    69,    70,    71,    72,    73,
      74,    75,    78,    80,    81,     7,     8,    58,    84,   438,
      81,    79,    82,    85,    79,    17,    18,    19,    20,    21,
      22,   477,    79,    79,   453,   473,    79,    79,    78,    78,
     486,    79,    79,   489,   489,    79,    79,    78,    80,     1,
     469,     3,     4,     5,     6,    79,    79,     9,   504,    11,
      12,    13,    14,    15,    81,    77,    47,    78,    78,    78,
      78,    23,    64,    65,    66,    67,    68,    69,    70,    71,
      72,    73,    74,    75,    78,    83,    77,    77,    81,    31,
      42,    79,    79,    45,    46,    47,    48,    49,    50,    51,
      52,    16,    77,    55,    56,    57,    35,    59,    60,    61,
      20,    21,    22,    81,    81,    67,    81,    77,    70,    80,
      72,    79,    79,    78,    76,     1,    78,     3,     4,     5,
       6,    16,    84,     9,    86,    11,    12,    13,    14,    15,
      79,    79,    25,    77,    77,    82,     4,    23,    79,     4,
      80,     4,    71,    80,    77,    65,    66,    67,    68,    69,
      70,    71,    72,    73,    74,    75,    42,    83,    80,    45,
      46,    47,    48,    49,    50,    51,    52,   364,   268,    55,
      56,    57,     4,    59,    60,    61,    20,    21,    22,   205,
      41,    67,   374,   439,    70,   473,    72,   193,   180,   214,
      76,     1,    78,     3,     4,     5,     6,   106,    84,     9,
      86,    11,    12,    13,    14,    15,   106,   270,    -1,    73,
     285,    -1,    -1,    23,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    66,    67,    68,    69,    70,    71,    72,    73,
      74,    75,    42,    -1,    -1,    45,    46,    47,    48,    49,
      50,    51,    52,    -1,    -1,    55,    56,    57,    -1,    59,
      60,    61,    20,    21,    22,    -1,    -1,    67,    -1,    -1,
      -1,    -1,    72,    -1,    -1,    -1,    76,     1,    78,     3,
       4,     5,     6,    -1,    84,     9,    86,    11,    12,    13,
      14,    15,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    23,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    66,    67,
      68,    69,    70,    71,    72,    73,    74,    75,    42,    -1,
      -1,    45,    46,    47,    48,    49,    50,    51,    52,    -1,
      -1,    55,    56,    57,    -1,    59,    60,    61,    -1,    -1,
      -1,    -1,    -1,    67,    -1,    -1,    -1,    -1,    72,    -1,
      -1,    -1,    76,     1,    78,     3,     4,     5,     6,    -1,
      84,     9,    86,    11,    12,    13,    14,    15,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    23,    24,    -1,    26,    -1,
      -1,    -1,    -1,    31,    32,    33,    34,    -1,    36,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    45,    46,    47,
      48,    49,    50,    51,    52,    53,    54,    55,    56,    57,
      58,    59,    60,    61,    -1,    -1,    -1,    -1,    -1,    67,
      -1,    -1,    -1,    -1,    72,    -1,    -1,    -1,    76,    77,
      78,    -1,    -1,    -1,    82,    83,    84,     1,    -1,     3,
       4,     5,     6,    -1,    -1,     9,    -1,    11,    12,    13,
      14,    15,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    23,
      24,    -1,    26,    27,    28,    -1,    -1,    31,    32,    33,
      34,    -1,    36,    37,    38,    -1,    -1,    -1,    42,    -1,
      -1,    45,    46,    47,    48,    49,    50,    51,    52,    -1,
      -1,    55,    56,    57,    -1,    59,    60,    61,    -1,    -1,
      -1,    -1,    -1,    67,    -1,    -1,    -1,    -1,    72,    -1,
      -1,    -1,    76,    77,    78,    -1,    -1,    -1,    82,    83,
      84,     1,    -1,     3,     4,     5,     6,    -1,    -1,     9,
      -1,    11,    12,    13,    14,    15,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    23,    24,    -1,    26,    -1,    -1,    -1,
      -1,    31,    32,    33,    34,    -1,    36,    37,    38,    -1,
      -1,    -1,    42,    -1,    -1,    45,    46,    47,    48,    49,
      50,    51,    52,    -1,    -1,    55,    56,    57,    -1,    59,
      60,    61,    20,    21,    22,    -1,    -1,    67,    -1,    -1,
      -1,    -1,    72,    -1,    -1,    -1,    76,    77,    78,    -1,
      -1,    -1,    82,     1,    84,     3,     4,     5,     6,    -1,
      -1,     9,    -1,    11,    12,    13,    14,    15,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    23,    -1,    65,    66,    67,
      68,    69,    70,    71,    72,    73,    74,    75,    -1,    -1,
      -1,    79,    -1,    -1,    42,    -1,    -1,    45,    46,    47,
      48,    49,    50,    51,    52,    53,    54,    55,    56,    57,
      58,    59,    60,    61,    20,    21,    22,    -1,    -1,    67,
      -1,    -1,    -1,    -1,    72,    73,    -1,    -1,    76,     1,
      78,     3,     4,     5,     6,    -1,    84,     9,    -1,    11,
      12,    13,    14,    15,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    23,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    67,    68,    69,    70,    71,    72,    73,    74,    75,
      42,    -1,    -1,    45,    46,    47,    48,    49,    50,    51,
      52,    53,    54,    55,    56,    57,    58,    59,    60,    61,
      -1,    -1,    -1,    17,    18,    67,    20,    21,    22,    -1,
      72,    -1,    -1,    -1,    76,    77,    78,    -1,    -1,    -1,
      -1,     1,    84,     3,     4,     5,     6,    -1,    -1,     9,
      -1,    11,    12,    13,    14,    15,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    23,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    65,    66,    67,    68,    69,    70,    71,    72,    73,
      74,    75,    42,    -1,    -1,    45,    46,    47,    48,    49,
      50,    51,    52,    -1,    -1,    55,    56,    57,    -1,    59,
      60,    61,    -1,    -1,    -1,    17,    -1,    67,    20,    21,
      22,    -1,    72,    -1,    -1,    -1,    76,    -1,    78,    79,
      -1,    -1,    -1,    83,    84,     1,    -1,     3,     4,     5,
       6,    -1,    -1,     9,    -1,    11,    12,    13,    14,    15,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    23,    -1,    -1,
      -1,    -1,    -1,    65,    66,    67,    68,    69,    70,    71,
      72,    73,    74,    75,    -1,    -1,    42,    -1,    -1,    45,
      46,    47,    48,    49,    50,    51,    52,    -1,    -1,    55,
      56,    57,    -1,    59,    60,    61,    20,    21,    22,    -1,
      -1,    67,    -1,    -1,    -1,    -1,    72,    -1,    -1,    -1,
      76,     1,    78,     3,     4,     5,     6,    83,    84,     9,
      -1,    11,    12,    13,    14,    15,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    23,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    67,    68,    69,    70,    71,    72,    73,
      74,    75,    42,    -1,    -1,    45,    46,    47,    48,    49,
      50,    51,    52,    -1,    -1,    55,    56,    57,    -1,    59,
      60,    61,    20,    21,    22,    -1,    -1,    67,    -1,    -1,
      -1,    -1,    72,    73,    -1,    -1,    76,     1,    78,     3,
       4,     5,     6,    -1,    84,     9,    -1,    11,    12,    13,
      14,    15,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    23,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      68,    69,    70,    71,    72,    73,    74,    75,    42,    -1,
      -1,    45,    46,    47,    48,    49,    50,    51,    52,    -1,
      -1,    55,    56,    57,    -1,    59,    60,    61,    20,    21,
      22,    -1,    -1,    67,    -1,    -1,    70,    -1,    72,    -1,
      -1,    -1,    76,     1,    78,     3,     4,     5,     6,    -1,
      84,     9,    -1,    11,    12,    13,    14,    15,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    23,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    68,    69,    70,    71,
      72,    73,    74,    75,    42,    -1,    -1,    45,    46,    47,
      48,    49,    50,    51,    52,    -1,    -1,    55,    56,    57,
      -1,    59,    60,    61,    -1,    -1,    -1,    -1,    -1,    67,
      -1,    -1,    -1,    -1,    72,    -1,    -1,    -1,    76,    -1,
      78,    79,    -1,    -1,    -1,     1,    84,     3,     4,     5,
       6,    -1,    -1,     9,    -1,    11,    12,    13,    14,    15,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    23,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    42,    -1,    -1,    45,
      46,    47,    48,    49,    50,    51,    52,    -1,    -1,    55,
      56,    57,    -1,    59,    60,    61,    -1,    -1,    -1,    -1,
      -1,    67,    -1,    -1,    -1,    -1,    72,    -1,    -1,    -1,
      76,    77,    78,    -1,    -1,    -1,    -1,     1,    84,     3,
       4,     5,     6,    -1,    -1,     9,    -1,    11,    12,    13,
      14,    15,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    23,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    42,    -1,
      -1,    45,    46,    47,    48,    49,    50,    51,    52,    -1,
      -1,    55,    56,    57,    -1,    59,    60,    61,    -1,    -1,
      -1,    -1,    -1,    67,    -1,    -1,    -1,    -1,    72,    -1,
      -1,    -1,    76,    77,    78,    -1,    -1,    -1,    -1,     1,
      84,     3,     4,     5,     6,    -1,    -1,     9,    -1,    11,
      12,    13,    14,    15,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    23,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      42,    -1,    -1,    45,    46,    47,    48,    49,    50,    51,
      52,    -1,    -1,    55,    56,    57,    -1,    59,    60,    61,
      -1,    -1,    -1,    -1,    -1,    67,    -1,    -1,    -1,    -1,
      72,    -1,    -1,    -1,    76,    -1,    78,    79,    -1,    -1,
      -1,     1,    84,     3,     4,     5,     6,    -1,    -1,     9,
      -1,    11,    12,    13,    14,    15,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    23,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    42,    -1,    -1,    45,    46,    47,    48,    49,
      50,    51,    52,    -1,    -1,    55,    56,    57,    -1,    59,
      60,    61,    -1,    -1,    -1,    -1,    -1,    67,    -1,    -1,
      -1,    -1,    72,    -1,    -1,    -1,    76,    -1,    78,    -1,
      -1,    -1,    -1,    -1,    84,    17,    18,    19,    20,    21,
      22,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    17,    18,    19,    20,    21,    22,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    17,    18,    19,    20,    21,    22,    -1,    -1,    -1,
      -1,    -1,    64,    65,    66,    67,    68,    69,    70,    71,
      72,    73,    74,    75,    -1,    -1,    -1,    -1,    -1,    81,
      64,    65,    66,    67,    68,    69,    70,    71,    72,    73,
      74,    75,    -1,    -1,    -1,    -1,    -1,    81,    64,    65,
      66,    67,    68,    69,    70,    71,    72,    73,    74,    75,
      -1,    -1,    -1,    -1,    -1,    81,    17,    18,    19,    20,
      21,    22,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    17,    18,    19,    20,    21,    22,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    17,    18,    19,    20,    21,    22,    -1,    -1,    -1,
      -1,    -1,    -1,    64,    65,    66,    67,    68,    69,    70,
      71,    72,    73,    74,    75,    -1,    -1,    -1,    -1,    -1,
      81,    64,    65,    66,    67,    68,    69,    70,    71,    72,
      73,    74,    75,    -1,    -1,    -1,    -1,    80,    64,    65,
      66,    67,    68,    69,    70,    71,    72,    73,    74,    75,
      -1,    -1,    -1,    -1,    80,    17,    18,    19,    20,    21,
      22,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    17,    18,    19,    20,    21,    22,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    30,    17,    18,    19,    20,    21,
      22,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    64,    65,    66,    67,    68,    69,    70,    71,
      72,    73,    74,    75,    -1,    -1,    -1,    79,    64,    65,
      66,    67,    68,    69,    70,    71,    72,    73,    74,    75,
     489,    -1,    64,    65,    66,    67,    68,    69,    70,    71,
      72,    73,    74,    75,    -1,    -1,    -1,   506,   507,   508,
     509,   510,   511,   512,   513,   514,   515,   516,   517,   518,
     519,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
     529
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_uint8 yystos[] =
{
       0,    88,    89,     0,    10,    91,    97,   100,   101,   106,
     117,   118,   117,    77,    90,     9,    41,    54,    58,    80,
     109,   110,   111,   120,    73,    94,   121,   122,     3,    78,
     185,   186,    70,    11,    12,    96,    53,    11,    12,    96,
      77,    81,   185,    71,    77,     3,    58,   111,    82,    16,
      98,    94,   121,    79,   185,    11,    12,    94,   107,     1,
       4,     5,     6,     9,    11,    12,    13,    14,    15,    23,
      42,    45,    46,    47,    48,    49,    50,    51,    52,    55,
      56,    57,    59,    60,    61,    67,    72,    76,    78,    84,
      92,    93,    96,   119,   155,   156,   164,   165,   166,   170,
     172,   174,   176,   177,   178,   181,   182,   183,   186,   189,
     197,   198,    78,    96,    22,   104,    16,   156,    42,   168,
      78,    42,    78,   164,   166,   164,   156,    96,   156,   158,
     159,   160,   156,   161,   162,   163,   154,   156,   197,    78,
     171,   173,   156,    78,   179,    78,    78,   175,   156,   156,
       9,    73,   111,   154,    78,    42,   156,   164,    17,    18,
      19,    20,    21,    22,    64,    65,    66,    67,    68,    69,
      70,    71,    72,    73,    74,    75,    14,    15,    16,    80,
      81,    39,    40,    43,    44,    85,   181,   183,    78,    78,
      11,    12,   108,   111,   112,   114,   115,   116,    83,   111,
     156,     7,     8,   184,    96,    78,   192,    59,    96,    30,
      83,    81,    80,    86,    81,    80,    81,   156,    78,    82,
     123,   169,   169,   156,   169,    58,   191,   154,   123,   154,
      94,    79,   167,    96,   156,   156,   156,   156,   156,   156,
     156,   156,   156,   156,   156,   156,   156,   156,   156,   156,
     156,   156,   156,    79,   160,    96,    96,    85,    96,    85,
      70,   154,   190,   193,   155,    94,    79,    30,    81,   105,
     156,   115,   158,    79,   159,   156,    79,   163,    79,   156,
      81,   154,   124,    81,    11,    12,   158,    79,    79,    79,
     154,    80,    80,    81,    78,   154,   154,   154,    29,    86,
     158,   158,   108,    99,   114,    94,   102,   103,   184,    79,
      79,   156,    79,     1,    24,    26,    31,    32,    33,    34,
      36,    37,    38,    77,   111,   123,   125,   132,   134,   135,
     136,   138,   140,   144,   148,   154,   157,   199,   156,   188,
     188,    79,    78,    79,   156,    79,   195,    86,    86,    29,
      86,    70,    86,   154,    78,    79,    79,    80,   113,     1,
      77,    95,   123,    96,    81,    77,   123,    81,   180,    77,
      78,    78,    78,   139,    78,    78,    77,    77,    77,   154,
     133,   134,    83,   134,    77,    81,    79,    81,    79,   196,
     158,    70,    86,   154,   154,    86,   194,    47,   103,   164,
      79,   134,   154,   154,   154,   135,   112,   129,   130,   146,
     147,   154,    11,    12,   129,   142,   143,    77,    94,   128,
     131,   156,    96,   187,   158,    79,   154,    86,    86,   158,
     154,   180,    79,    79,    79,    31,    94,    16,    77,    81,
      35,   108,    81,    77,   180,    80,    79,    86,    79,    80,
     135,   149,   137,    78,   108,   156,   146,   142,   156,    16,
     131,    79,   156,    79,    25,   200,    82,   135,   154,    77,
      79,   156,   135,   126,    79,   146,   145,    27,    28,   111,
     151,    77,    79,   135,     4,    23,    29,    72,    76,    78,
     152,   153,   185,    80,   127,   135,   150,   151,   141,     4,
     152,     4,     4,   153,    29,    80,    20,    21,    22,    65,
      66,    67,    68,    69,    70,    71,    72,    73,    74,    75,
     131,   150,    83,   150,   135,    80,    79,    80,   152,    78,
     153,   153,   153,   153,   153,   153,   153,   153,   153,   153,
     153,   153,   153,   153,    77,    80
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_uint8 yyr1[] =
{
       0,    87,    88,    89,    89,    90,    90,    91,    92,    93,
      94,    94,    95,    95,    95,    96,    96,    98,    99,    97,
     100,   100,   100,   100,   100,   101,   102,   103,   103,   104,
     105,   104,   107,   106,   108,   108,   109,   109,   109,   109,
     109,   110,   110,   111,   111,   112,   112,   113,   113,   114,
     114,   114,   115,   115,   115,   116,   116,   117,   117,   118,
     119,   120,   120,   121,   121,   122,   122,   124,   123,   125,
     125,   125,   126,   127,   126,   128,   128,   129,   130,   131,
     131,   133,   132,   134,   134,   134,   134,   135,   135,   135,
     135,   135,   135,   135,   135,   135,   135,   137,   136,   139,
     138,   141,   140,   142,   142,   142,   143,   143,   145,   144,
     146,   146,   147,   147,   149,   148,   150,   150,   150,   151,
     151,   151,   151,   151,   152,   152,   153,   153,   153,   153,
     153,   153,   153,   153,   153,   153,   153,   153,   153,   153,
     153,   153,   153,   153,   153,   154,   154,   155,   155,   156,
     156,   156,   156,   156,   156,   156,   156,   156,   156,   156,
     156,   156,   156,   156,   156,   156,   156,   156,   156,   156,
     156,   156,   156,   156,   156,   156,   156,   156,   156,   156,
     156,   156,   156,   156,   156,   157,   157,   158,   158,   158,
     159,   159,   160,   160,   161,   161,   161,   162,   162,   163,
     164,   165,   165,   166,   166,   166,   166,   167,   166,   166,
     166,   166,   166,   166,   166,   166,   166,   166,   166,   166,
     166,   166,   166,   166,   166,   166,   166,   168,   166,   166,
     166,   166,   166,   166,   169,   169,   171,   170,   173,   172,
     175,   174,   174,   176,   177,   179,   178,   180,   180,   181,
     182,   182,   182,   182,   183,   184,   184,   185,   185,   185,
     186,   186,   187,   188,   188,   190,   189,   191,   189,   189,
     189,   192,   189,   193,   189,   194,   189,   195,   189,   196,
     189,   197,   197,   198,   198,   198,   198,   199,   200,   200
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     1,     3,     0,     0,     1,     4,     1,     1,
       0,     1,     1,     1,     1,     1,     1,     0,     0,     9,
       1,     3,     1,     1,     1,     2,     2,     1,     3,     0,
       0,     5,     0,     7,     1,     1,     1,     1,     5,     2,
       2,     1,     0,     1,     2,     1,     2,     0,     5,     2,
       4,     1,     0,     1,     2,     1,     3,     0,     2,     2,
       4,     1,     0,     1,     3,     2,     4,     0,     4,     1,
       1,     1,     0,     0,     5,     2,     4,     3,     3,     1,
       3,     0,     4,     0,     2,     2,     3,     2,     1,     1,
       1,     1,     1,     1,     1,     2,     2,     0,     6,     0,
       8,     0,    10,     1,     1,     1,     1,     3,     0,     8,
       0,     1,     1,     1,     0,    10,     2,     2,     0,     3,
       5,     4,     4,     2,     1,     1,     3,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       3,     1,     2,     2,     2,     1,     3,     1,     1,     2,
       3,     3,     5,     3,     3,     3,     3,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     1,
       1,     1,     1,     1,     1,     2,     3,     0,     1,     2,
       1,     2,     1,     3,     0,     1,     2,     1,     3,     3,
       1,     1,     2,     1,     1,     1,     1,     0,     5,     3,
       3,     3,     5,     5,     6,     7,     8,     7,     5,     6,
       5,     4,     1,     3,     1,     1,     1,     0,     6,     3,
       5,     4,     4,     4,     1,     3,     0,     3,     0,     3,
       0,     3,     4,     7,     9,     0,     3,     0,     3,     1,
       1,     1,     2,     2,     3,     1,     3,     1,     3,     3,
       1,     2,     3,     0,     3,     0,     5,     0,     5,     6,
       6,     0,     5,     0,     5,     0,     8,     0,     7,     0,
       8,     3,     3,     1,     2,     3,     3,     6,     0,     2
};


enum { YYENOMEM = -2 };

#define yyerrok         (yyerrstatus = 0)
#define yyclearin       (yychar = YYEMPTY)

#define YYACCEPT        goto yyacceptlab
#define YYABORT         goto yyabortlab
#define YYERROR         goto yyerrorlab
#define YYNOMEM         goto yyexhaustedlab


#define YYRECOVERING()  (!!yyerrstatus)

#define YYBACKUP(Token, Value)                                    \
  do                                                              \
    if (yychar == YYEMPTY)                                        \
      {                                                           \
        yychar = (Token);                                         \
        yylval = (Value);                                         \
        YYPOPSTACK (yylen);                                       \
        yystate = *yyssp;                                         \
        YY_LAC_DISCARD ("YYBACKUP");                              \
        goto yybackup;                                            \
      }                                                           \
    else                                                          \
      {                                                           \
        yyerror (YY_("syntax error: cannot back up")); \
        YYERROR;                                                  \
      }                                                           \
  while (0)

/* Backward compatibility with an undocumented macro.
   Use YYerror or YYUNDEF. */
#define YYERRCODE YYUNDEF


/* Enable debugging if requested.  */
#if YYDEBUG

# ifndef YYFPRINTF
#  include <stdio.h> /* INFRINGES ON USER NAME SPACE */
#  define YYFPRINTF fprintf
# endif

# define YYDPRINTF(Args)                        \
do {                                            \
  if (yydebug)                                  \
    YYFPRINTF Args;                             \
} while (0)




# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)                    \
do {                                                                      \
  if (yydebug)                                                            \
    {                                                                     \
      YYFPRINTF (stderr, "%s ", Title);                                   \
      yy_symbol_print (stderr,                                            \
                  Kind, Value); \
      YYFPRINTF (stderr, "\n");                                           \
    }                                                                     \
} while (0)


/*-----------------------------------.
| Print this symbol's value on YYO.  |
`-----------------------------------*/

static void
yy_symbol_value_print (FILE *yyo,
                       yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep)
{
  FILE *yyoutput = yyo;
  YY_USE (yyoutput);
  if (!yyvaluep)
    return;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/*---------------------------.
| Print this symbol on YYO.  |
`---------------------------*/

static void
yy_symbol_print (FILE *yyo,
                 yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep)
{
  YYFPRINTF (yyo, "%s %s (",
             yykind < YYNTOKENS ? "token" : "nterm", yysymbol_name (yykind));

  yy_symbol_value_print (yyo, yykind, yyvaluep);
  YYFPRINTF (yyo, ")");
}

/*------------------------------------------------------------------.
| yy_stack_print -- Print the state stack from its BOTTOM up to its |
| TOP (included).                                                   |
`------------------------------------------------------------------*/

static void
yy_stack_print (yy_state_t *yybottom, yy_state_t *yytop)
{
  YYFPRINTF (stderr, "Stack now");
  for (; yybottom <= yytop; yybottom++)
    {
      int yybot = *yybottom;
      YYFPRINTF (stderr, " %d", yybot);
    }
  YYFPRINTF (stderr, "\n");
}

# define YY_STACK_PRINT(Bottom, Top)                            \
do {                                                            \
  if (yydebug)                                                  \
    yy_stack_print ((Bottom), (Top));                           \
} while (0)


/*------------------------------------------------.
| Report that the YYRULE is going to be reduced.  |
`------------------------------------------------*/

static void
yy_reduce_print (yy_state_t *yyssp, YYSTYPE *yyvsp,
                 int yyrule)
{
  int yylno = yyrline[yyrule];
  int yynrhs = yyr2[yyrule];
  int yyi;
  YYFPRINTF (stderr, "Reducing stack by rule %d (line %d):\n",
             yyrule - 1, yylno);
  /* The symbols being reduced.  */
  for (yyi = 0; yyi < yynrhs; yyi++)
    {
      YYFPRINTF (stderr, "   $%d = ", yyi + 1);
      yy_symbol_print (stderr,
                       YY_ACCESSING_SYMBOL (+yyssp[yyi + 1 - yynrhs]),
                       &yyvsp[(yyi + 1) - (yynrhs)]);
      YYFPRINTF (stderr, "\n");
    }
}

# define YY_REDUCE_PRINT(Rule)          \
do {                                    \
  if (yydebug)                          \
    yy_reduce_print (yyssp, yyvsp, Rule); \
} while (0)

/* Nonzero means print parse trace.  It is left uninitialized so that
   multiple parsers can coexist.  */
int yydebug;
#else /* !YYDEBUG */
# define YYDPRINTF(Args) ((void) 0)
# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)
# define YY_STACK_PRINT(Bottom, Top)
# define YY_REDUCE_PRINT(Rule)
#endif /* !YYDEBUG */


/* YYINITDEPTH -- initial size of the parser's stacks.  */
#ifndef YYINITDEPTH
# define YYINITDEPTH 200
#endif

/* YYMAXDEPTH -- maximum size the stacks can grow to (effective only
   if the built-in stack extension method is used).

   Do not make this value too large; the results are undefined if
   YYSTACK_ALLOC_MAXIMUM < YYSTACK_BYTES (YYMAXDEPTH)
   evaluated with infinite-precision integer arithmetic.  */

#ifndef YYMAXDEPTH
# define YYMAXDEPTH 10000
#endif


/* Given a state stack such that *YYBOTTOM is its bottom, such that
   *YYTOP is either its top or is YYTOP_EMPTY to indicate an empty
   stack, and such that *YYCAPACITY is the maximum number of elements it
   can hold without a reallocation, make sure there is enough room to
   store YYADD more elements.  If not, allocate a new stack using
   YYSTACK_ALLOC, copy the existing elements, and adjust *YYBOTTOM,
   *YYTOP, and *YYCAPACITY to reflect the new capacity and memory
   location.  If *YYBOTTOM != YYBOTTOM_NO_FREE, then free the old stack
   using YYSTACK_FREE.  Return 0 if successful or if no reallocation is
   required.  Return YYENOMEM if memory is exhausted.  */
static int
yy_lac_stack_realloc (YYPTRDIFF_T *yycapacity, YYPTRDIFF_T yyadd,
#if YYDEBUG
                      char const *yydebug_prefix,
                      char const *yydebug_suffix,
#endif
                      yy_state_t **yybottom,
                      yy_state_t *yybottom_no_free,
                      yy_state_t **yytop, yy_state_t *yytop_empty)
{
  YYPTRDIFF_T yysize_old =
    *yytop == yytop_empty ? 0 : *yytop - *yybottom + 1;
  YYPTRDIFF_T yysize_new = yysize_old + yyadd;
  if (*yycapacity < yysize_new)
    {
      YYPTRDIFF_T yyalloc = 2 * yysize_new;
      yy_state_t *yybottom_new;
      /* Use YYMAXDEPTH for maximum stack size given that the stack
         should never need to grow larger than the main state stack
         needs to grow without LAC.  */
      if (YYMAXDEPTH < yysize_new)
        {
          YYDPRINTF ((stderr, "%smax size exceeded%s", yydebug_prefix,
                      yydebug_suffix));
          return YYENOMEM;
        }
      if (YYMAXDEPTH < yyalloc)
        yyalloc = YYMAXDEPTH;
      yybottom_new =
        YY_CAST (yy_state_t *,
                 YYSTACK_ALLOC (YY_CAST (YYSIZE_T,
                                         yyalloc * YYSIZEOF (*yybottom_new))));
      if (!yybottom_new)
        {
          YYDPRINTF ((stderr, "%srealloc failed%s", yydebug_prefix,
                      yydebug_suffix));
          return YYENOMEM;
        }
      if (*yytop != yytop_empty)
        {
          YYCOPY (yybottom_new, *yybottom, yysize_old);
          *yytop = yybottom_new + (yysize_old - 1);
        }
      if (*yybottom != yybottom_no_free)
        YYSTACK_FREE (*yybottom);
      *yybottom = yybottom_new;
      *yycapacity = yyalloc;
    }
  return 0;
}

/* Establish the initial context for the current lookahead if no initial
   context is currently established.

   We define a context as a snapshot of the parser stacks.  We define
   the initial context for a lookahead as the context in which the
   parser initially examines that lookahead in order to select a
   syntactic action.  Thus, if the lookahead eventually proves
   syntactically unacceptable (possibly in a later context reached via a
   series of reductions), the initial context can be used to determine
   the exact set of tokens that would be syntactically acceptable in the
   lookahead's place.  Moreover, it is the context after which any
   further semantic actions would be erroneous because they would be
   determined by a syntactically unacceptable token.

   YY_LAC_ESTABLISH should be invoked when a reduction is about to be
   performed in an inconsistent state (which, for the purposes of LAC,
   includes consistent states that don't know they're consistent because
   their default reductions have been disabled).  Iff there is a
   lookahead token, it should also be invoked before reporting a syntax
   error.  This latter case is for the sake of the debugging output.

   For parse.lac=full, the implementation of YY_LAC_ESTABLISH is as
   follows.  If no initial context is currently established for the
   current lookahead, then check if that lookahead can eventually be
   shifted if syntactic actions continue from the current context.
   Report a syntax error if it cannot.  */
#define YY_LAC_ESTABLISH                                                \
do {                                                                    \
  if (!yy_lac_established)                                              \
    {                                                                   \
      YYDPRINTF ((stderr,                                               \
                  "LAC: initial context established for %s\n",          \
                  yysymbol_name (yytoken)));                            \
      yy_lac_established = 1;                                           \
      switch (yy_lac (yyesa, &yyes, &yyes_capacity, yyssp, yytoken))    \
        {                                                               \
        case YYENOMEM:                                                  \
          YYNOMEM;                                                      \
        case 1:                                                         \
          goto yyerrlab;                                                \
        }                                                               \
    }                                                                   \
} while (0)

/* Discard any previous initial lookahead context because of Event,
   which may be a lookahead change or an invalidation of the currently
   established initial context for the current lookahead.

   The most common example of a lookahead change is a shift.  An example
   of both cases is syntax error recovery.  That is, a syntax error
   occurs when the lookahead is syntactically erroneous for the
   currently established initial context, so error recovery manipulates
   the parser stacks to try to find a new initial context in which the
   current lookahead is syntactically acceptable.  If it fails to find
   such a context, it discards the lookahead.  */
#if YYDEBUG
# define YY_LAC_DISCARD(Event)                                           \
do {                                                                     \
  if (yy_lac_established)                                                \
    {                                                                    \
      YYDPRINTF ((stderr, "LAC: initial context discarded due to "       \
                  Event "\n"));                                          \
      yy_lac_established = 0;                                            \
    }                                                                    \
} while (0)
#else
# define YY_LAC_DISCARD(Event) yy_lac_established = 0
#endif

/* Given the stack whose top is *YYSSP, return 0 iff YYTOKEN can
   eventually (after perhaps some reductions) be shifted, return 1 if
   not, or return YYENOMEM if memory is exhausted.  As preconditions and
   postconditions: *YYES_CAPACITY is the allocated size of the array to
   which *YYES points, and either *YYES = YYESA or *YYES points to an
   array allocated with YYSTACK_ALLOC.  yy_lac may overwrite the
   contents of either array, alter *YYES and *YYES_CAPACITY, and free
   any old *YYES other than YYESA.  */
static int
yy_lac (yy_state_t *yyesa, yy_state_t **yyes,
        YYPTRDIFF_T *yyes_capacity, yy_state_t *yyssp, yysymbol_kind_t yytoken)
{
  yy_state_t *yyes_prev = yyssp;
  yy_state_t *yyesp = yyes_prev;
  /* Reduce until we encounter a shift and thereby accept the token.  */
  YYDPRINTF ((stderr, "LAC: checking lookahead %s:", yysymbol_name (yytoken)));
  if (yytoken == YYSYMBOL_YYUNDEF)
    {
      YYDPRINTF ((stderr, " Always Err\n"));
      return 1;
    }
  while (1)
    {
      int yyrule = yypact[+*yyesp];
      if (yypact_value_is_default (yyrule)
          || (yyrule += yytoken) < 0 || YYLAST < yyrule
          || yycheck[yyrule] != yytoken)
        {
          /* Use the default action.  */
          yyrule = yydefact[+*yyesp];
          if (yyrule == 0)
            {
              YYDPRINTF ((stderr, " Err\n"));
              return 1;
            }
        }
      else
        {
          /* Use the action from yytable.  */
          yyrule = yytable[yyrule];
          if (yytable_value_is_error (yyrule))
            {
              YYDPRINTF ((stderr, " Err\n"));
              return 1;
            }
          if (0 < yyrule)
            {
              YYDPRINTF ((stderr, " S%d\n", yyrule));
              return 0;
            }
          yyrule = -yyrule;
        }
      /* By now we know we have to simulate a reduce.  */
      YYDPRINTF ((stderr, " R%d", yyrule - 1));
      {
        /* Pop the corresponding number of values from the stack.  */
        YYPTRDIFF_T yylen = yyr2[yyrule];
        /* First pop from the LAC stack as many tokens as possible.  */
        if (yyesp != yyes_prev)
          {
            YYPTRDIFF_T yysize = yyesp - *yyes + 1;
            if (yylen < yysize)
              {
                yyesp -= yylen;
                yylen = 0;
              }
            else
              {
                yyesp = yyes_prev;
                yylen -= yysize;
              }
          }
        /* Only afterwards look at the main stack.  */
        if (yylen)
          yyesp = yyes_prev -= yylen;
      }
      /* Push the resulting state of the reduction.  */
      {
        yy_state_fast_t yystate;
        {
          const int yylhs = yyr1[yyrule] - YYNTOKENS;
          const int yyi = yypgoto[yylhs] + *yyesp;
          yystate = (0 <= yyi && yyi <= YYLAST && yycheck[yyi] == *yyesp
                     ? yytable[yyi]
                     : yydefgoto[yylhs]);
        }
        if (yyesp == yyes_prev)
          {
            yyesp = *yyes;
            YY_IGNORE_USELESS_CAST_BEGIN
            *yyesp = YY_CAST (yy_state_t, yystate);
            YY_IGNORE_USELESS_CAST_END
          }
        else
          {
            if (yy_lac_stack_realloc (yyes_capacity, 1,
#if YYDEBUG
                                      " (", ")",
#endif
                                      yyes, yyesa, &yyesp, yyes_prev))
              {
                YYDPRINTF ((stderr, "\n"));
                return YYENOMEM;
              }
            YY_IGNORE_USELESS_CAST_BEGIN
            *++yyesp = YY_CAST (yy_state_t, yystate);
            YY_IGNORE_USELESS_CAST_END
          }
        YYDPRINTF ((stderr, " G%d", yystate));
      }
    }
}

/* Context of a parse error.  */
typedef struct
{
  yy_state_t *yyssp;
  yy_state_t *yyesa;
  yy_state_t **yyes;
  YYPTRDIFF_T *yyes_capacity;
  yysymbol_kind_t yytoken;
} yypcontext_t;

/* Put in YYARG at most YYARGN of the expected tokens given the
   current YYCTX, and return the number of tokens stored in YYARG.  If
   YYARG is null, return the number of expected tokens (guaranteed to
   be less than YYNTOKENS).  Return YYENOMEM on memory exhaustion.
   Return 0 if there are more than YYARGN expected tokens, yet fill
   YYARG up to YYARGN. */
static int
yypcontext_expected_tokens (const yypcontext_t *yyctx,
                            yysymbol_kind_t yyarg[], int yyargn)
{
  /* Actual size of YYARG. */
  int yycount = 0;

  int yyx;
  for (yyx = 0; yyx < YYNTOKENS; ++yyx)
    {
      yysymbol_kind_t yysym = YY_CAST (yysymbol_kind_t, yyx);
      if (yysym != YYSYMBOL_YYerror && yysym != YYSYMBOL_YYUNDEF)
        switch (yy_lac (yyctx->yyesa, yyctx->yyes, yyctx->yyes_capacity, yyctx->yyssp, yysym))
          {
          case YYENOMEM:
            return YYENOMEM;
          case 1:
            continue;
          default:
            if (!yyarg)
              ++yycount;
            else if (yycount == yyargn)
              return 0;
            else
              yyarg[yycount++] = yysym;
          }
    }
  if (yyarg && yycount == 0 && 0 < yyargn)
    yyarg[0] = YYSYMBOL_YYEMPTY;
  return yycount;
}




#ifndef yystrlen
# if defined __GLIBC__ && defined _STRING_H
#  define yystrlen(S) (YY_CAST (YYPTRDIFF_T, strlen (S)))
# else
/* Return the length of YYSTR.  */
static YYPTRDIFF_T
yystrlen (const char *yystr)
{
  YYPTRDIFF_T yylen;
  for (yylen = 0; yystr[yylen]; yylen++)
    continue;
  return yylen;
}
# endif
#endif

#ifndef yystpcpy
# if defined __GLIBC__ && defined _STRING_H && defined _GNU_SOURCE
#  define yystpcpy stpcpy
# else
/* Copy YYSRC to YYDEST, returning the address of the terminating '\0' in
   YYDEST.  */
static char *
yystpcpy (char *yydest, const char *yysrc)
{
  char *yyd = yydest;
  const char *yys = yysrc;

  while ((*yyd++ = *yys++) != '\0')
    continue;

  return yyd - 1;
}
# endif
#endif



static int
yy_syntax_error_arguments (const yypcontext_t *yyctx,
                           yysymbol_kind_t yyarg[], int yyargn)
{
  /* Actual size of YYARG. */
  int yycount = 0;
  /* There are many possibilities here to consider:
     - If this state is a consistent state with a default action, then
       the only way this function was invoked is if the default action
       is an error action.  In that case, don't check for expected
       tokens because there are none.
     - The only way there can be no lookahead present (in yychar) is if
       this state is a consistent state with a default action.  Thus,
       detecting the absence of a lookahead is sufficient to determine
       that there is no unexpected or expected token to report.  In that
       case, just report a simple "syntax error".
     - Don't assume there isn't a lookahead just because this state is a
       consistent state with a default action.  There might have been a
       previous inconsistent state, consistent state with a non-default
       action, or user semantic action that manipulated yychar.
       In the first two cases, it might appear that the current syntax
       error should have been detected in the previous state when yy_lac
       was invoked.  However, at that time, there might have been a
       different syntax error that discarded a different initial context
       during error recovery, leaving behind the current lookahead.
  */
  if (yyctx->yytoken != YYSYMBOL_YYEMPTY)
    {
      int yyn;
      YYDPRINTF ((stderr, "Constructing syntax error message\n"));
      if (yyarg)
        yyarg[yycount] = yyctx->yytoken;
      ++yycount;
      yyn = yypcontext_expected_tokens (yyctx,
                                        yyarg ? yyarg + 1 : yyarg, yyargn - 1);
      if (yyn == YYENOMEM)
        return YYENOMEM;
      else if (yyn == 0)
        YYDPRINTF ((stderr, "No expected tokens.\n"));
      else
        yycount += yyn;
    }
  return yycount;
}

/* Copy into *YYMSG, which is of size *YYMSG_ALLOC, an error message
   about the unexpected token YYTOKEN for the state stack whose top is
   YYSSP.  In order to see if a particular token T is a
   valid looakhead, invoke yy_lac (YYESA, YYES, YYES_CAPACITY, YYSSP, T).

   Return 0 if *YYMSG was successfully written.  Return -1 if *YYMSG is
   not large enough to hold the message.  In that case, also set
   *YYMSG_ALLOC to the required number of bytes.  Return YYENOMEM if the
   required number of bytes is too large to store or if
   yy_lac returned YYENOMEM.  */
static int
yysyntax_error (YYPTRDIFF_T *yymsg_alloc, char **yymsg,
                const yypcontext_t *yyctx)
{
  enum { YYARGS_MAX = 5 };
  /* Internationalized format string. */
  const char *yyformat = YY_NULLPTR;
  /* Arguments of yyformat: reported tokens (one for the "unexpected",
     one per "expected"). */
  yysymbol_kind_t yyarg[YYARGS_MAX];
  /* Cumulated lengths of YYARG.  */
  YYPTRDIFF_T yysize = 0;

  /* Actual size of YYARG. */
  int yycount = yy_syntax_error_arguments (yyctx, yyarg, YYARGS_MAX);
  if (yycount == YYENOMEM)
    return YYENOMEM;

  switch (yycount)
    {
#define YYCASE_(N, S)                       \
      case N:                               \
        yyformat = S;                       \
        break
    default: /* Avoid compiler warnings. */
      YYCASE_(0, YY_("syntax error"));
      YYCASE_(1, YY_("syntax error, unexpected %s"));
      YYCASE_(2, YY_("syntax error, unexpected %s, expecting %s"));
      YYCASE_(3, YY_("syntax error, unexpected %s, expecting %s or %s"));
      YYCASE_(4, YY_("syntax error, unexpected %s, expecting %s or %s or %s"));
      YYCASE_(5, YY_("syntax error, unexpected %s, expecting %s or %s or %s or %s"));
#undef YYCASE_
    }

  /* Compute error message size.  Don't count the "%s"s, but reserve
     room for the terminator.  */
  yysize = yystrlen (yyformat) - 2 * yycount + 1;
  {
    int yyi;
    for (yyi = 0; yyi < yycount; ++yyi)
      {
        YYPTRDIFF_T yysize1
          = yysize + yystrlen (yysymbol_name (yyarg[yyi]));
        if (yysize <= yysize1 && yysize1 <= YYSTACK_ALLOC_MAXIMUM)
          yysize = yysize1;
        else
          return YYENOMEM;
      }
  }

  if (*yymsg_alloc < yysize)
    {
      *yymsg_alloc = 2 * yysize;
      if (! (yysize <= *yymsg_alloc
             && *yymsg_alloc <= YYSTACK_ALLOC_MAXIMUM))
        *yymsg_alloc = YYSTACK_ALLOC_MAXIMUM;
      return -1;
    }

  /* Avoid sprintf, as that infringes on the user's name space.
     Don't have undefined behavior even if the translation
     produced a string with the wrong number of "%s"s.  */
  {
    char *yyp = *yymsg;
    int yyi = 0;
    while ((*yyp = *yyformat) != '\0')
      if (*yyp == '%' && yyformat[1] == 's' && yyi < yycount)
        {
          yyp = yystpcpy (yyp, yysymbol_name (yyarg[yyi++]));
          yyformat += 2;
        }
      else
        {
          ++yyp;
          ++yyformat;
        }
  }
  return 0;
}


/*-----------------------------------------------.
| Release the memory associated to this symbol.  |
`-----------------------------------------------*/

static void
yydestruct (const char *yymsg,
            yysymbol_kind_t yykind, YYSTYPE *yyvaluep)
{
  YY_USE (yyvaluep);
  if (!yymsg)
    yymsg = "Deleting";
  YY_SYMBOL_PRINT (yymsg, yykind, yyvaluep, yylocationp);

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/* Lookahead token kind.  */
int yychar;

/* The semantic value of the lookahead symbol.  */
YYSTYPE yylval;
/* Number of syntax errors so far.  */
int yynerrs;




/*----------.
| yyparse.  |
`----------*/

int
yyparse (void)
{
    yy_state_fast_t yystate = 0;
    /* Number of tokens to shift before error messages enabled.  */
    int yyerrstatus = 0;

    /* Refer to the stacks through separate pointers, to allow yyoverflow
       to reallocate them elsewhere.  */

    /* Their size.  */
    YYPTRDIFF_T yystacksize = YYINITDEPTH;

    /* The state stack: array, bottom, top.  */
    yy_state_t yyssa[YYINITDEPTH];
    yy_state_t *yyss = yyssa;
    yy_state_t *yyssp = yyss;

    /* The semantic value stack: array, bottom, top.  */
    YYSTYPE yyvsa[YYINITDEPTH];
    YYSTYPE *yyvs = yyvsa;
    YYSTYPE *yyvsp = yyvs;

    yy_state_t yyesa[20];
    yy_state_t *yyes = yyesa;
    YYPTRDIFF_T yyes_capacity = 20 < YYMAXDEPTH ? 20 : YYMAXDEPTH;

  /* Whether LAC context is established.  A Boolean.  */
  int yy_lac_established = 0;
  int yyn;
  /* The return value of yyparse.  */
  int yyresult;
  /* Lookahead symbol kind.  */
  yysymbol_kind_t yytoken = YYSYMBOL_YYEMPTY;
  /* The variables used to return semantic value and location from the
     action routines.  */
  YYSTYPE yyval;

  /* Buffer for error messages, and its allocated size.  */
  char yymsgbuf[128];
  char *yymsg = yymsgbuf;
  YYPTRDIFF_T yymsg_alloc = sizeof yymsgbuf;

#define YYPOPSTACK(N)   (yyvsp -= (N), yyssp -= (N))

  /* The number of symbols on the RHS of the reduced rule.
     Keep to zero when no symbol should be popped.  */
  int yylen = 0;

  YYDPRINTF ((stderr, "Starting parse\n"));

  yychar = YYEMPTY; /* Cause a token to be read.  */

  goto yysetstate;


/*------------------------------------------------------------.
| yynewstate -- push a new state, which is found in yystate.  |
`------------------------------------------------------------*/
yynewstate:
  /* In all cases, when you get here, the value and location stacks
     have just been pushed.  So pushing a state here evens the stacks.  */
  yyssp++;


/*--------------------------------------------------------------------.
| yysetstate -- set current state (the top of the stack) to yystate.  |
`--------------------------------------------------------------------*/
yysetstate:
  YYDPRINTF ((stderr, "Entering state %d\n", yystate));
  YY_ASSERT (0 <= yystate && yystate < YYNSTATES);
  YY_IGNORE_USELESS_CAST_BEGIN
  *yyssp = YY_CAST (yy_state_t, yystate);
  YY_IGNORE_USELESS_CAST_END
  YY_STACK_PRINT (yyss, yyssp);

  if (yyss + yystacksize - 1 <= yyssp)
#if !defined yyoverflow && !defined YYSTACK_RELOCATE
    YYNOMEM;
#else
    {
      /* Get the current used size of the three stacks, in elements.  */
      YYPTRDIFF_T yysize = yyssp - yyss + 1;

# if defined yyoverflow
      {
        /* Give user a chance to reallocate the stack.  Use copies of
           these so that the &'s don't force the real ones into
           memory.  */
        yy_state_t *yyss1 = yyss;
        YYSTYPE *yyvs1 = yyvs;

        /* Each stack pointer address is followed by the size of the
           data in use in that stack, in bytes.  This used to be a
           conditional around just the two extra args, but that might
           be undefined if yyoverflow is a macro.  */
        yyoverflow (YY_("memory exhausted"),
                    &yyss1, yysize * YYSIZEOF (*yyssp),
                    &yyvs1, yysize * YYSIZEOF (*yyvsp),
                    &yystacksize);
        yyss = yyss1;
        yyvs = yyvs1;
      }
# else /* defined YYSTACK_RELOCATE */
      /* Extend the stack our own way.  */
      if (YYMAXDEPTH <= yystacksize)
        YYNOMEM;
      yystacksize *= 2;
      if (YYMAXDEPTH < yystacksize)
        yystacksize = YYMAXDEPTH;

      {
        yy_state_t *yyss1 = yyss;
        union yyalloc *yyptr =
          YY_CAST (union yyalloc *,
                   YYSTACK_ALLOC (YY_CAST (YYSIZE_T, YYSTACK_BYTES (yystacksize))));
        if (! yyptr)
          YYNOMEM;
        YYSTACK_RELOCATE (yyss_alloc, yyss);
        YYSTACK_RELOCATE (yyvs_alloc, yyvs);
#  undef YYSTACK_RELOCATE
        if (yyss1 != yyssa)
          YYSTACK_FREE (yyss1);
      }
# endif

      yyssp = yyss + yysize - 1;
      yyvsp = yyvs + yysize - 1;

      YY_IGNORE_USELESS_CAST_BEGIN
      YYDPRINTF ((stderr, "Stack size increased to %ld\n",
                  YY_CAST (long, yystacksize)));
      YY_IGNORE_USELESS_CAST_END

      if (yyss + yystacksize - 1 <= yyssp)
        YYABORT;
    }
#endif /* !defined yyoverflow && !defined YYSTACK_RELOCATE */


  if (yystate == YYFINAL)
    YYACCEPT;

  goto yybackup;


/*-----------.
| yybackup.  |
`-----------*/
yybackup:
  /* Do appropriate processing given the current state.  Read a
     lookahead token if we need one and don't already have one.  */

  /* First try to decide what to do without reference to lookahead token.  */
  yyn = yypact[yystate];
  if (yypact_value_is_default (yyn))
    goto yydefault;

  /* Not known => get a lookahead token if don't already have one.  */

  /* YYCHAR is either empty, or end-of-input, or a valid lookahead.  */
  if (yychar == YYEMPTY)
    {
      YYDPRINTF ((stderr, "Reading a token\n"));
      yychar = yylex ();
    }

  if (yychar <= YYEOF)
    {
      yychar = YYEOF;
      yytoken = YYSYMBOL_YYEOF;
      YYDPRINTF ((stderr, "Now at end of input.\n"));
    }
  else if (yychar == YYerror)
    {
      /* The scanner already issued an error message, process directly
         to error recovery.  But do not keep the error token as
         lookahead, it is too special and may lead us to an endless
         loop in error recovery. */
      yychar = YYUNDEF;
      yytoken = YYSYMBOL_YYerror;
      goto yyerrlab1;
    }
  else
    {
      yytoken = YYTRANSLATE (yychar);
      YY_SYMBOL_PRINT ("Next token is", yytoken, &yylval, &yylloc);
    }

  /* If the proper action on seeing token YYTOKEN is to reduce or to
     detect an error, take that action.  */
  yyn += yytoken;
  if (yyn < 0 || YYLAST < yyn || yycheck[yyn] != yytoken)
    {
      YY_LAC_ESTABLISH;
      goto yydefault;
    }
  yyn = yytable[yyn];
  if (yyn <= 0)
    {
      if (yytable_value_is_error (yyn))
        goto yyerrlab;
      yyn = -yyn;
      YY_LAC_ESTABLISH;
      goto yyreduce;
    }

  /* Count tokens shifted since error; after three, turn off error
     status.  */
  if (yyerrstatus)
    yyerrstatus--;

  /* Shift the lookahead token.  */
  YY_SYMBOL_PRINT ("Shifting", yytoken, &yylval, &yylloc);
  yystate = yyn;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END

  /* Discard the shifted token.  */
  yychar = YYEMPTY;
  YY_LAC_DISCARD ("shift");
  goto yynewstate;


/*-----------------------------------------------------------.
| yydefault -- do the default action for the current state.  |
`-----------------------------------------------------------*/
yydefault:
  yyn = yydefact[yystate];
  if (yyn == 0)
    goto yyerrlab;
  goto yyreduce;


/*-----------------------------.
| yyreduce -- do a reduction.  |
`-----------------------------*/
yyreduce:
  /* yyn is the number of a rule to reduce with.  */
  yylen = yyr2[yyn];

  /* If YYLEN is nonzero, implement the default value of the action:
     '$$ = $1'.

     Otherwise, the following line sets YYVAL to garbage.
     This behavior is undocumented and Bison
     users should not rely upon it.  Assigning to YYVAL
     unconditionally makes the parser a bit smaller, and it avoids a
     GCC warning that YYVAL may be used uninitialized.  */
  yyval = yyvsp[1-yylen];


  YY_REDUCE_PRINT (yyn);
  {
    int yychar_backup = yychar;
    switch (yyn)
      {
  case 2: /* all: program  */
#line 244 "src/compiler/internal/grammar.y"
          { rule_program((yyval.node)); }
#line 2509 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 3: /* program: program def possible_semi_colon  */
#line 248 "src/compiler/internal/grammar.y"
                                  { if (class_def_cooldown) class_def_cooldown--; CREATE_TWO_VALUES((yyval.node), 0, (yyvsp[-2].node), (yyvsp[-1].node)); }
#line 2515 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 4: /* program: %empty  */
#line 249 "src/compiler/internal/grammar.y"
                        { (yyval.node) = 0; }
#line 2521 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 6: /* possible_semi_colon: ';'  */
#line 254 "src/compiler/internal/grammar.y"
        { yywarn("Extra ';'. Ignored."); }
#line 2527 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 7: /* inheritance: type_modifier_list L_INHERIT string_con1 ';'  */
#line 258 "src/compiler/internal/grammar.y"
                                               { if (rule_inheritence(&(yyval.node), (yyvsp[-3].number), (yyvsp[-1].string))) { YYACCEPT; } }
#line 2533 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 8: /* real: L_REAL  */
#line 262 "src/compiler/internal/grammar.y"
         { CREATE_REAL((yyval.node), (yyvsp[0].real)); }
#line 2539 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 9: /* number: L_NUMBER  */
#line 266 "src/compiler/internal/grammar.y"
           { CREATE_NUMBER((yyval.node), (yyvsp[0].number)); }
#line 2545 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 10: /* optional_star: %empty  */
#line 270 "src/compiler/internal/grammar.y"
                        { (yyval.number) = 0; }
#line 2551 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 11: /* optional_star: '*'  */
#line 271 "src/compiler/internal/grammar.y"
                { (yyval.number) = TYPE_MOD_ARRAY; }
#line 2557 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 12: /* block_or_semi: block  */
#line 276 "src/compiler/internal/grammar.y"
          {
            (yyval.node) = (yyvsp[0].decl).node;
            if (!(yyval.node)) {
              CREATE_RETURN((yyval.node), 0);
            }
          }
#line 2568 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 13: /* block_or_semi: ';'  */
#line 282 "src/compiler/internal/grammar.y"
          { (yyval.node) = 0; }
#line 2574 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 14: /* block_or_semi: error  */
#line 283 "src/compiler/internal/grammar.y"
          { (yyval.node) = 0; }
#line 2580 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 15: /* identifier: L_DEFINED_NAME  */
#line 287 "src/compiler/internal/grammar.y"
                                  { (yyval.string) = scratch_copy((yyvsp[0].ihe)->name); }
#line 2586 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 17: /* $@1: %empty  */
#line 292 "src/compiler/internal/grammar.y"
                                  { (yyvsp[-2].number) = rule_func_type((yyvsp[-2].number), (yyvsp[-1].number), (yyvsp[0].string)); }
#line 2592 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 18: /* @2: %empty  */
#line 293 "src/compiler/internal/grammar.y"
                                  { (yyval.number) = rule_func_proto((yyvsp[-6].number), (yyvsp[-5].number), &(yyvsp[-4].string), (yyvsp[-1].argument)); }
#line 2598 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 19: /* function: type optional_star identifier $@1 '(' argument ')' @2 block_or_semi  */
#line 294 "src/compiler/internal/grammar.y"
                                  { rule_func(&(yyval.node), (yyvsp[-8].number), (yyvsp[-7].number), (yyvsp[-6].string), (yyvsp[-3].argument), &(yyvsp[-1].number), &(yyvsp[0].node)); }
#line 2604 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 21: /* def: type name_list ';'  */
#line 300 "src/compiler/internal/grammar.y"
                                  {
                                    if (!((yyvsp[-2].number) & ~(DECL_MODS))) {
                                      /* A typeless declaration right after a class body is
                                       * almost certainly the C-style combined form
                                       * 'class Foo { int x; } var;'. LPC does not support it:
                                       * it parses as a class declaration plus a separate
                                       * typeless global, so 'var' would silently get unknown
                                       * type and every later '->' would fail confusingly. */
                                      if (class_def_cooldown == 1) {
                                        yyerror("Variable declaration cannot follow a class body "
                                                "directly; declare it separately with the class "
                                                "type: 'class Name varname;'");
                                      } else if (pragmas & PRAGMA_STRICT_TYPES) {
                                        yyerror("Missing type for global variable declaration");
                                      }
                                    }
                                    // Global initializer blocks use compiler locals while
                                    // building the single __INIT frame. Their names must
                                    // leave scope before the next top-level definition,
                                    // but their slot high-water remains available to __INIT.
                                    release_local_names(0);
                                    (yyval.node) = 0;
                                  }
#line 2632 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 25: /* modifier_change: type_modifier_list ':'  */
#line 330 "src/compiler/internal/grammar.y"
                                  {
                                    if (!(yyvsp[-1].number))
                                      yyerror("modifier list may not be empty.");

                                    if ((yyvsp[-1].number) & FUNC_VARARGS) {
                                      yyerror("Illegal modifier 'varargs' in global modifier list.");
                                      (yyvsp[-1].number) &= ~FUNC_VARARGS;
                                    }

                                    if (!((yyvsp[-1].number) & DECL_ACCESS)) (yyvsp[-1].number) |= DECL_PUBLIC;
                                    global_modifiers = (yyvsp[-1].number);
                                    (yyval.node) = 0;
                                  }
#line 2650 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 26: /* member_name: optional_star identifier  */
#line 347 "src/compiler/internal/grammar.y"
                                  {
                                    /* At this point, the current_type here is only a basic_type */
                                    /* and cannot be unused yet - Sym */

                                    if (current_type == TYPE_VOID)
                                      yyerror("Illegal to declare class member of type void.");
                                    add_local_name((yyvsp[0].string), current_type | (yyvsp[-1].number));
                                    scratch_free((yyvsp[0].string));
                                  }
#line 2664 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 30: /* $@3: %empty  */
#line 365 "src/compiler/internal/grammar.y"
                           { current_type = (yyvsp[0].number); }
#line 2670 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 32: /* @4: %empty  */
#line 370 "src/compiler/internal/grammar.y"
                                             { (yyvsp[-2].ihe) = rule_define_class(&(yyval.number), (yyvsp[-1].string)); }
#line 2676 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 33: /* type_decl: type_modifier_list L_CLASS identifier '{' @4 member_list '}'  */
#line 371 "src/compiler/internal/grammar.y"
                                             { rule_define_class_members((yyvsp[-5].ihe), (yyvsp[-2].number)); (yyval.node) = 0; }
#line 2682 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 35: /* new_local_name: L_DEFINED_NAME  */
#line 377 "src/compiler/internal/grammar.y"
                                            {
                                              if ((yyvsp[0].ihe)->dn.local_num != -1) {
                                                yyerror("Illegal to redeclare local name '%s'", (yyvsp[0].ihe)->name);
                                              }
                                              (yyval.string) = scratch_copy((yyvsp[0].ihe)->name);
                                            }
#line 2693 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 37: /* atomic_type: L_PROMISE  */
#line 388 "src/compiler/internal/grammar.y"
                                            {
                                              (yyval.number) = promise_of_type(TYPE_ANY);
                                            }
#line 2701 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 38: /* atomic_type: L_PROMISE '<' basic_type optional_star L_ORDER  */
#line 392 "src/compiler/internal/grammar.y"
                                            {
                                              if ((yyvsp[0].number) != F_GT) {
                                                yyerror("Expected '>' after promise payload type.");
                                                (yyval.number) = promise_of_type(TYPE_ANY);
                                              } else {
                                                (yyval.number) = promise_of_type((yyvsp[-2].number) | (yyvsp[-1].number));
                                              }
                                            }
#line 2714 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 39: /* atomic_type: L_CLASS L_DEFINED_NAME  */
#line 401 "src/compiler/internal/grammar.y"
                                            {
                                              if ((yyvsp[0].ihe)->dn.class_num == -1) {
                                                yyerror("Undefined class '%s'", (yyvsp[0].ihe)->name);
                                                (yyval.number) = TYPE_ANY;
                                              } else {
                                                (yyval.number) = (yyvsp[0].ihe)->dn.class_num | TYPE_MOD_CLASS;
                                              }
                                            }
#line 2727 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 40: /* atomic_type: L_CLASS L_IDENTIFIER  */
#line 410 "src/compiler/internal/grammar.y"
                                            {
                                              yyerror("Undefined class '%s'", (yyvsp[0].string));
                                              (yyval.number) = TYPE_ANY;
                                            }
#line 2736 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 42: /* opt_atomic_type: %empty  */
#line 418 "src/compiler/internal/grammar.y"
                        { (yyval.number) = TYPE_ANY; }
#line 2742 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 44: /* basic_type: opt_atomic_type L_ARRAY  */
#line 423 "src/compiler/internal/grammar.y"
                            { (yyval.number) = (yyvsp[-1].number) | TYPE_MOD_ARRAY; }
#line 2748 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 46: /* arg_type: basic_type ref  */
#line 428 "src/compiler/internal/grammar.y"
                   { (yyval.number) = (yyvsp[-1].number) | LOCAL_MOD_REF; }
#line 2754 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 47: /* optional_default_arg_value: %empty  */
#line 432 "src/compiler/internal/grammar.y"
         { (yyval.node) = 0; }
#line 2760 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 48: /* optional_default_arg_value: ':' L_FUNCTION_OPEN comma_expr ':' ')'  */
#line 433 "src/compiler/internal/grammar.y"
                                          {
    if (CONFIG_INT(__RC_WOMBLES__)) {
        if(*(outp-2) != ':') {
          yyerror("End of functional not found");
        }
    }
    if (current_function_context->num_locals)
        yyerror("Illegal to use local variable in functional.");
    if (current_function_context->values_list->r.expr)
        current_function_context->values_list->r.expr->kind = current_function_context->values_list->kind;

    (yyval.node) = new_node();
    (yyval.node)->kind = NODE_FUNCTION_CONSTRUCTOR;
    (yyval.node)->type = TYPE_FUNCTION;
    (yyval.node)->l.expr = (yyvsp[-2].node);
    (yyval.node)->r.expr = nullptr; // no arguments
    (yyval.node)->v.number = FP_FUNCTIONAL + 0 /* args */;
    pop_function_context();
}
#line 2784 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 49: /* new_arg: arg_type optional_star  */
#line 455 "src/compiler/internal/grammar.y"
                                              {
                                                (yyval.number) = (yyvsp[-1].number) | (yyvsp[0].number);
                                                if ((yyvsp[-1].number) != TYPE_VOID)
                                                  add_local_name("", (yyvsp[-1].number) | (yyvsp[0].number));
                                              }
#line 2794 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 50: /* new_arg: arg_type optional_star new_local_name optional_default_arg_value  */
#line 461 "src/compiler/internal/grammar.y"
                                              {
                                                if ((yyvsp[-3].number) == TYPE_VOID)
                                                  yyerror("Illegal to declare argument of type void.");
                                                add_local_name((yyvsp[-1].string), (yyvsp[-3].number) | (yyvsp[-2].number), (yyvsp[0].node));
                                                scratch_free((yyvsp[-1].string));
                                                (yyval.number) = (yyvsp[-3].number) | (yyvsp[-2].number);
                                              }
#line 2806 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 51: /* new_arg: new_local_name  */
#line 469 "src/compiler/internal/grammar.y"
                                              {
                                                if (exact_types) {
                                                  yyerror("Missing type for argument");
                                                }
                                                add_local_name((yyvsp[0].string), TYPE_ANY);
                                                scratch_free((yyvsp[0].string));
                                                (yyval.number) = TYPE_ANY;
                                              }
#line 2819 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 52: /* argument: %empty  */
#line 481 "src/compiler/internal/grammar.y"
            {
      (yyval.argument).num_arg = 0;
      (yyval.argument).flags = 0;
    }
#line 2828 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 54: /* argument: argument_list L_DOT_DOT_DOT  */
#line 487 "src/compiler/internal/grammar.y"
    {
      // #1247 A-2 (upstream grammar_rules_types.cc): '...' needs a preceding
      // named parameter; with none (e.g. `foo(void ...)`) max_num_locals is 0
      // and the type lookup below would read type_of_locals_ptr[-1].
      if (max_num_locals <= 0) {
        yyerror("'...' requires a preceding parameter to hold the remaining arguments.");
        (yyval.argument) = (yyvsp[-1].argument);
        (yyval.argument).flags = 0;
      } else {
        int x = type_of_locals_ptr[max_num_locals-1];
        int lt = x & ~LOCAL_MODS;

        (yyval.argument) = (yyvsp[-1].argument);
        (yyval.argument).flags |= ARG_IS_VARARGS;

        if (x & LOCAL_MOD_REF) {
          yyerror("Variable to hold remainder of args may not be a reference");
          x &= ~LOCAL_MOD_REF;
        }
        if (lt != TYPE_ANY && !(lt & TYPE_MOD_ARRAY))
          yywarn("Variable to hold remainder of arguments should be an array.");
      }
    }
#line 2856 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 55: /* argument_list: new_arg  */
#line 514 "src/compiler/internal/grammar.y"
    {
      if (((yyvsp[0].number) & TYPE_MASK) == TYPE_VOID && !((yyvsp[0].number) & TYPE_MOD_CLASS)) {
        if ((yyvsp[0].number) & ~TYPE_MASK)
          yyerror("Illegal to declare argument of type void.");
        (yyval.argument).num_arg = 0;
      } else {
        (yyval.argument).num_arg = 1;
      }
      (yyval.argument).flags = 0;
    }
#line 2871 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 56: /* argument_list: argument_list ',' new_arg  */
#line 525 "src/compiler/internal/grammar.y"
    {
      if (!(yyval.argument).num_arg)    /* first arg was void w/no name */
        yyerror("argument of type void must be the only argument.");
      if (((yyvsp[0].number) & TYPE_MASK) == TYPE_VOID && !((yyvsp[0].number) & TYPE_MOD_CLASS))
        yyerror("Illegal to declare argument of type void.");

      (yyval.argument) = (yyvsp[-2].argument);
      (yyval.argument).num_arg++;
    }
#line 2885 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 57: /* type_modifier_list: %empty  */
#line 538 "src/compiler/internal/grammar.y"
            {
      (yyval.number) = 0;
    }
#line 2893 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 58: /* type_modifier_list: L_TYPE_MODIFIER type_modifier_list  */
#line 542 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-1].number) | (yyvsp[0].number);
      int acc_mod = (yyval.number) & DECL_ACCESS;
#ifdef SENSIBLE_MODIFIERS
      if (acc_mod & (acc_mod - 1)) {
        char buf[256];
        char *end = EndOf(buf);
        get_type_modifiers(buf, end, acc_mod);
        yyerror("Multiple access modifiers (%s)", buf);
        (yyval.number) = DECL_PUBLIC;
      }
#endif
    }
#line 2911 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 59: /* type: type_modifier_list opt_basic_type  */
#line 559 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = PACK_TYPE_MODS((yyvsp[-1].number)) | (yyvsp[0].number);
      current_type = (yyval.number);
    }
#line 2920 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 60: /* cast: '(' basic_type optional_star ')'  */
#line 567 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) | (yyvsp[-1].number);
    }
#line 2928 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 62: /* opt_basic_type: %empty  */
#line 575 "src/compiler/internal/grammar.y"
            {
      (yyval.number) = TYPE_UNKNOWN;
    }
#line 2936 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 65: /* new_name: optional_star identifier  */
#line 587 "src/compiler/internal/grammar.y"
    {
      if (PACKED_TYPE_MODS(current_type) & FUNC_VARARGS){
        yyerror("Illegal to declare varargs variable.");
        current_type &= ~PACK_TYPE_MODS(FUNC_VARARGS);
      }
      /* Now it is ok to merge the two
       * remember that class_num and varargs was the reason for above
       * Do the merging once only per row of decls
       */

      if (PACKED_TYPE_MODS(current_type)){
        current_type = PACKED_TYPE_MODS(current_type) | PACKED_TYPE_BASIC(current_type);
      }

      current_type |= global_modifiers;

      if (!(current_type & DECL_ACCESS)) current_type |= DECL_PUBLIC;

      if ((current_type & ~DECL_MODS) == TYPE_VOID)
        yyerror("Illegal to declare global variable of type void.");

      int var_index = define_new_variable((yyvsp[0].string), current_type | (yyvsp[-1].number));
      if (!(yyvsp[-1].number) && (current_type & ~DECL_MODS) == TYPE_REAL) {
        parse_node_t *expr_node, *real_node, *newnode;
        CREATE_REAL(real_node, 0.0);
        CREATE_BINARY_OP(expr_node, F_VOID_ASSIGN, 0, real_node, 0);
        CREATE_OPCODE_1(expr_node->r.expr, F_GLOBAL_LVALUE, 0, var_index);
        newnode = comp_trees[TREE_INIT];
        CREATE_TWO_VALUES(comp_trees[TREE_INIT], 0, newnode, expr_node);
      }
      scratch_free((yyvsp[0].string));
    }
#line 2973 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 66: /* new_name: optional_star identifier L_ASSIGN expr0  */
#line 620 "src/compiler/internal/grammar.y"
    {
      parse_node_t *expr, *newnode;
      int type;

      if (PACKED_TYPE_MODS(current_type) & FUNC_VARARGS){
        yyerror("Illegal to declare varargs variable.");
        current_type &= ~PACK_TYPE_MODS(FUNC_VARARGS);
      }

      if (PACKED_TYPE_MODS(current_type)){
        current_type = PACKED_TYPE_MODS(current_type) | PACKED_TYPE_BASIC(current_type);
      }

      current_type |= global_modifiers;

      if (!(current_type & DECL_ACCESS)) current_type |= DECL_PUBLIC;

      if ((current_type & ~DECL_MODS) == TYPE_VOID)
        yyerror("Illegal to declare global variable of type void.");

      if ((yyvsp[-1].number) != F_ASSIGN)
        yyerror("Only '=' is legal in initializers.");

      /* ignore current_type == 0, which gets a missing type error
         later anyway */
      if (current_type) {
        type = (current_type | (yyvsp[-3].number)) & ~DECL_MODS;
        if ((current_type & ~DECL_MODS) == TYPE_VOID)
          yyerror("Illegal to declare global variable of type void.");
        if (!compatible_types(type, (yyvsp[0].node)->type)) {
          char buff[256];
          char *end = EndOf(buff);
          char *p;

          p = strput(buff, end, "Type mismatch ");
          p = get_two_types(p, end, type, (yyvsp[0].node)->type);
          p = strput(p, end, " when initializing ");
          p = strput(p, end, (yyvsp[-2].string));
          yyerror("%s", buff);
        }
      } else type = 0;
      (yyvsp[0].node) = do_promotions((yyvsp[0].node), type);

      CREATE_BINARY_OP(expr, F_VOID_ASSIGN, 0, (yyvsp[0].node), 0);
      CREATE_OPCODE_1(expr->r.expr, F_GLOBAL_LVALUE, 0,
          define_new_variable((yyvsp[-2].string), current_type | (yyvsp[-3].number)));
      newnode = comp_trees[TREE_INIT];
      CREATE_TWO_VALUES(comp_trees[TREE_INIT], 0,
          newnode, expr);
      scratch_free((yyvsp[-2].string));
    }
#line 3029 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 67: /* @5: %empty  */
#line 675 "src/compiler/internal/grammar.y"
    { (yyval.number) = current_number_of_locals; }
#line 3035 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 68: /* block: '{' @5 block_statements '}'  */
#line 677 "src/compiler/internal/grammar.y"
    {
      (yyval.decl).node = (yyvsp[-1].decl).node;
      (yyval.decl).num = current_number_of_locals - (yyvsp[-2].number);  /* calculate locals declared in this block */
      // Error recovery can discard a nested scope opener before its
      // restoration action runs. Never pass a negative count to pop_n_locals.
      if ((yyval.decl).num < 0) (yyval.decl).num = 0;
    }
#line 3047 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 72: /* local_declarations: %empty  */
#line 690 "src/compiler/internal/grammar.y"
            {
      (yyval.decl).node = 0;
      (yyval.decl).num = 0;
    }
#line 3056 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 73: /* $@6: %empty  */
#line 695 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[0].number) == TYPE_VOID)
        yyerror("Illegal to declare local variable of type void.");
      /* can't do this in basic_type b/c local_name_list contains
       * expr0 which contains cast which contains basic_type
       */
      current_type = (yyvsp[0].number);
    }
#line 3069 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 74: /* local_declarations: local_declarations basic_type $@6 local_name_list ';'  */
#line 704 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-4].decl).node && (yyvsp[-1].decl).node) {
        CREATE_STATEMENTS((yyval.decl).node, (yyvsp[-4].decl).node, (yyvsp[-1].decl).node);
      } else (yyval.decl).node = ((yyvsp[-4].decl).node ? (yyvsp[-4].decl).node : (yyvsp[-1].decl).node);
      (yyval.decl).num = (yyvsp[-4].decl).num + (yyvsp[-1].decl).num;
    }
#line 3080 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 75: /* new_local_def: optional_star new_local_name  */
#line 714 "src/compiler/internal/grammar.y"
    {
      if (current_type & LOCAL_MOD_REF) {
        yyerror("Illegal to declare local variable as reference");
        current_type &= ~LOCAL_MOD_REF;
      }
      int local_num = add_local_name((yyvsp[0].string), current_type | (yyvsp[-1].number) | LOCAL_MOD_UNUSED);
      if (!(yyvsp[-1].number) && (current_type & ~DECL_MODS) == TYPE_REAL) {
        parse_node_t *res, *real_node;
        CREATE_REAL(real_node, 0.0);
        CREATE_UNARY_OP_1(res, F_VOID_ASSIGN_LOCAL, 0, real_node, local_num);
        (yyval.node) = res;
      } else {
        (yyval.node) = 0;
      }

      scratch_free((yyvsp[0].string));
    }
#line 3102 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 76: /* new_local_def: optional_star new_local_name L_ASSIGN expr0  */
#line 732 "src/compiler/internal/grammar.y"
    {
      int type = (current_type | (yyvsp[-3].number)) & ~DECL_MODS;

      if (current_type & LOCAL_MOD_REF) {
        yyerror("Illegal to declare local variable as reference");
        current_type &= ~LOCAL_MOD_REF;
        type &= ~LOCAL_MOD_REF;
      }

      if ((yyvsp[-1].number) != F_ASSIGN)
        yyerror("Only '=' is allowed in initializers.");
      if (!compatible_types((yyvsp[0].node)->type, type)) {
        char buff[256];
        char *end = EndOf(buff);
        char *p;

        p = strput(buff, end, "Type mismatch ");
        p = get_two_types(p, end, type, (yyvsp[0].node)->type);
        p = strput(p, end, " when initializing ");
        p = strput(p, end, (yyvsp[-2].string));

        yyerror("%s", buff);
      }

      (yyvsp[0].node) = do_promotions((yyvsp[0].node), type);

      CREATE_UNARY_OP_1((yyval.node), F_VOID_ASSIGN_LOCAL, 0, (yyvsp[0].node),
          add_local_name((yyvsp[-2].string), current_type | (yyvsp[-3].number) | LOCAL_MOD_UNUSED));
      scratch_free((yyvsp[-2].string));
    }
#line 3137 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 77: /* single_new_local_def: arg_type optional_star new_local_name  */
#line 766 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-2].number) == TYPE_VOID)
        yyerror("Illegal to declare local variable of type void.");

      (yyval.number) = add_local_name((yyvsp[0].string), (yyvsp[-2].number) | (yyvsp[-1].number));
      scratch_free((yyvsp[0].string));
    }
#line 3149 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 78: /* single_new_local_def_with_init: single_new_local_def L_ASSIGN expr0  */
#line 777 "src/compiler/internal/grammar.y"
    {
      int type = type_of_locals_ptr[(yyvsp[-2].number)];

      if (type & LOCAL_MOD_REF) {
        yyerror("Illegal to declare local variable as reference");
        type_of_locals_ptr[(yyvsp[-2].number)] &= ~LOCAL_MOD_REF;
      }
      type &= ~LOCAL_MODS;

      if ((yyvsp[-1].number) != F_ASSIGN)
        yyerror("Only '=' is allowed in initializers.");
      if (!compatible_types((yyvsp[0].node)->type, type)) {
        char buff[256];
        char *end = EndOf(buff);
        char *p;

        p = strput(buff, end, "Type mismatch ");
        p = get_two_types(p, end, type, (yyvsp[0].node)->type);
        p = strput(p, end, " when initializing.");
        yyerror("%s", buff);
      }

      (yyvsp[0].node) = do_promotions((yyvsp[0].node), type);

      /* this is an expression */
      CREATE_BINARY_OP((yyval.node), F_ASSIGN, 0, (yyvsp[0].node), 0);
      CREATE_OPCODE_1((yyval.node)->r.expr, F_LOCAL_LVALUE, 0, (yyvsp[-2].number));
    }
#line 3182 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 79: /* local_name_list: new_local_def  */
#line 809 "src/compiler/internal/grammar.y"
    {
      (yyval.decl).node = (yyvsp[0].node);
      (yyval.decl).num = 1;
    }
#line 3191 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 80: /* local_name_list: new_local_def ',' local_name_list  */
#line 814 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-2].node) && (yyvsp[0].decl).node) {
        CREATE_STATEMENTS((yyval.decl).node, (yyvsp[-2].node), (yyvsp[0].decl).node);
      } else (yyval.decl).node = ((yyvsp[-2].node) ? (yyvsp[-2].node) : (yyvsp[0].decl).node);
      (yyval.decl).num = 1 + (yyvsp[0].decl).num;
    }
#line 3202 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 81: /* $@7: %empty  */
#line 824 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[0].number) == TYPE_VOID)
        yyerror("Illegal to declare local variable of type void.");
      current_type = (yyvsp[0].number);
    }
#line 3212 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 82: /* local_declaration_statement: basic_type $@7 local_name_list ';'  */
#line 830 "src/compiler/internal/grammar.y"
    {
      (yyval.decl).node = (yyvsp[-1].decl).node;
      (yyval.decl).num = (yyvsp[-1].decl).num;
    }
#line 3221 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 83: /* block_statements: %empty  */
#line 838 "src/compiler/internal/grammar.y"
            {
      (yyval.decl).node = 0;
      (yyval.decl).num = 0;
    }
#line 3230 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 84: /* block_statements: statement block_statements  */
#line 843 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-1].node) && (yyvsp[0].decl).node) {
        CREATE_STATEMENTS((yyval.decl).node, (yyvsp[-1].node), (yyvsp[0].decl).node);
      } else (yyval.decl).node = ((yyvsp[-1].node) ? (yyvsp[-1].node) : (yyvsp[0].decl).node);
      (yyval.decl).num = (yyvsp[0].decl).num;
    }
#line 3241 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 85: /* block_statements: local_declaration_statement block_statements  */
#line 850 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-1].decl).node && (yyvsp[0].decl).node) {
        CREATE_STATEMENTS((yyval.decl).node, (yyvsp[-1].decl).node, (yyvsp[0].decl).node);
      } else (yyval.decl).node = ((yyvsp[-1].decl).node ? (yyvsp[-1].decl).node : (yyvsp[0].decl).node);
      (yyval.decl).num = (yyvsp[-1].decl).num + (yyvsp[0].decl).num;
    }
#line 3252 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 86: /* block_statements: error ';' block_statements  */
#line 857 "src/compiler/internal/grammar.y"
    {
      (yyval.decl).node = (yyvsp[0].decl).node;
      (yyval.decl).num = (yyvsp[0].decl).num;
    }
#line 3261 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 87: /* statement: comma_expr ';'  */
#line 865 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = pop_value((yyvsp[-1].node));
#ifdef DEBUG
      {
        parse_node_t *replacement;
        CREATE_STATEMENTS(replacement, (yyval.node), 0);
        CREATE_OPCODE(replacement->r.expr, F_BREAK_POINT, 0);
        (yyval.node) = replacement;
      }
#endif
    }
#line 3277 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 93: /* statement: decl_block  */
#line 882 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = (yyvsp[0].decl).node;
      pop_n_locals((yyvsp[0].decl).num);
    }
#line 3286 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 94: /* statement: ';'  */
#line 887 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = 0;
    }
#line 3294 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 95: /* statement: L_BREAK ';'  */
#line 891 "src/compiler/internal/grammar.y"
    {
      if (context & SPECIAL_CONTEXT) {
        yyerror("Cannot break out of catch { } or time_expression { }");
        (yyval.node) = 0;
      } else
        if (context & SWITCH_CONTEXT) {
          CREATE_CONTROL_JUMP((yyval.node), CJ_BREAK_SWITCH);
        } else
          if (context & LOOP_CONTEXT) {
            CREATE_CONTROL_JUMP((yyval.node), CJ_BREAK);
            if (context & LOOP_FOREACH) {
              parse_node_t *replace;
              CREATE_STATEMENTS(replace, 0, (yyval.node));
              CREATE_OPCODE(replace->l.expr, F_EXIT_FOREACH, 0);
              (yyval.node) = replace;
            }
          } else {
            yyerror("break statement outside loop");
            (yyval.node) = 0;
          }
    }
#line 3320 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 96: /* statement: L_CONTINUE ';'  */
#line 913 "src/compiler/internal/grammar.y"
    {
      if (context & SPECIAL_CONTEXT)
        yyerror("Cannot continue out of catch { } or time_expression { }");
      else
        if (!(context & LOOP_CONTEXT))
          yyerror("continue statement outside loop");
      CREATE_CONTROL_JUMP((yyval.node), CJ_CONTINUE);
    }
#line 3333 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 97: /* $@8: %empty  */
#line 925 "src/compiler/internal/grammar.y"
    {
      (yyvsp[-3].number) = context;
      context = LOOP_CONTEXT | (context & NO_SUSPEND_CONTEXT);
    }
#line 3342 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 98: /* while: L_WHILE '(' comma_expr ')' $@8 statement  */
#line 930 "src/compiler/internal/grammar.y"
    {
      CREATE_LOOP((yyval.node), 1, (yyvsp[0].node), 0, optimize_loop_test((yyvsp[-3].node)));
      context = (yyvsp[-5].number);
    }
#line 3351 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 99: /* $@9: %empty  */
#line 938 "src/compiler/internal/grammar.y"
    {
      (yyvsp[0].number) = context;
      context = LOOP_CONTEXT | (context & NO_SUSPEND_CONTEXT);
    }
#line 3360 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 100: /* do: L_DO $@9 statement L_WHILE '(' comma_expr ')' ';'  */
#line 943 "src/compiler/internal/grammar.y"
    {
      CREATE_LOOP((yyval.node), 0, (yyvsp[-5].node), 0, optimize_loop_test((yyvsp[-2].node)));
      context = (yyvsp[-7].number);
    }
#line 3369 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 101: /* $@10: %empty  */
#line 951 "src/compiler/internal/grammar.y"
    {
      (yyvsp[-5].decl).node = pop_value((yyvsp[-5].decl).node);
      (yyvsp[-7].number) = context;
      context = LOOP_CONTEXT | (context & NO_SUSPEND_CONTEXT);
    }
#line 3379 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 102: /* for: L_FOR '(' first_for_expr ';' for_expr ';' for_expr ')' $@10 statement  */
#line 957 "src/compiler/internal/grammar.y"
    {
      (yyval.decl).num = (yyvsp[-7].decl).num; /* number of declarations (0/1) */

      (yyvsp[-3].node) = pop_value((yyvsp[-3].node));
      if ((yyvsp[-3].node) && IS_NODE((yyvsp[-3].node), NODE_UNARY_OP, F_INC)
          && IS_NODE((yyvsp[-3].node)->r.expr, NODE_OPCODE_1, F_LOCAL_LVALUE)) {
        LPC_INT lvar = (yyvsp[-3].node)->r.expr->l.number;
        CREATE_OPCODE_1((yyvsp[-3].node), F_LOOP_INCR, 0, lvar);
      }

      CREATE_STATEMENTS((yyval.decl).node, (yyvsp[-7].decl).node, 0);
      CREATE_LOOP((yyval.decl).node->r.expr, 1, (yyvsp[0].node), (yyvsp[-3].node), optimize_loop_test((yyvsp[-5].node)));

      context = (yyvsp[-9].number);
    }
#line 3399 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 103: /* foreach_var: L_DEFINED_NAME  */
#line 976 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[0].ihe)->dn.local_num != -1) {
        CREATE_OPCODE_1((yyval.decl).node, F_LOCAL_LVALUE, 0, (yyvsp[0].ihe)->dn.local_num);
        type_of_locals_ptr[(yyvsp[0].ihe)->dn.local_num] &= ~LOCAL_MOD_UNUSED;
      } else
        if ((yyvsp[0].ihe)->dn.global_num != -1) {
          CREATE_OPCODE_1((yyval.decl).node, F_GLOBAL_LVALUE, 0, (yyvsp[0].ihe)->dn.global_num);
        } else {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "'");
          p = strput(p, end, (yyvsp[0].ihe)->name);
          p = strput(p, end, "' is not a local or a global variable.");
          yyerror("%s", buf);
          CREATE_OPCODE_1((yyval.decl).node, F_GLOBAL_LVALUE, 0, 0);
        }
      (yyval.decl).num = 0;
    }
#line 3424 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 104: /* foreach_var: single_new_local_def  */
#line 997 "src/compiler/internal/grammar.y"
    {
      if (type_of_locals_ptr[(yyvsp[0].number)] & LOCAL_MOD_REF) {
        CREATE_OPCODE_1((yyval.decl).node, F_REF_LVALUE, 0, (yyvsp[0].number));
      } else {
        CREATE_OPCODE_1((yyval.decl).node, F_LOCAL_LVALUE, 0, (yyvsp[0].number));
        type_of_locals_ptr[(yyvsp[0].number)] &= ~LOCAL_MOD_UNUSED;
      }
      (yyval.decl).num = 1;
    }
#line 3438 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 105: /* foreach_var: L_IDENTIFIER  */
#line 1007 "src/compiler/internal/grammar.y"
    {
      char buf[256];
      char *end = EndOf(buf);
      char *p;

      p = strput(buf, end, "'");
      p = strput(p, end, (yyvsp[0].string));
      p = strput(p, end, "' is not a local or a global variable.");
      yyerror("%s", buf);
      CREATE_OPCODE_1((yyval.decl).node, F_GLOBAL_LVALUE, 0, 0);
      scratch_free((yyvsp[0].string));
      (yyval.decl).num = 0;
    }
#line 3456 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 106: /* foreach_vars: foreach_var  */
#line 1024 "src/compiler/internal/grammar.y"
    {
      CREATE_FOREACH((yyval.decl).node, (yyvsp[0].decl).node, 0);
      (yyval.decl).num = (yyvsp[0].decl).num;
    }
#line 3465 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 107: /* foreach_vars: foreach_var ',' foreach_var  */
#line 1029 "src/compiler/internal/grammar.y"
    {
      CREATE_FOREACH((yyval.decl).node, (yyvsp[-2].decl).node, (yyvsp[0].decl).node);
      (yyval.decl).num = (yyvsp[-2].decl).num + (yyvsp[0].decl).num;
      if ((yyvsp[-2].decl).node->v.number == F_REF_LVALUE)
        yyerror("Mapping key may not be a reference in foreach()");
    }
#line 3476 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 108: /* $@11: %empty  */
#line 1039 "src/compiler/internal/grammar.y"
    {
      (yyvsp[-3].decl).node->v.expr = (yyvsp[-1].node);
      (yyvsp[-5].number) = context;
      context = LOOP_CONTEXT | LOOP_FOREACH | (context & NO_SUSPEND_CONTEXT);
    }
#line 3486 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 109: /* foreach: L_FOREACH '(' foreach_vars L_IN expr0 ')' $@11 statement  */
#line 1045 "src/compiler/internal/grammar.y"
    {
      (yyval.decl).num = (yyvsp[-5].decl).num;

      CREATE_STATEMENTS((yyval.decl).node, (yyvsp[-5].decl).node, 0);
      CREATE_LOOP((yyval.decl).node->r.expr, 2, (yyvsp[0].node), 0, 0);
      CREATE_OPCODE((yyval.decl).node->r.expr->r.expr, F_NEXT_FOREACH, 0);

      context = (yyvsp[-7].number);
    }
#line 3500 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 110: /* for_expr: %empty  */
#line 1058 "src/compiler/internal/grammar.y"
            {
      (yyval.node) = 0;
    }
#line 3508 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 112: /* first_for_expr: for_expr  */
#line 1066 "src/compiler/internal/grammar.y"
    {
      (yyval.decl).node = (yyvsp[0].node);
      (yyval.decl).num = 0;
    }
#line 3517 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 113: /* first_for_expr: single_new_local_def_with_init  */
#line 1071 "src/compiler/internal/grammar.y"
    {
      (yyval.decl).node = (yyvsp[0].node);
      (yyval.decl).num = 1;
    }
#line 3526 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 114: /* $@12: %empty  */
#line 1079 "src/compiler/internal/grammar.y"
    {
      (yyvsp[-3].number) = context;
      context = (context & (LOOP_CONTEXT | NO_SUSPEND_CONTEXT)) |
          SWITCH_CONTEXT;
      (yyvsp[-2].number) = mem_block[A_CASES].current_size;
    }
#line 3537 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 115: /* switch: L_SWITCH '(' comma_expr ')' $@12 '{' local_declarations case switch_block '}'  */
#line 1086 "src/compiler/internal/grammar.y"
      {
        parse_node_t *node1, *node2;

        if ((yyvsp[-1].node)) {
          CREATE_STATEMENTS(node1, (yyvsp[-2].node), (yyvsp[-1].node));
        } else node1 = (yyvsp[-2].node);

        if (context & SWITCH_STRINGS) {
          NODE_NO_LINE(node2, NODE_SWITCH_STRINGS);
        } else if (context & SWITCH_RANGES) {
          NODE_NO_LINE(node2, NODE_SWITCH_RANGES);
        } else if ((context & SWITCH_NUMBERS) ||
            (context & SWITCH_NOT_EMPTY)) {
          NODE_NO_LINE(node2, NODE_SWITCH_NUMBERS);
        } else {
          // to prevent crashing during the remaining parsing bits
          NODE_NO_LINE(node2, NODE_SWITCH_NUMBERS);

          yyerror("need case statements in switch/case, not just default:"); //just a default case present
        }

        node2->l.expr = (yyvsp[-7].node);
        node2->r.expr = node1;
        prepare_cases(node2, (yyvsp[-8].number));
        context = (yyvsp[-9].number);
        (yyval.node) = node2;
        pop_n_locals((yyvsp[-3].decl).num);
      }
#line 3570 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 116: /* switch_block: case switch_block  */
#line 1118 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[0].node)){
        CREATE_STATEMENTS((yyval.node), (yyvsp[-1].node), (yyvsp[0].node));
      } else (yyval.node) = (yyvsp[-1].node);
    }
#line 3580 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 117: /* switch_block: statement switch_block  */
#line 1124 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[0].node)){
        CREATE_STATEMENTS((yyval.node), (yyvsp[-1].node), (yyvsp[0].node));
      } else (yyval.node) = (yyvsp[-1].node);
    }
#line 3590 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 118: /* switch_block: %empty  */
#line 1130 "src/compiler/internal/grammar.y"
            {
      (yyval.node) = 0;
    }
#line 3598 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 119: /* case: L_CASE case_label ':'  */
#line 1137 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = (yyvsp[-1].node);
      (yyval.node)->v.expr = 0;

      add_to_mem_block(A_CASES, (char *)&((yyvsp[-1].node)), sizeof((yyvsp[-1].node)));
    }
#line 3609 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 120: /* case: L_CASE case_label L_RANGE case_label ':'  */
#line 1144 "src/compiler/internal/grammar.y"
    {
      const bool numeric_bounds = (yyvsp[-3].node)->kind == NODE_CASE_NUMBER && (yyvsp[-1].node)->kind == NODE_CASE_NUMBER;
      if (!numeric_bounds) {
        yyerror("String case labels not allowed as range bounds");
      } else if ((yyvsp[-3].node)->r.number > (yyvsp[-1].node)->r.number) {
        yyerror("Case range lower bound is greater than its upper bound");
      }

      context |= SWITCH_RANGES;

      (yyval.node) = (yyvsp[-3].node);
      (yyval.node)->v.expr = (yyvsp[-1].node);

      add_to_mem_block(A_CASES, (char *)&((yyvsp[-3].node)), sizeof((yyvsp[-3].node)));
    }
#line 3629 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 121: /* case: L_CASE case_label L_RANGE ':'  */
#line 1160 "src/compiler/internal/grammar.y"
    {
      if ( (yyvsp[-2].node)->kind != NODE_CASE_NUMBER )
        yyerror("String case labels not allowed as range bounds");

      context |= SWITCH_RANGES;

      (yyval.node) = (yyvsp[-2].node);
      (yyval.node)->v.expr = new_node();
      (yyval.node)->v.expr->kind = NODE_CASE_NUMBER;
      (yyval.node)->v.expr->r.number = LPC_INT_MAX; //maxint

      add_to_mem_block(A_CASES, (char *)&((yyvsp[-2].node)), sizeof((yyvsp[-2].node)));
    }
#line 3647 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 122: /* case: L_CASE L_RANGE case_label ':'  */
#line 1174 "src/compiler/internal/grammar.y"
    {
      if ( (yyvsp[-1].node)->kind != NODE_CASE_NUMBER )
        yyerror("String case labels not allowed as range bounds");

      context |= SWITCH_RANGES;
      (yyval.node) = new_node();
      (yyval.node)->kind = NODE_CASE_NUMBER;
      (yyval.node)->r.number = LPC_INT_MIN; //maxint +1 wraps to min_int, on all computers i know, just not in the C standard iirc
      (yyval.node)->v.expr = (yyvsp[-1].node);

      add_to_mem_block(A_CASES, (char *)&((yyval.node)), sizeof((yyval.node)));
    }
#line 3664 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 123: /* case: L_DEFAULT ':'  */
#line 1187 "src/compiler/internal/grammar.y"
    {
      if (context & SWITCH_DEFAULT) {
        yyerror("Duplicate default");
        (yyval.node) = 0;
      } else {
        (yyval.node) = new_node();
        (yyval.node)->kind = NODE_DEFAULT;
        (yyval.node)->v.expr = 0;
        add_to_mem_block(A_CASES, (char *)&((yyval.node)), sizeof((yyval.node)));
        context |= SWITCH_DEFAULT;
      }
    }
#line 3681 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 124: /* case_label: constant  */
#line 1203 "src/compiler/internal/grammar.y"
    {
      if ((context & SWITCH_STRINGS) && (yyvsp[0].number))
        yyerror("Mixed case label list not allowed");

      if ((yyvsp[0].number))
        context |= SWITCH_NUMBERS;
      else
        context |= SWITCH_NOT_EMPTY;

      (yyval.node) = new_node();
      (yyval.node)->kind = NODE_CASE_NUMBER;
      (yyval.node)->r.number = (LPC_INT)(yyvsp[0].number);
    }
#line 3699 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 125: /* case_label: string_con1  */
#line 1217 "src/compiler/internal/grammar.y"
    {
      POINTER_INT str;
      str = store_prog_string((yyvsp[0].string));
      scratch_free((yyvsp[0].string));
      if (context & SWITCH_NUMBERS)
        yyerror("Mixed case label list not allowed");
      context |= SWITCH_STRINGS;
      (yyval.node) = new_node();
      (yyval.node)->kind = NODE_CASE_STRING;
      (yyval.node)->r.number = (LPC_INT)str;
    }
#line 3715 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 126: /* constant: constant '|' constant  */
#line 1232 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) | (yyvsp[0].number);
    }
#line 3723 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 127: /* constant: constant '^' constant  */
#line 1236 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) ^ (yyvsp[0].number);
    }
#line 3731 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 128: /* constant: constant '&' constant  */
#line 1240 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) & (yyvsp[0].number);
    }
#line 3739 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 129: /* constant: constant L_EQ constant  */
#line 1244 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) == (yyvsp[0].number);
    }
#line 3747 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 130: /* constant: constant L_NE constant  */
#line 1248 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) != (yyvsp[0].number);
    }
#line 3755 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 131: /* constant: constant L_ORDER constant  */
#line 1252 "src/compiler/internal/grammar.y"
    {
      switch((yyvsp[-1].number)){
        case F_GE: (yyval.number) = (yyvsp[-2].number) >= (yyvsp[0].number); break;
        case F_LE: (yyval.number) = (yyvsp[-2].number) <= (yyvsp[0].number); break;
        case F_GT: (yyval.number) = (yyvsp[-2].number) >  (yyvsp[0].number); break;
      }
    }
#line 3767 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 132: /* constant: constant '<' constant  */
#line 1260 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) < (yyvsp[0].number);
    }
#line 3775 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 133: /* constant: constant L_LSH constant  */
#line 1264 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = static_cast<LPC_INT>(static_cast<uint64_t>((yyvsp[-2].number)) << ((yyvsp[0].number) & 63));
    }
#line 3783 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 134: /* constant: constant L_RSH constant  */
#line 1268 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) >> ((yyvsp[0].number) & 63);
    }
#line 3791 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 135: /* constant: constant '+' constant  */
#line 1272 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) + (yyvsp[0].number);
    }
#line 3799 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 136: /* constant: constant '-' constant  */
#line 1276 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) - (yyvsp[0].number);
    }
#line 3807 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 137: /* constant: constant '*' constant  */
#line 1280 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-2].number) * (yyvsp[0].number);
    }
#line 3815 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 138: /* constant: constant '%' constant  */
#line 1284 "src/compiler/internal/grammar.y"
    {
      if (!(yyvsp[0].number)) { yyerror("Modulo by zero"); (yyval.number) = 0; }
      else if ((yyvsp[0].number) == -1) { (yyval.number) = 0; }  // #1247 A-S2: INT_MIN % -1 == 0, direct compute traps
      else (yyval.number) = (yyvsp[-2].number) % (yyvsp[0].number);
    }
#line 3825 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 139: /* constant: constant '/' constant  */
#line 1290 "src/compiler/internal/grammar.y"
    {
      if (!(yyvsp[0].number)) { yyerror("Division by zero"); (yyval.number) = 0; }
      // #1247 A-S2 (upstream grammar_rules_exprs.cc): INT_MIN / -1 traps
      // (SIGFPE) when computed directly; two's-complement negate gives the
      // well-defined wrapped result.
      else if ((yyvsp[0].number) == -1) (yyval.number) = (LPC_INT)(0ULL - (uint64_t)(yyvsp[-2].number));
      else (yyval.number) = (yyvsp[-2].number) / (yyvsp[0].number);
    }
#line 3838 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 140: /* constant: '(' constant ')'  */
#line 1299 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[-1].number);
    }
#line 3846 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 141: /* constant: L_NUMBER  */
#line 1303 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = (yyvsp[0].number);
    }
#line 3854 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 142: /* constant: '-' L_NUMBER  */
#line 1307 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = -(yyvsp[0].number);
    }
#line 3862 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 143: /* constant: L_NOT L_NUMBER  */
#line 1311 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = !(yyvsp[0].number);
    }
#line 3870 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 144: /* constant: '~' L_NUMBER  */
#line 1315 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = ~(yyvsp[0].number);
    }
#line 3878 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 145: /* comma_expr: expr0  */
#line 1322 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = (yyvsp[0].node);
    }
#line 3886 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 146: /* comma_expr: comma_expr ',' expr0  */
#line 1326 "src/compiler/internal/grammar.y"
    {
      CREATE_TWO_VALUES((yyval.node), (yyvsp[0].node)->type, pop_value((yyvsp[-2].node)), (yyvsp[0].node));
    }
#line 3894 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 149: /* expr0: ref lvalue  */
#line 1338 "src/compiler/internal/grammar.y"
    {
      int op;

      if (!(context & ARG_LIST))
        yyerror("ref illegal outside function argument list");
      else
        num_refs++;

      switch ((yyvsp[0].node)->kind) {
        case NODE_PARAMETER_LVALUE:
          op = F_LOCAL_LVALUE;
          break;
        case NODE_TERNARY_OP:
        case NODE_OPCODE_1:
        case NODE_UNARY_OP_1:
        case NODE_BINARY_OP:
          op = (yyvsp[0].node)->v.number;
          if (op > F_RINDEX_LVALUE)
            yyerror("Illegal to make reference to range");
          break;
        default:
          op=0; //0 is harmless, i hope
          yyerror("unknown lvalue kind");
      }
      CREATE_UNARY_OP_1((yyval.node), F_MAKE_REF, TYPE_ANY, (yyvsp[0].node), op);
    }
#line 3925 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 150: /* expr0: lvalue L_ASSIGN expr0  */
#line 1365 "src/compiler/internal/grammar.y"
    {
      parse_node_t *l = (yyvsp[-2].node), *r = (yyvsp[0].node);
      int opcode = (yyvsp[-1].number);

      if (opcode == F_LOR_EQ || opcode == F_LAND_EQ || opcode == F_NULLISH_EQ) {
        if (exact_types && !compatible_types(r->type, l->type)) {
          char buf[256];
          char *end = EndOf(buf);
          char *p;
          p = strput(buf, end, "Bad assignment ");
          p = get_two_types(p, end, l->type, r->type);
          p = strput(p, end, ".");
          yyerror("%s", buf);
        }
        CREATE_LOGICAL_ASSIGN((yyval.node), opcode, l, r);
      } else {
        /* set this up here so we can change it below */
        /* assignments are backwards; rhs is evaluated before
           lhs, so put the RIGHT hand side on the LEFT hand
           side of the tree node. */
        CREATE_BINARY_OP((yyval.node), opcode, r->type, r, l);

        // call_other()/evaluate() are statically TYPE_ANY even when the
        // callee's declared result is numeric. Preserve the declared type of
        // a compound-assignment lvalue without wrapping arbitrary mixed
        // variables, whose runtime type errors remain meaningful.
        const bool dynamic_call_rhs =
            r->kind == NODE_EFUN &&
            (r->v.number == predefs[arrow_efun].token ||
             r->v.number == predefs[evaluate_efun].token);
        const bool index_rhs =
            r->kind == NODE_BINARY_OP &&
            (r->v.number == F_INDEX || r->v.number == F_RINDEX);
        const bool unknown_dynamic_rhs =
            (dynamic_call_rhs || index_rhs) &&
            (r->type == TYPE_ANY || r->type == TYPE_UNKNOWN);
        if (opcode == F_ADD_EQ || opcode == F_SUB_EQ || opcode == F_MULT_EQ ||
            opcode == F_DIV_EQ) {
          if (l->type == TYPE_REAL &&
              (r->type == TYPE_NUMBER || unknown_dynamic_rhs)) {
            r = promote_to_float(r);
            (yyval.node)->l.expr = r;
            (yyval.node)->type = TYPE_REAL;
          } else if (l->type == TYPE_NUMBER &&
                     (r->type == TYPE_REAL || unknown_dynamic_rhs)) {
            warn_float_truncated_to_int(r);
            r = promote_to_int(r);
            (yyval.node)->l.expr = r;
            (yyval.node)->type = TYPE_NUMBER;
          }
        }

        /* allow TYPE_STRING += TYPE_NUMBER | TYPE_OBJECT */
        if (exact_types && !compatible_types(r->type, l->type) &&
            !(opcode == F_ADD_EQ && l->type == TYPE_STRING &&
              ((COMP_TYPE(r->type, TYPE_NUMBER)) || r->type == TYPE_OBJECT))) {
          char buf[256];
          char *end = EndOf(buf);
          char *p;
          p = strput(buf, end, "Bad assignment ");
          p = get_two_types(p, end, l->type, r->type);
          p = strput(p, end, ".");
          yyerror("%s", buf);
        }

        if (opcode == F_ASSIGN)
          (yyval.node)->l.expr = do_promotions(r, l->type);
      }
    }
#line 3999 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 151: /* expr0: error L_ASSIGN expr0  */
#line 1435 "src/compiler/internal/grammar.y"
    {
      yyerror("Illegal LHS");
      CREATE_ERROR((yyval.node));
    }
#line 4008 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 152: /* expr0: expr0 '?' expr0 ':' expr0  */
#line 1440 "src/compiler/internal/grammar.y"
    {
      parse_node_t *p1 = (yyvsp[-2].node), *p2 = (yyvsp[0].node);

      if (exact_types && !compatible_types2(p1->type, p2->type)) {
        char buf[256];
        char *end = EndOf(buf);
        char *p;

        p = strput(buf, end, "Types in ?: do not match ");
        p = get_two_types(p, end, p1->type, p2->type);
        p = strput(p, end, ".");
        yywarn("%s", buf);
      }

      /* optimize if last expression did F_NOT */
      if (IS_NODE((yyvsp[-4].node), NODE_UNARY_OP, F_NOT)) {
        /* !a ? b : c  --> a ? c : b */
        CREATE_IF((yyval.node), (yyvsp[-4].node)->r.expr, p2, p1);
      } else {
        CREATE_IF((yyval.node), (yyvsp[-4].node), p1, p2);
      }
      (yyval.node)->type = ((p1->type == p2->type) ? p1->type : TYPE_ANY);
    }
#line 4036 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 153: /* expr0: expr0 L_QUESTION_QUESTION expr0  */
#line 1464 "src/compiler/internal/grammar.y"
    {
      /* Nullish coalescing: left ?? right
       * Return left if defined, otherwise return right */
      CREATE_NULLISH((yyval.node), (yyvsp[-2].node), (yyvsp[0].node));
    }
#line 4046 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 154: /* expr0: expr0 L_LOR expr0  */
#line 1470 "src/compiler/internal/grammar.y"
    {
      CREATE_LAND_LOR((yyval.node), F_LOR, (yyvsp[-2].node), (yyvsp[0].node));
      if (IS_NODE((yyvsp[-2].node), NODE_LAND_LOR, F_LOR))
        (yyvsp[-2].node)->kind = NODE_BRANCH_LINK;
    }
#line 4056 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 155: /* expr0: expr0 L_LAND expr0  */
#line 1476 "src/compiler/internal/grammar.y"
    {
      CREATE_LAND_LOR((yyval.node), F_LAND, (yyvsp[-2].node), (yyvsp[0].node));
      if (IS_NODE((yyvsp[-2].node), NODE_LAND_LOR, F_LAND))
        (yyvsp[-2].node)->kind = NODE_BRANCH_LINK;
    }
#line 4066 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 156: /* expr0: expr0 '|' expr0  */
#line 1482 "src/compiler/internal/grammar.y"
    {
      int t1 = (yyvsp[-2].node)->type, t3 = (yyvsp[0].node)->type;

      if (is_boolean((yyvsp[-2].node)) && is_boolean((yyvsp[0].node)))
        yywarn("bitwise operation on boolean values.");
      if ((t1 & TYPE_MOD_ARRAY) || (t3 & TYPE_MOD_ARRAY)) {
        if (t1 != t3) {
          if ((t1 != TYPE_ANY) && (t3 != TYPE_ANY) &&
              !(t1 & t3 & TYPE_MOD_ARRAY)) {
            char buf[256];
            char *end = EndOf(buf);
            char *p;

            p = strput(buf, end, "Incompatible types for | ");
            p = get_two_types(p, end, t1, t3);
            p = strput(p, end, ".");
            yyerror("%s", buf);
          }
          t1 = TYPE_ANY | TYPE_MOD_ARRAY;
        }
        CREATE_BINARY_OP((yyval.node), F_OR, t1, (yyvsp[-2].node), (yyvsp[0].node));
      }
      else (yyval.node) = binary_int_op((yyvsp[-2].node), (yyvsp[0].node), F_OR, "|");
    }
#line 4095 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 157: /* expr0: expr0 '^' expr0  */
#line 1507 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = binary_int_op((yyvsp[-2].node), (yyvsp[0].node), F_XOR, "^");
    }
#line 4103 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 158: /* expr0: expr0 '&' expr0  */
#line 1511 "src/compiler/internal/grammar.y"
    {
      int t1 = (yyvsp[-2].node)->type, t3 = (yyvsp[0].node)->type;
      if (is_boolean((yyvsp[-2].node)) && is_boolean((yyvsp[0].node)))
        yywarn("bitwise operation on boolean values.");
      if ((t1 & TYPE_MOD_ARRAY) || (t3 & TYPE_MOD_ARRAY)) {
        if (t1 != t3) {
          if ((t1 != TYPE_ANY) && (t3 != TYPE_ANY) &&
              !(t1 & t3 & TYPE_MOD_ARRAY)) {
            char buf[256];
            char *end = EndOf(buf);
            char *p;

            p = strput(buf, end, "Incompatible types for & ");
            p = get_two_types(p, end, t1, t3);
            p = strput(p, end, ".");
            yyerror("%s", buf);
          }
          t1 = TYPE_ANY | TYPE_MOD_ARRAY;
        }
        CREATE_BINARY_OP((yyval.node), F_AND, t1, (yyvsp[-2].node), (yyvsp[0].node));
      } else (yyval.node) = binary_int_op((yyvsp[-2].node), (yyvsp[0].node), F_AND, "&");
    }
#line 4130 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 159: /* expr0: expr0 L_EQ expr0  */
#line 1534 "src/compiler/internal/grammar.y"
    {
      if (exact_types && !compatible_types2((yyvsp[-2].node)->type, (yyvsp[0].node)->type)){
        char buf[256];
        char *end = EndOf(buf);
        char *p;

        p = strput(buf, end, "== always false because of incompatible types ");
        p = get_two_types(p, end, (yyvsp[-2].node)->type, (yyvsp[0].node)->type);
        p = strput(p, end, ".");
        yyerror("%s", buf);
      }
      /* x == 0 -> !x */
      if (IS_NODE((yyvsp[-2].node), NODE_NUMBER, 0)) {
        CREATE_UNARY_OP((yyval.node), F_NOT, TYPE_NUMBER, (yyvsp[0].node));
      } else
        if (IS_NODE((yyvsp[0].node), NODE_NUMBER, 0)) {
          CREATE_UNARY_OP((yyval.node), F_NOT, TYPE_NUMBER, (yyvsp[-2].node));
        } else {
          CREATE_BINARY_OP((yyval.node), F_EQ, TYPE_NUMBER, (yyvsp[-2].node), (yyvsp[0].node));
        }
    }
#line 4156 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 160: /* expr0: expr0 L_NE expr0  */
#line 1556 "src/compiler/internal/grammar.y"
    {
      if (exact_types && !compatible_types2((yyvsp[-2].node)->type, (yyvsp[0].node)->type)){
        char buf[256];
        char *end = EndOf(buf);
        char *p;

        p = strput(buf, end, "!= always true because of incompatible types ");
        p = get_two_types(p, end, (yyvsp[-2].node)->type, (yyvsp[0].node)->type);
        p = strput(p, end, ".");
        yyerror("%s", buf);
      }
      CREATE_BINARY_OP((yyval.node), F_NE, TYPE_NUMBER, (yyvsp[-2].node), (yyvsp[0].node));
    }
#line 4174 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 161: /* expr0: expr0 L_ORDER expr0  */
#line 1570 "src/compiler/internal/grammar.y"
    {
      if (exact_types) {
        int t1 = (yyvsp[-2].node)->type;
        int t3 = (yyvsp[0].node)->type;

        if (!COMP_TYPE(t1, TYPE_NUMBER)
            && !COMP_TYPE(t1, TYPE_STRING)) {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Bad left argument to '");
          p = strput(p, end, query_instr_name((yyvsp[-1].number)));
          p = strput(p, end, "' : \"");
          p = get_type_name(p, end, t1);
          p = strput(p, end, "\"");
          yyerror("%s", buf);
        } else if (!COMP_TYPE(t3, TYPE_NUMBER)
            && !COMP_TYPE(t3, TYPE_STRING)) {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Bad right argument to '");
          p = strput(p, end, query_instr_name((yyvsp[-1].number)));
          p = strput(p, end, "' : \"");
          p = get_type_name(p, end, t3);
          p = strput(p, end, "\"");
          yyerror("%s", buf);
        } else if (!compatible_types2(t1,t3)) {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Arguments to ");
          p = strput(p, end, query_instr_name((yyvsp[-1].number)));
          p = strput(p, end, " do not have compatible types : ");
          p = get_two_types(p, end, t1, t3);
          yyerror("%s", buf);
        }
      }
      CREATE_BINARY_OP((yyval.node), (yyvsp[-1].number), TYPE_NUMBER, (yyvsp[-2].node), (yyvsp[0].node));
    }
#line 4222 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 162: /* expr0: expr0 '<' expr0  */
#line 1614 "src/compiler/internal/grammar.y"
    {
      if (exact_types) {
        int t1 = (yyvsp[-2].node)->type, t3 = (yyvsp[0].node)->type;

        if (!COMP_TYPE(t1, TYPE_NUMBER)
            && !COMP_TYPE(t1, TYPE_STRING)) {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Bad left argument to '<' : \"");
          p = get_type_name(p, end, t1);
          p = strput(p, end, "\"");
          yyerror("%s", buf);
        } else if (!COMP_TYPE(t3, TYPE_NUMBER)
            && !COMP_TYPE(t3, TYPE_STRING)) {
          char buf[200];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Bad right argument to '<' : \"");
          p = get_type_name(p, end, t3);
          p = strput(p, end, "\"");
          yyerror("%s", buf);
        } else if (!compatible_types2(t1,t3)) {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Arguments to < do not have compatible types : ");
          p = get_two_types(p, end, t1, t3);
          yyerror("%s", buf);
        }
      }
      CREATE_BINARY_OP((yyval.node), F_LT, TYPE_NUMBER, (yyvsp[-2].node), (yyvsp[0].node));
    }
#line 4263 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 163: /* expr0: expr0 L_LSH expr0  */
#line 1651 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = binary_int_op((yyvsp[-2].node), (yyvsp[0].node), F_LSH, "<<");
    }
#line 4271 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 164: /* expr0: expr0 L_RSH expr0  */
#line 1655 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = binary_int_op((yyvsp[-2].node), (yyvsp[0].node), F_RSH, ">>");
    }
#line 4279 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 165: /* expr0: expr0 '+' expr0  */
#line 1659 "src/compiler/internal/grammar.y"
    {
      int result_type;

      if (exact_types) {
        int t1 = (yyvsp[-2].node)->type, t3 = (yyvsp[0].node)->type;

        if (t1 == t3){
#ifdef CAST_CALL_OTHERS
          if (t1 == TYPE_UNKNOWN){
            yyerror("Bad arguments to '+' (unknown vs unknown)");
            result_type = TYPE_ANY;
          } else
#endif
            result_type = t1;
        }
        else if (t1 == TYPE_ANY) {
          if (t3 == TYPE_FUNCTION) {
            yyerror("Bad right argument to '+' (function)");
            result_type = TYPE_ANY;
          } else result_type = t3;
        } else if (t3 == TYPE_ANY) {
          if (t1 == TYPE_FUNCTION) {
            yyerror("Bad left argument to '+' (function)");
            result_type = TYPE_ANY;
          } else result_type = t1;
        } else {
          switch(t1) {
            case TYPE_OBJECT:
              if(t3 == TYPE_STRING){
                result_type = TYPE_STRING;
              } else goto add_error;
              break;
            case TYPE_STRING:
              {
                if (t3 == TYPE_REAL || t3 == TYPE_NUMBER || t3 == TYPE_OBJECT){
                  result_type = TYPE_STRING;
                } else goto add_error;
                break;
              }
            case TYPE_NUMBER:
              {
                if (t3 == TYPE_REAL || t3 == TYPE_STRING)
                  result_type = t3;
                else goto add_error;
                break;
              }
            case TYPE_REAL:
              {
                if (t3 == TYPE_NUMBER) result_type = TYPE_REAL;
                else if (t3 == TYPE_STRING) result_type = TYPE_STRING;
                else goto add_error;
                break;
              }
            default:
              {
                if (t1 & t3 & TYPE_MOD_ARRAY) {
                  result_type = TYPE_ANY|TYPE_MOD_ARRAY;
                  break;
                }
            add_error:
                {
                  char buf[256];
                  char *end = EndOf(buf);
                  char *p;

                  p = strput(buf, end, "Invalid argument types to '+' ");
                  p = get_two_types(p, end, t1, t3);
                  yyerror("%s", buf);
                  result_type = TYPE_ANY;
                }
              }
          }
        }
      } else
        result_type = TYPE_ANY;

      /* TODO: perhaps we should do (string)+(number) and
       * (number)+(string) constant folding as well.
       *
       * codefor string x = "foo" + 1;
       *
       * 0000: push string 13, number 1
       * 0004: +
       * 0005: (void)assign_local LV0
       */
      switch ((yyvsp[-2].node)->kind) {
        case NODE_NUMBER:
          /* 0 + X */
          if ((yyvsp[-2].node)->v.number == 0 &&
              ((yyvsp[0].node)->type == TYPE_NUMBER || (yyvsp[0].node)->type == TYPE_REAL)) {
            (yyval.node) = (yyvsp[0].node);
            break;
          }
          if ((yyvsp[0].node)->kind == NODE_NUMBER) {
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.number += (yyvsp[0].node)->v.number;
            break;
          }
          if ((yyvsp[0].node)->kind == NODE_REAL) {
            (yyval.node) = (yyvsp[0].node);
            (yyvsp[0].node)->v.real += (yyvsp[-2].node)->v.number;
            break;
          }
          /* swapping the nodes may help later constant folding */
          if ((yyvsp[0].node)->type != TYPE_STRING && (yyvsp[0].node)->type != TYPE_ANY)
            CREATE_BINARY_OP((yyval.node), F_ADD, result_type, (yyvsp[0].node), (yyvsp[-2].node));
          else
            CREATE_BINARY_OP((yyval.node), F_ADD, result_type, (yyvsp[-2].node), (yyvsp[0].node));
          break;
        case NODE_REAL:
          if ((yyvsp[0].node)->kind == NODE_NUMBER) {
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.real += (yyvsp[0].node)->v.number;
            break;
          }
          if ((yyvsp[0].node)->kind == NODE_REAL) {
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.real += (yyvsp[0].node)->v.real;
            break;
          }
          /* swapping the nodes may help later constant folding */
          if ((yyvsp[0].node)->type != TYPE_STRING && (yyvsp[0].node)->type != TYPE_ANY)
            CREATE_BINARY_OP((yyval.node), F_ADD, result_type, (yyvsp[0].node), (yyvsp[-2].node));
          else
            CREATE_BINARY_OP((yyval.node), F_ADD, result_type, (yyvsp[-2].node), (yyvsp[0].node));
          break;
        case NODE_STRING:
          if ((yyvsp[0].node)->kind == NODE_STRING) {
            /* Combine strings */
            LPC_INT n1, n2;
            const char *s1, *s2;
            char *news;
            int l;

            n1 = (yyvsp[-2].node)->v.number;
            n2 = (yyvsp[0].node)->v.number;
            s1 = PROG_STRING(n1);
            s2 = PROG_STRING(n2);
            news = (char *)DMALLOC( (l = strlen(s1))+strlen(s2)+1, TAG_COMPILER, "combine string" );
            strcpy(news, s1);
            strcat(news + l, s2);
            /* free old strings (ordering may help shrink table) */
            if (n1 > n2) {
              free_prog_string(n1); free_prog_string(n2);
            } else {
              free_prog_string(n2); free_prog_string(n1);
            }
            (yyval.node) = (yyvsp[-2].node);
            (yyval.node)->v.number = store_prog_string(news);
            FREE(news);
            break;
          }
          /* Yes, this can actually happen for absurd code like:
           * (int)"foo" + 0
           * for which I guess we ought to generate (int)"foo"
           * in order to be consistent.  Then shoot the coder.
           */
          /* FALLTHROUGH */
        default:
          /* X + 0 */
          if (IS_NODE((yyvsp[0].node), NODE_NUMBER, 0) &&
              ((yyvsp[-2].node)->type == TYPE_NUMBER || (yyvsp[-2].node)->type == TYPE_REAL)) {
            (yyval.node) = (yyvsp[-2].node);
            break;
          }
          CREATE_BINARY_OP((yyval.node), F_ADD, result_type, (yyvsp[-2].node), (yyvsp[0].node));
          break;
      }
    }
#line 4453 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 166: /* expr0: expr0 '-' expr0  */
#line 1829 "src/compiler/internal/grammar.y"
    {
      int result_type;

      if (exact_types) {
        int t1 = (yyvsp[-2].node)->type, t3 = (yyvsp[0].node)->type;

        if (t1 == t3){
          switch(t1){
            case TYPE_ANY:
            case TYPE_NUMBER:
            case TYPE_REAL:
              result_type = t1;
              break;
            default:
              if (!(t1 & TYPE_MOD_ARRAY)){
                type_error("Bad argument number 1 to '-'", t1);
                result_type = TYPE_ANY;
              } else result_type = t1;
          }
        } else if (t1 == TYPE_ANY){
          switch(t3){
            case TYPE_REAL:
            case TYPE_NUMBER:
              result_type = t3;
              break;
            default:
              if (!(t3 & TYPE_MOD_ARRAY)){
                type_error("Bad argument number 2 to '-'", t3);
                result_type = TYPE_ANY;
              } else result_type = t3;
          }
        } else if (t3 == TYPE_ANY){
          switch(t1){
            case TYPE_REAL:
            case TYPE_NUMBER:
              result_type = t1;
              break;
            default:
              if (!(t1 & TYPE_MOD_ARRAY)){
                type_error("Bad argument number 1 to '-'", t1);
                result_type = TYPE_ANY;
              } else result_type = t1;
          }
        } else if ((t1 == TYPE_REAL && t3 == TYPE_NUMBER) ||
            (t3 == TYPE_REAL && t1 == TYPE_NUMBER)){
          result_type = TYPE_REAL;
        } else if (t1 & t3 & TYPE_MOD_ARRAY){
          result_type = TYPE_MOD_ARRAY|TYPE_ANY;
        } else {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Invalid types to '-' ");
          p = get_two_types(p, end, t1, t3);
          yyerror("%s", buf);
          result_type = TYPE_ANY;
        }
      } else result_type = TYPE_ANY;

      switch ((yyvsp[-2].node)->kind) {
        case NODE_NUMBER:
          if ((yyvsp[-2].node)->v.number == 0) {
            CREATE_UNARY_OP((yyval.node), F_NEGATE, (yyvsp[0].node)->type, (yyvsp[0].node));
          } else if ((yyvsp[0].node)->kind == NODE_NUMBER) {
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.number -= (yyvsp[0].node)->v.number;
          } else if ((yyvsp[0].node)->kind == NODE_REAL) {
            (yyval.node) = (yyvsp[0].node);
            (yyvsp[0].node)->v.real = (yyvsp[-2].node)->v.number - (yyvsp[0].node)->v.real;
          } else {
            CREATE_BINARY_OP((yyval.node), F_SUBTRACT, result_type, (yyvsp[-2].node), (yyvsp[0].node));
          }
          break;
        case NODE_REAL:
          if ((yyvsp[0].node)->kind == NODE_NUMBER) {
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.real -= (yyvsp[0].node)->v.number;
          } else if ((yyvsp[0].node)->kind == NODE_REAL) {
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.real -= (yyvsp[0].node)->v.real;
          } else {
            CREATE_BINARY_OP((yyval.node), F_SUBTRACT, result_type, (yyvsp[-2].node), (yyvsp[0].node));
          }
          break;
        default:
          /* optimize X-0 */
          if (IS_NODE((yyvsp[0].node), NODE_NUMBER, 0)) {
            (yyval.node) = (yyvsp[-2].node);
          }
          CREATE_BINARY_OP((yyval.node), F_SUBTRACT, result_type, (yyvsp[-2].node), (yyvsp[0].node));
      }
    }
#line 4551 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 167: /* expr0: expr0 '*' expr0  */
#line 1923 "src/compiler/internal/grammar.y"
    {
      int result_type;

      if (exact_types){
        int t1 = (yyvsp[-2].node)->type, t3 = (yyvsp[0].node)->type;

        if (t1 == t3){
          switch(t1){
            case TYPE_MAPPING:
            case TYPE_ANY:
            case TYPE_NUMBER:
            case TYPE_REAL:
              result_type = t1;
              break;
            default:
              type_error("Bad argument number 1 to '*'", t1);
              result_type = TYPE_ANY;
          }
        } else if (t1 == TYPE_ANY || t3 == TYPE_ANY){
          int t = (t1 == TYPE_ANY) ? t3 : t1;
          switch(t){
            case TYPE_NUMBER:
            case TYPE_REAL:
            case TYPE_MAPPING:
              result_type = t;
              break;
            default:
              type_error((t1 == TYPE_ANY) ?
                  "Bad argument number 2 to '*'" :
                  "Bad argument number 1 to '*'",
                  t);
              result_type = TYPE_ANY;
          }
        } else if ((t1 == TYPE_NUMBER && t3 == TYPE_REAL) ||
            (t1 == TYPE_REAL && t3 == TYPE_NUMBER)){
          result_type = TYPE_REAL;
        } else {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Invalid types to '*' ");
          p = get_two_types(p, end, t1, t3);
          yyerror("%s", buf);
          result_type = TYPE_ANY;
        }
      } else result_type = TYPE_ANY;

      switch ((yyvsp[-2].node)->kind) {
        case NODE_NUMBER:
          if ((yyvsp[0].node)->kind == NODE_NUMBER) {
            (yyval.node) = (yyvsp[-2].node);
            (yyval.node)->v.number *= (yyvsp[0].node)->v.number;
            break;
          }
          if ((yyvsp[0].node)->kind == NODE_REAL) {
            (yyval.node) = (yyvsp[0].node);
            (yyvsp[0].node)->v.real *= (yyvsp[-2].node)->v.number;
            break;
          }
          CREATE_BINARY_OP((yyval.node), F_MULTIPLY, result_type, (yyvsp[0].node), (yyvsp[-2].node));
          break;
        case NODE_REAL:
          if ((yyvsp[0].node)->kind == NODE_NUMBER) {
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.real *= (yyvsp[0].node)->v.number;
            break;
          }
          if ((yyvsp[0].node)->kind == NODE_REAL) {
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.real *= (yyvsp[0].node)->v.real;
            break;
          }
          CREATE_BINARY_OP((yyval.node), F_MULTIPLY, result_type, (yyvsp[0].node), (yyvsp[-2].node));
          break;
        default:
          CREATE_BINARY_OP((yyval.node), F_MULTIPLY, result_type, (yyvsp[-2].node), (yyvsp[0].node));
      }
    }
#line 4635 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 168: /* expr0: expr0 '%' expr0  */
#line 2003 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = binary_int_op((yyvsp[-2].node), (yyvsp[0].node), F_MOD, "%");
    }
#line 4643 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 169: /* expr0: expr0 '/' expr0  */
#line 2007 "src/compiler/internal/grammar.y"
    {
      int result_type;

      if (exact_types){
        int t1 = (yyvsp[-2].node)->type, t3 = (yyvsp[0].node)->type;

        if (t1 == t3){
          switch(t1){
            case TYPE_NUMBER:
            case TYPE_REAL:
            case TYPE_ANY:
              result_type = t1;
              break;
            default:
              type_error("Bad argument 1 to '/'", t1);
              result_type = TYPE_ANY;
          }
        } else if (t1 == TYPE_ANY || t3 == TYPE_ANY){
          int t = (t1 == TYPE_ANY) ? t3 : t1;
          if (t == TYPE_REAL || t == TYPE_NUMBER)
            result_type = t;
          else {
            type_error(t1 == TYPE_ANY ?
                "Bad argument 2 to '/'" :
                "Bad argument 1 to '/'", t);
            result_type = TYPE_ANY;
          }
        } else if ((t1 == TYPE_NUMBER && t3 == TYPE_REAL) ||
            (t1 == TYPE_REAL && t3 == TYPE_NUMBER)) {
          result_type = TYPE_REAL;
        } else {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Invalid types to '/' ");
          p = get_two_types(p, end, t1, t3);
          yyerror("%s", buf);
          result_type = TYPE_ANY;
        }
      } else result_type = TYPE_ANY;

      /* constant expressions */
      switch ((yyvsp[-2].node)->kind) {
        case NODE_NUMBER:
          if ((yyvsp[0].node)->kind == NODE_NUMBER) {
            if ((yyvsp[0].node)->v.number == 0) {
              yyerror("Divide by zero in constant");
              (yyval.node) = (yyvsp[-2].node);
              break;
            }
            (yyval.node) = (yyvsp[-2].node);
            // #1247 A-2 (upstream grammar_rules_exprs.cc): INT_MIN / -1
            // traps (SIGFPE) when computed directly; two's-complement negate
            // gives the well-defined wrapped result.
            if ((yyvsp[0].node)->v.number == -1) {
              (yyvsp[-2].node)->v.number = (LPC_INT)(0ULL - (uint64_t)(yyvsp[-2].node)->v.number);
              break;
            }
            (yyvsp[-2].node)->v.number /= (yyvsp[0].node)->v.number;
            break;
          }
          if ((yyvsp[0].node)->kind == NODE_REAL) {
            if ((yyvsp[0].node)->v.real == 0.0) {
              yyerror("Divide by zero in constant");
              (yyval.node) = (yyvsp[-2].node);
              break;
            }
            (yyval.node) = (yyvsp[0].node);
            (yyvsp[0].node)->v.real = ((yyvsp[-2].node)->v.number / (yyvsp[0].node)->v.real);
            break;
          }
          CREATE_BINARY_OP((yyval.node), F_DIVIDE, result_type, (yyvsp[-2].node), (yyvsp[0].node));
          break;
        case NODE_REAL:
          if ((yyvsp[0].node)->kind == NODE_NUMBER) {
            if ((yyvsp[0].node)->v.number == 0) {
              yyerror("Divide by zero in constant");
              (yyval.node) = (yyvsp[-2].node);
              break;
            }
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.real /= (yyvsp[0].node)->v.number;
            break;
          }
          if ((yyvsp[0].node)->kind == NODE_REAL) {
            if ((yyvsp[0].node)->v.real == 0.0) {
              yyerror("Divide by zero in constant");
              (yyval.node) = (yyvsp[-2].node);
              break;
            }
            (yyval.node) = (yyvsp[-2].node);
            (yyvsp[-2].node)->v.real /= (yyvsp[0].node)->v.real;
            break;
          }
          CREATE_BINARY_OP((yyval.node), F_DIVIDE, result_type, (yyvsp[-2].node), (yyvsp[0].node));
          break;
        default:
          CREATE_BINARY_OP((yyval.node), F_DIVIDE, result_type, (yyvsp[-2].node), (yyvsp[0].node));
      }
    }
#line 4749 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 170: /* expr0: cast expr0  */
#line 2109 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = (yyvsp[0].node);
      (yyval.node)->type = (yyvsp[-1].number);

      if (exact_types &&
          (yyvsp[0].node)->type != (yyvsp[-1].number) &&
          (yyvsp[0].node)->type != TYPE_ANY &&
          (yyvsp[0].node)->type != TYPE_UNKNOWN &&
          (yyvsp[-1].number) != TYPE_VOID) {
        char buf[256];
        char *end = EndOf(buf);
        char *p;

        p = strput(buf, end, "Cannot cast ");
        p = get_type_name(p, end, (yyvsp[0].node)->type);
        p = strput(p, end, "to ");
        p = get_type_name(p, end, (yyvsp[-1].number));
        yyerror("%s", buf);
      }
    }
#line 4774 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 171: /* expr0: L_INC lvalue  */
#line 2130 "src/compiler/internal/grammar.y"
    {
      CREATE_UNARY_OP((yyval.node), F_PRE_INC, 0, (yyvsp[0].node));
      if (exact_types){
        switch((yyvsp[0].node)->type){
          case TYPE_NUMBER:
          case TYPE_ANY:
          case TYPE_REAL:
            {
              (yyval.node)->type = (yyvsp[0].node)->type;
              break;
            }

          default:
            {
              (yyval.node)->type = TYPE_ANY;
              type_error("Bad argument 1 to ++x", (yyvsp[0].node)->type);
            }
        }
      } else (yyval.node)->type = TYPE_ANY;
    }
#line 4799 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 172: /* expr0: L_DEC lvalue  */
#line 2151 "src/compiler/internal/grammar.y"
    {
      CREATE_UNARY_OP((yyval.node), F_PRE_DEC, 0, (yyvsp[0].node));
      if (exact_types){
        switch((yyvsp[0].node)->type){
          case TYPE_NUMBER:
          case TYPE_ANY:
          case TYPE_REAL:
            {
              (yyval.node)->type = (yyvsp[0].node)->type;
              break;
            }

          default:
            {
              (yyval.node)->type = TYPE_ANY;
              type_error("Bad argument 1 to --x", (yyvsp[0].node)->type);
            }
        }
      } else (yyval.node)->type = TYPE_ANY;

    }
#line 4825 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 173: /* expr0: L_AWAIT expr0  */
#line 2173 "src/compiler/internal/grammar.y"
    {
      if (!compiling_async_function) {
        yyerror("await is only allowed inside an async function.");
      }
      if (context & NO_SUSPEND_CONTEXT) {
        yyerror("await cannot suspend across a synchronous catch block.");
      }
      CREATE_UNARY_OP((yyval.node), F_AWAIT, promise_payload_type((yyvsp[0].node)->type), (yyvsp[0].node));
    }
#line 4839 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 174: /* expr0: L_NOT expr0  */
#line 2183 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[0].node)->kind == NODE_NUMBER) {
        (yyval.node) = (yyvsp[0].node);
        (yyval.node)->v.number = !((yyval.node)->v.number);
      } else {
        CREATE_UNARY_OP((yyval.node), F_NOT, TYPE_NUMBER, (yyvsp[0].node));
      }
    }
#line 4852 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 175: /* expr0: '~' expr0  */
#line 2192 "src/compiler/internal/grammar.y"
    {
      if (exact_types && !IS_TYPE((yyvsp[0].node)->type, TYPE_NUMBER))
        type_error("Bad argument to ~", (yyvsp[0].node)->type);
      if ((yyvsp[0].node)->kind == NODE_NUMBER) {
        (yyval.node) = (yyvsp[0].node);
        (yyval.node)->v.number = ~(yyval.node)->v.number;
      } else {
        CREATE_UNARY_OP((yyval.node), F_COMPL, TYPE_NUMBER, (yyvsp[0].node));
      }
    }
#line 4867 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 176: /* expr0: '-' expr0  */
#line 2203 "src/compiler/internal/grammar.y"
    {
      int result_type;
      if (exact_types){
        int t = (yyvsp[0].node)->type;
        if (!COMP_TYPE(t, TYPE_NUMBER)){
          type_error("Bad argument to unary '-'", t);
          result_type = TYPE_ANY;
        } else result_type = t;
      } else result_type = TYPE_ANY;

      switch ((yyvsp[0].node)->kind) {
        case NODE_NUMBER:
          (yyval.node) = (yyvsp[0].node);
          (yyval.node)->v.number = -(yyval.node)->v.number;
          break;
        case NODE_REAL:
          (yyval.node) = (yyvsp[0].node);
          (yyval.node)->v.real = -(yyval.node)->v.real;
          break;
        default:
          CREATE_UNARY_OP((yyval.node), F_NEGATE, result_type, (yyvsp[0].node));
      }
    }
#line 4895 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 177: /* expr0: lvalue L_INC  */
#line 2227 "src/compiler/internal/grammar.y"
    {
      CREATE_UNARY_OP((yyval.node), F_POST_INC, 0, (yyvsp[-1].node));
      (yyval.node)->v.number = F_POST_INC;
      if (exact_types){
        switch((yyvsp[-1].node)->type){
          case TYPE_NUMBER:
          case TYPE_ANY:
          case TYPE_REAL:
            {
              (yyval.node)->type = (yyvsp[-1].node)->type;
              break;
            }

          default:
            {
              (yyval.node)->type = TYPE_ANY;
              type_error("Bad argument 1 to x++", (yyvsp[-1].node)->type);
            }
        }
      } else (yyval.node)->type = TYPE_ANY;
    }
#line 4921 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 178: /* expr0: lvalue L_DEC  */
#line 2249 "src/compiler/internal/grammar.y"
    {
      CREATE_UNARY_OP((yyval.node), F_POST_DEC, 0, (yyvsp[-1].node));
      if (exact_types){
        switch((yyvsp[-1].node)->type){
          case TYPE_NUMBER:
          case TYPE_ANY:
          case TYPE_REAL:
            {
              (yyval.node)->type = (yyvsp[-1].node)->type;
              break;
            }

          default:
            {
              (yyval.node)->type = TYPE_ANY;
              type_error("Bad argument 1 to x--", (yyvsp[-1].node)->type);
            }
        }
      } else (yyval.node)->type = TYPE_ANY;
    }
#line 4946 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 185: /* return: L_RETURN ';'  */
#line 2279 "src/compiler/internal/grammar.y"
    {
      if (exact_types && !IS_TYPE(exact_types, TYPE_VOID))
        yywarn("Non-void functions must return a value.");
      CREATE_RETURN((yyval.node), 0);
      /* CREATE_RETURN stays lineless because it also synthesizes implicit
       * returns after the body has been consumed; a real `return;` is reduced
       * while current_line is still on the statement, so stamp it. */
      (yyval.node)->line = current_line_base + current_line;
    }
#line 4960 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 186: /* return: L_RETURN comma_expr ';'  */
#line 2289 "src/compiler/internal/grammar.y"
    {
      if (exact_types && !compatible_types((yyvsp[-1].node)->type, exact_types)) {
        char buf[256];
        char *end = EndOf(buf);
        char *p;

        p = strput(buf, end, "Type of returned value doesn't match function return type ");
        p = get_two_types(p, end, (yyvsp[-1].node)->type, exact_types);
        yyerror("%s", buf);
      }
      // Match the assignment rules: a scalar returned from a declared int or
      // float function is coerced, so `int f() { return sqrt(x); }` really
      // yields an int. Mixed/untyped functions keep the value as is.
      if (exact_types == TYPE_NUMBER && (yyvsp[-1].node)->type == TYPE_REAL) {
        warn_float_truncated_to_int((yyvsp[-1].node));
        (yyvsp[-1].node) = promote_to_int((yyvsp[-1].node));
      } else if (exact_types == TYPE_REAL && (yyvsp[-1].node)->type == TYPE_NUMBER) {
        (yyvsp[-1].node) = promote_to_float((yyvsp[-1].node));
      }
      if (IS_NODE((yyvsp[-1].node), NODE_NUMBER, 0)) {
        CREATE_RETURN((yyval.node), 0);
      } else {
        CREATE_RETURN((yyval.node), (yyvsp[-1].node));
      }
      /* `return <constant>;` is built entirely from lineless nodes, so without
       * this stamp its bytecode inherits the previous statement's line (0 for
       * the first function of an #included header). */
      (yyval.node)->line = current_line_base + current_line;
    }
#line 4994 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 187: /* expr_list: %empty  */
#line 2322 "src/compiler/internal/grammar.y"
            {
      CREATE_EXPR_LIST((yyval.node), 0);
    }
#line 5002 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 188: /* expr_list: expr_list2  */
#line 2326 "src/compiler/internal/grammar.y"
    {
      CREATE_EXPR_LIST((yyval.node), (yyvsp[0].node));
    }
#line 5010 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 189: /* expr_list: expr_list2 ','  */
#line 2330 "src/compiler/internal/grammar.y"
    {
      CREATE_EXPR_LIST((yyval.node), (yyvsp[-1].node));
    }
#line 5018 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 190: /* expr_list_node: expr0  */
#line 2337 "src/compiler/internal/grammar.y"
    {
      CREATE_EXPR_NODE((yyval.node), (yyvsp[0].node), 0);
    }
#line 5026 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 191: /* expr_list_node: expr0 L_DOT_DOT_DOT  */
#line 2341 "src/compiler/internal/grammar.y"
    {
      CREATE_EXPR_NODE((yyval.node), (yyvsp[-1].node), 1);
    }
#line 5034 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 192: /* expr_list2: expr_list_node  */
#line 2348 "src/compiler/internal/grammar.y"
    {
      (yyvsp[0].node)->kind = 1;
      (yyval.node) = (yyvsp[0].node);
    }
#line 5043 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 193: /* expr_list2: expr_list2 ',' expr_list_node  */
#line 2353 "src/compiler/internal/grammar.y"
    {
      (yyvsp[0].node)->kind = 0;

      (yyval.node) = (yyvsp[-2].node);
      (yyval.node)->kind++;
      (yyval.node)->l.expr->r.expr = (yyvsp[0].node);
      (yyval.node)->l.expr = (yyvsp[0].node);
    }
#line 5056 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 194: /* expr_list3: %empty  */
#line 2365 "src/compiler/internal/grammar.y"
            {
      /* this is a dummy node */
      CREATE_EXPR_LIST((yyval.node), 0);
    }
#line 5065 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 195: /* expr_list3: expr_list4  */
#line 2370 "src/compiler/internal/grammar.y"
    {
      CREATE_EXPR_LIST((yyval.node), (yyvsp[0].node));
    }
#line 5073 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 196: /* expr_list3: expr_list4 ','  */
#line 2374 "src/compiler/internal/grammar.y"
    {
      CREATE_EXPR_LIST((yyval.node), (yyvsp[-1].node));
    }
#line 5081 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 197: /* expr_list4: assoc_pair  */
#line 2381 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = new_node_no_line();
      (yyval.node)->kind = 2;
      (yyval.node)->v.expr = (yyvsp[0].node);
      (yyval.node)->r.expr = 0;
      (yyval.node)->type = 0;
      /* we keep track of the end of the chain in the left nodes */
      (yyval.node)->l.expr = (yyval.node);
    }
#line 5095 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 198: /* expr_list4: expr_list4 ',' assoc_pair  */
#line 2391 "src/compiler/internal/grammar.y"
    {
      parse_node_t *expr;

      expr = new_node_no_line();
      expr->kind = 0;
      expr->v.expr = (yyvsp[0].node);
      expr->r.expr = 0;
      expr->type = 0;

      (yyvsp[-2].node)->l.expr->r.expr = expr;
      (yyvsp[-2].node)->l.expr = expr;
      (yyvsp[-2].node)->kind += 2;
      (yyval.node) = (yyvsp[-2].node);
    }
#line 5114 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 199: /* assoc_pair: expr0 ':' expr0  */
#line 2409 "src/compiler/internal/grammar.y"
    {
      CREATE_TWO_VALUES((yyval.node), 0, (yyvsp[-2].node), (yyvsp[0].node));
    }
#line 5122 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 200: /* lvalue: expr4  */
#line 2416 "src/compiler/internal/grammar.y"
    {
#define LV_ILLEGAL 1
#define LV_RANGE 2
#define LV_INDEX 4
      /* Restrictive lvalues, but I think they make more sense :) */
      (yyval.node) = (yyvsp[0].node);
      if((yyval.node)->kind == NODE_BINARY_OP && (yyval.node)->v.number == F_TYPE_CHECK)
        (yyval.node) = (yyval.node)->l.expr;
      switch((yyval.node)->kind) {
        default:
          yyerror("Illegal lvalue");
          break;
        case NODE_PARAMETER:
          (yyval.node)->kind = NODE_PARAMETER_LVALUE;
          break;
        case NODE_TERNARY_OP:
          (yyval.node)->v.number = (yyval.node)->r.expr->v.number;
        case NODE_OPCODE_1:
        case NODE_UNARY_OP_1:
        case NODE_BINARY_OP:
          if ((yyval.node)->v.number >= F_LOCAL && (yyval.node)->v.number <= F_MEMBER)
            (yyval.node)->v.number++; /* make it an lvalue */
          else if ((yyval.node)->v.number == F_MAP_MEMBER)
            /* map_member/map_member_lvalue sit outside the [F_LOCAL, F_MEMBER]
             * run, but pair up the same way: the lvalue form is the next one. */
            (yyval.node)->v.number++;
          else if ((yyval.node)->v.number >= F_INDEX
              && (yyval.node)->v.number <= F_RE_RANGE) {
            parse_node_t *node = (yyval.node);
            int flag = 0;
            do {
              switch(node->kind) {
                case NODE_PARAMETER:
                  node->kind = NODE_PARAMETER_LVALUE;
                  flag |= LV_ILLEGAL;
                  break;
                case NODE_TERNARY_OP:
                  node->v.number = node->r.expr->v.number;
                case NODE_OPCODE_1:
                case NODE_UNARY_OP_1:
                case NODE_BINARY_OP:
                  if(node->kind == NODE_BINARY_OP &&
                      node->v.number == F_TYPE_CHECK) {
                    node = node->l.expr;
                    continue;
                  }

                  if (node->v.number >= F_LOCAL
                      && node->v.number <= F_MEMBER) {
                    node->v.number++;
                    flag |= LV_ILLEGAL;
                    break;
                  } else if (node->v.number == F_INDEX ||
                      node->v.number == F_RINDEX) {
                    node->v.number++;
                    flag |= LV_INDEX;
                    break;
                  } else if (node->v.number >= F_ADD_EQ
                      && node->v.number <= F_ASSIGN) {
                    if (!(flag & LV_INDEX)) {
                      yyerror("Illegal lvalue, a possible lvalue is (x <assign> y)[a]");
                    }
                    if (node->r.expr->kind == NODE_BINARY_OP||
                        node->r.expr->kind == NODE_TERNARY_OP){
                      if (node->r.expr->v.number >= F_NN_RANGE_LVALUE && node->r.expr->v.number <= F_NR_RANGE_LVALUE)
                        yyerror("Illegal to have (x[a..b] <assign> y) to be the beginning of an lvalue");
                    }
                    flag = LV_ILLEGAL;
                    break;
                  } else if (node->v.number >= F_NN_RANGE
                      && node->v.number <= F_RE_RANGE) {
                    if (flag & LV_RANGE) {
                      yyerror("Can't do range lvalue of range lvalue.");
                      flag |= LV_ILLEGAL;
                      break;
                    }
                    if (flag & LV_INDEX){
                      yyerror("Can't do indexed lvalue of range lvalue.");
                      flag |= LV_ILLEGAL;
                      break;
                    }
                    if (node->v.number == F_NE_RANGE) {
                      /* x[foo..] -> x[foo..<1] */
                      parse_node_t *rchild = node->r.expr;
                      node->kind = NODE_TERNARY_OP;
                      CREATE_BINARY_OP(node->r.expr,
                          F_NR_RANGE_LVALUE,
                          0, 0, rchild);
                      CREATE_NUMBER(node->r.expr->l.expr, 1);
                    } else if (node->v.number == F_RE_RANGE) {
                      /* x[<foo..] -> x[<foo..<1] */
                      parse_node_t *rchild = node->r.expr;
                      node->kind = NODE_TERNARY_OP;
                      CREATE_BINARY_OP(node->r.expr,
                          F_RR_RANGE_LVALUE,
                          0, 0, rchild);
                      CREATE_NUMBER(node->r.expr->l.expr, 1);
                    } else
                      node->r.expr->v.number++;
                    flag |= LV_RANGE;
                    node = node->r.expr->r.expr;
                    continue;
                  }
                default:
                  yyerror("Illegal lvalue");
                  flag = LV_ILLEGAL;
                  break;
              }
              if ((flag & LV_ILLEGAL) || !(node = node->r.expr)) break;
            } while (1);
            break;
          } else
            yyerror("Illegal lvalue");
          break;
      }
    }
#line 5243 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 202: /* l_new_function_open: L_FUNCTION_OPEN efun_override  */
#line 2537 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = ((yyvsp[0].number) << 8) | FP_EFUN;
    }
#line 5251 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 204: /* expr4: L_DEFINED_NAME  */
#line 2545 "src/compiler/internal/grammar.y"
    {
      int i;
      if ((i = (yyvsp[0].ihe)->dn.local_num) != -1) {
        type_of_locals_ptr[i] &= ~LOCAL_MOD_UNUSED;
        if (type_of_locals_ptr[i] & LOCAL_MOD_REF)
          CREATE_OPCODE_1((yyval.node), F_REF, type_of_locals_ptr[i] & ~LOCAL_MOD_REF,i & 0xff);
        else
          CREATE_OPCODE_1((yyval.node), F_LOCAL, type_of_locals_ptr[i], i & 0xff);
        if (current_function_context)
          current_function_context->num_locals++;
      } else
        if ((i = (yyvsp[0].ihe)->dn.global_num) != -1) {
          if (current_function_context)
            current_function_context->bindable = FP_NOT_BINDABLE;
          CREATE_OPCODE_1((yyval.node), F_GLOBAL,
              VAR_TEMP(i)->type & ~DECL_MODS, i);
          if (VAR_TEMP(i)->type & DECL_HIDDEN) {
            char buf[256];
            char *end = EndOf(buf);
            char *p;

            p = strput(buf, end, "Illegal to use private variable '");
            p = strput(p, end, (yyvsp[0].ihe)->name);
            p = strput(p, end, "'");
            yyerror("%s", buf);
          }
        } else if ((yyvsp[0].ihe)->dn.function_num != -1) {
          /* Local function - create function pointer */
          (yyval.node) = new_node();
          (yyval.node)->kind = NODE_FUNCTION_CONSTRUCTOR;
          (yyval.node)->type = TYPE_FUNCTION;
          (yyval.node)->r.expr = 0;
          (yyval.node)->l.expr = 0;
          (yyval.node)->v.number = ((yyvsp[0].ihe)->dn.function_num << 8) | FP_LOCAL;
          
          if (current_function_context)
            current_function_context->bindable = FP_NOT_BINDABLE;
        } else if ((yyvsp[0].ihe)->dn.simul_num != -1) {
          /* Simul efun - create function pointer */
          (yyval.node) = new_node();
          (yyval.node)->kind = NODE_FUNCTION_CONSTRUCTOR;
          (yyval.node)->type = TYPE_FUNCTION;
          (yyval.node)->r.expr = 0;
          (yyval.node)->l.expr = 0;
          (yyval.node)->v.number = ((yyvsp[0].ihe)->dn.simul_num << 8) | FP_SIMUL;
          
          if (current_function_context)
            current_function_context->bindable = FP_NOT_BINDABLE;
        } else if ((yyvsp[0].ihe)->dn.efun_num != -1) {
          /* Efun - create function pointer */
          (yyval.node) = new_node();
          (yyval.node)->kind = NODE_FUNCTION_CONSTRUCTOR;
          (yyval.node)->type = TYPE_FUNCTION;
          (yyval.node)->r.expr = 0;
          (yyval.node)->l.expr = 0;
          (yyval.node)->v.number = ((yyvsp[0].ihe)->dn.efun_num << 8) | FP_EFUN;
        } else {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          constexpr int max_local_variables = kMaxLocalVariables;
          p = strput(buf, end, "Undefined variable '");
          p = strput(p, end, (yyvsp[0].ihe)->name);
          p = strput(p, end, "'");
          if (current_number_of_locals < max_local_variables) {
            add_local_name((yyvsp[0].ihe)->name, TYPE_ANY);
          }
          CREATE_ERROR((yyval.node));
          yyerror("%s", buf);
        }
    }
#line 5328 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 205: /* expr4: L_IDENTIFIER  */
#line 2618 "src/compiler/internal/grammar.y"
    {
      char buf[256];
      char *end = EndOf(buf);
      char *p;

      /* Treat bare identifiers as function pointers - let compiler resolve them later */
      (yyval.node) = new_node();
      (yyval.node)->kind = NODE_FUNCTION_CONSTRUCTOR;
      (yyval.node)->type = TYPE_FUNCTION;
      (yyval.node)->r.expr = 0;
      CREATE_STRING((yyval.node)->l.expr, (yyvsp[0].string));
      (yyval.node)->v.number = FP_FUNCTIONAL;
      
      /* Mark as not bindable - same as (: funcname :) syntax */
      if (current_function_context)
        current_function_context->bindable = FP_NOT_BINDABLE;
    }
#line 5350 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 206: /* expr4: L_PARAMETER  */
#line 2636 "src/compiler/internal/grammar.y"
    {
      CREATE_PARAMETER((yyval.node), TYPE_ANY, (yyvsp[0].number));
    }
#line 5358 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 207: /* @13: %empty  */
#line 2640 "src/compiler/internal/grammar.y"
    {
      (yyval.contextp) = current_function_context;
      /* already flagged as an error */
      if (current_function_context)
        current_function_context = current_function_context->parent;
    }
#line 5369 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 208: /* expr4: '$' '(' @13 comma_expr ')'  */
#line 2647 "src/compiler/internal/grammar.y"
    {
      parse_node_t *node;

      current_function_context = (yyvsp[-2].contextp);

      if (!current_function_context || current_function_context->num_parameters < 0) {
        /* This was illegal, and error'ed when the '$' token
         * was returned.
         */
        CREATE_ERROR((yyval.node));
      } else {
        CREATE_OPCODE_1((yyval.node), F_LOCAL, (yyvsp[-1].node)->type,
            current_function_context->values_list->kind++);

        node = new_node_no_line();
        node->type = 0;
        current_function_context->values_list->l.expr->r.expr = node;
        current_function_context->values_list->l.expr = node;
        node->r.expr = 0;
        node->v.expr = (yyvsp[-1].node);
      }
    }
#line 5396 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 209: /* expr4: expr4 L_ARROW identifier  */
#line 2670 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-2].node)->type == TYPE_ANY) {
        int cmi;
        lpc_type_t tp;

        if ((cmi = lookup_any_class_member((yyvsp[0].string), &tp)) != -1) {
          CREATE_UNARY_OP_1((yyval.node), F_MEMBER, tp, (yyvsp[-2].node), 0);
          (yyval.node)->l.number = cmi;
        } else {
          CREATE_ERROR((yyval.node));
        }
      } else if ((yyvsp[-2].node)->type == TYPE_MAPPING) {
        CREATE_UNARY_OP_1((yyval.node), F_MAP_MEMBER, TYPE_ANY, (yyvsp[-2].node), 0);
        (yyval.node)->l.number = store_prog_string((yyvsp[0].string));
        (yyval.node)->type = TYPE_ANY;
      } else if (!IS_CLASS((yyvsp[-2].node)->type)) {
        yyerror("Left argument of -> is not a class or mapping");
        CREATE_ERROR((yyval.node));
      } else {
        CREATE_UNARY_OP_1((yyval.node), F_MEMBER, 0, (yyvsp[-2].node), 0);
        (yyval.node)->l.number = lookup_class_member(CLASS_IDX((yyvsp[-2].node)->type),
            (yyvsp[0].string),
            &((yyval.node)->type));
      }

      scratch_free((yyvsp[0].string));
    }
#line 5428 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 210: /* expr4: expr4 L_DOT identifier  */
#line 2698 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-2].node)->type == TYPE_ANY) {
        int cmi;
        lpc_type_t tp;

        if ((cmi = lookup_any_class_member_soft((yyvsp[0].string), &tp)) != -1) {
          CREATE_UNARY_OP_1((yyval.node), F_MEMBER, tp, (yyvsp[-2].node), 0);
          (yyval.node)->l.number = cmi;
        } else {
          /* A mixed value with no matching class member is read as a mapping
           * key; at run time a non-mapping reports that itself. */
          CREATE_UNARY_OP_1((yyval.node), F_MAP_MEMBER, TYPE_ANY, (yyvsp[-2].node), 0);
          (yyval.node)->l.number = store_prog_string((yyvsp[0].string));
          (yyval.node)->type = TYPE_ANY;
        }
      } else if ((yyvsp[-2].node)->type == TYPE_MAPPING) {
        CREATE_UNARY_OP_1((yyval.node), F_MAP_MEMBER, TYPE_ANY, (yyvsp[-2].node), 0);
        (yyval.node)->l.number = store_prog_string((yyvsp[0].string));
        (yyval.node)->type = TYPE_ANY;
      } else if (!IS_CLASS((yyvsp[-2].node)->type)) {
        yyerror("Left argument of . is not a class or mapping");
        CREATE_ERROR((yyval.node));
      } else {
        CREATE_UNARY_OP_1((yyval.node), F_MEMBER, 0, (yyvsp[-2].node), 0);
        (yyval.node)->l.number = lookup_class_member(CLASS_IDX((yyvsp[-2].node)->type),
            (yyvsp[0].string),
            &((yyval.node)->type));
      }

      scratch_free((yyvsp[0].string));
    }
#line 5464 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 211: /* expr4: expr4 L_OPTIONAL_DOT identifier  */
#line 2730 "src/compiler/internal/grammar.y"
    {
      /* Mapping-only, and short-circuits to 0 instead of erroring when the
       * value is not a mapping at run time. */
      CREATE_UNARY_OP_1((yyval.node), F_MAP_MEMBER_OPTIONAL, TYPE_ANY, (yyvsp[-2].node), 0);
      (yyval.node)->l.number = store_prog_string((yyvsp[0].string));
      (yyval.node)->type = TYPE_ANY;
      scratch_free((yyvsp[0].string));
    }
#line 5477 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 212: /* expr4: expr4 L_OPTIONAL_DOT '[' comma_expr ']'  */
#line 2739 "src/compiler/internal/grammar.y"
    {
      CREATE_BINARY_OP((yyval.node), F_MAP_INDEX_OPTIONAL, TYPE_ANY, (yyvsp[-1].node), (yyvsp[-4].node));
      (yyval.node)->type = TYPE_ANY;
    }
#line 5486 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 213: /* expr4: expr4 L_DOT_OPTIONAL '[' comma_expr ']'  */
#line 2744 "src/compiler/internal/grammar.y"
    {
      CREATE_BINARY_OP((yyval.node), F_MAP_INDEX_OPTIONAL, TYPE_ANY, (yyvsp[-1].node), (yyvsp[-4].node));
      (yyval.node)->type = TYPE_ANY;
    }
#line 5495 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 214: /* expr4: expr4 '[' comma_expr L_RANGE comma_expr ']'  */
#line 2749 "src/compiler/internal/grammar.y"
    {
    if (!CONFIG_INT(__RC_OLD_RANGE_BEHAVIOR__)) {
      if (CONFIG_INT(__RC_WARN_OLD_RANGE_BEHAVIOR__)) {
      if ((yyvsp[-5].node)->type != TYPE_MAPPING &&
          (yyvsp[-1].node)->kind == NODE_NUMBER && (yyvsp[-1].node)->v.number < 0)
        yywarn("A negative constant as the second element of arr[x..y] no longer means indexing from the end.  Use arr[x..<y]");
      }
    }
      (yyval.node) = make_range_node(F_NN_RANGE, (yyvsp[-5].node), (yyvsp[-3].node), (yyvsp[-1].node));
    }
#line 5510 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 215: /* expr4: expr4 '[' '<' comma_expr L_RANGE comma_expr ']'  */
#line 2760 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = make_range_node(F_RN_RANGE, (yyvsp[-6].node), (yyvsp[-3].node), (yyvsp[-1].node));
    }
#line 5518 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 216: /* expr4: expr4 '[' '<' comma_expr L_RANGE '<' comma_expr ']'  */
#line 2764 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-1].node)->kind == NODE_NUMBER && (yyvsp[-1].node)->v.number <= 1)
        (yyval.node) = make_range_node(F_RE_RANGE, (yyvsp[-7].node), (yyvsp[-4].node), 0);
      else
        (yyval.node) = make_range_node(F_RR_RANGE, (yyvsp[-7].node), (yyvsp[-4].node), (yyvsp[-1].node));
    }
#line 5529 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 217: /* expr4: expr4 '[' comma_expr L_RANGE '<' comma_expr ']'  */
#line 2771 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-1].node)->kind == NODE_NUMBER && (yyvsp[-1].node)->v.number <= 1)
        (yyval.node) = make_range_node(F_NE_RANGE, (yyvsp[-6].node), (yyvsp[-4].node), 0);
      else
        (yyval.node) = make_range_node(F_NR_RANGE, (yyvsp[-6].node), (yyvsp[-4].node), (yyvsp[-1].node));
    }
#line 5540 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 218: /* expr4: expr4 '[' comma_expr L_RANGE ']'  */
#line 2778 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = make_range_node(F_NE_RANGE, (yyvsp[-4].node), (yyvsp[-2].node), 0);
    }
#line 5548 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 219: /* expr4: expr4 '[' '<' comma_expr L_RANGE ']'  */
#line 2782 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = make_range_node(F_RE_RANGE, (yyvsp[-5].node), (yyvsp[-2].node), 0);
    }
#line 5556 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 220: /* expr4: expr4 '[' '<' comma_expr ']'  */
#line 2786 "src/compiler/internal/grammar.y"
    {
      if (IS_NODE((yyvsp[-4].node), NODE_CALL, F_AGGREGATE)
          && (yyvsp[-1].node)->kind == NODE_NUMBER) {
        int i = (yyvsp[-1].node)->v.number;
        if (i < 1 || i > (yyvsp[-4].node)->l.number)
          yyerror("Illegal index to array constant.");
        else {
          parse_node_t *node = (yyvsp[-4].node)->r.expr;
          i = (yyvsp[-4].node)->l.number - i;
          while (i--)
            node = node->r.expr;
          (yyval.node) = node->v.expr;
          break;
        }
      }
      CREATE_BINARY_OP((yyval.node), F_RINDEX, 0, (yyvsp[-1].node), (yyvsp[-4].node));
      if (exact_types) {
        switch((yyvsp[-4].node)->type) {
          case TYPE_MAPPING:
            yyerror("Illegal index for mapping.");
          case TYPE_ANY:
            (yyval.node)->type = TYPE_ANY;
            break;
          case TYPE_STRING:
          case TYPE_BUFFER:
            (yyval.node)->type = TYPE_NUMBER;
            if (!IS_TYPE((yyvsp[-1].node)->type,TYPE_NUMBER))
              type_error("Bad type of index", (yyvsp[-1].node)->type);
            break;

          default:
            if ((yyvsp[-4].node)->type & TYPE_MOD_ARRAY) {
              (yyval.node)->type = (yyvsp[-4].node)->type & ~TYPE_MOD_ARRAY;
              if ((yyval.node)->type != TYPE_ANY)
                (yyval.node) = add_type_check((yyval.node), (yyval.node)->type);
              if (!IS_TYPE((yyvsp[-1].node)->type,TYPE_NUMBER))
                type_error("Bad type of index", (yyvsp[-1].node)->type);
            } else {
              type_error("Value indexed has a bad type ", (yyvsp[-4].node)->type);
              (yyval.node)->type = TYPE_ANY;
            }
        }
      } else (yyval.node)->type = TYPE_ANY;
    }
#line 5605 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 221: /* expr4: expr4 '[' comma_expr ']'  */
#line 2831 "src/compiler/internal/grammar.y"
    {
      /* Something stupid like ({ 1, 2, 3 })[1]; we take the
       * time to optimize this because people who don't understand
       * the preprocessor often write things like:
       *
       * #define MY_ARRAY ({ "foo", "bar", "bazz" })
       * ...
       * ... MY_ARRAY[1] ...
       *
       * which of course expands to the above.
       */
      if (IS_NODE((yyvsp[-3].node), NODE_CALL, F_AGGREGATE) && (yyvsp[-1].node)->kind == NODE_NUMBER) {
        int i = (yyvsp[-1].node)->v.number;
        if (i < 0 || i >= (yyvsp[-3].node)->l.number)
          yyerror("Illegal index to array constant.");
        else {
          parse_node_t *node = (yyvsp[-3].node)->r.expr;
          while (i--)
            node = node->r.expr;
          (yyval.node) = node->v.expr;
          break;
        }
      }
#ifndef OLD_RANGE_BEHAVIOR
      if ((yyvsp[-1].node)->kind == NODE_NUMBER && (yyvsp[-1].node)->v.number < 0)
        yywarn("A negative constant in arr[x] no longer means indexing from the end.  Use arr[<x]");
#endif
      CREATE_BINARY_OP((yyval.node), F_INDEX, 0, (yyvsp[-1].node), (yyvsp[-3].node));
      if (exact_types) {
        switch((yyvsp[-3].node)->type) {
          case TYPE_MAPPING:
          case TYPE_ANY:
            (yyval.node)->type = TYPE_ANY;
            break;
          case TYPE_STRING:
          case TYPE_BUFFER:
            (yyval.node)->type = TYPE_NUMBER;
            if (!IS_TYPE((yyvsp[-1].node)->type,TYPE_NUMBER))
              type_error("Bad type of index", (yyvsp[-1].node)->type);
            break;

          default:
            if ((yyvsp[-3].node)->type & TYPE_MOD_ARRAY) {
              (yyval.node)->type = (yyvsp[-3].node)->type & ~TYPE_MOD_ARRAY;
              if((yyval.node)->type != TYPE_ANY)
                (yyval.node) = add_type_check((yyval.node), (yyval.node)->type);
              if (!IS_TYPE((yyvsp[-1].node)->type,TYPE_NUMBER))
                type_error("Bad type of index", (yyvsp[-1].node)->type);
            } else {
              type_error("Value indexed has a bad type ", (yyvsp[-3].node)->type);
              (yyval.node)->type = TYPE_ANY;
            }
        }
      } else (yyval.node)->type = TYPE_ANY;
    }
#line 5665 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 223: /* expr4: '(' comma_expr ')'  */
#line 2888 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = (yyvsp[-1].node);
    }
#line 5673 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 227: /* @14: %empty  */
#line 2895 "src/compiler/internal/grammar.y"
    {
      constexpr int max_local_variables = kMaxLocalVariables;

      if ((yyvsp[0].number) != TYPE_FUNCTION) yyerror("Reserved type name unexpected.");
      (yyval.func_block).num_local = current_number_of_locals;
      (yyval.func_block).max_num_locals = max_num_locals;
      (yyval.func_block).context = context;
      (yyval.func_block).save_current_type = current_type;
      (yyval.func_block).save_exact_types = exact_types;
      if (type_of_locals_ptr + max_num_locals + max_local_variables >= &type_of_locals[type_of_locals_size])
        reallocate_locals();
      deactivate_current_locals();
      locals_ptr += current_number_of_locals;
      type_of_locals_ptr += max_num_locals;
      max_num_locals = current_number_of_locals = 0;
      push_function_context();
      current_function_context->num_parameters = -1;
      exact_types = TYPE_ANY;
      context = 0;
    }
#line 5698 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 228: /* expr4: L_BASIC_TYPE @14 '(' argument ')' block  */
#line 2916 "src/compiler/internal/grammar.y"
    {
      if ((yyvsp[-2].argument).flags & ARG_IS_VARARGS) {
        yyerror("Anonymous varargs functions aren't implemented");
      }
      if (!(yyvsp[0].decl).node) {
        CREATE_RETURN((yyvsp[0].decl).node, 0);
      } else if ((yyvsp[0].decl).node->kind != NODE_RETURN &&
          ((yyvsp[0].decl).node->kind != NODE_TWO_VALUES || (yyvsp[0].decl).node->r.expr->kind != NODE_RETURN)) {
        parse_node_t *replacement;
        CREATE_STATEMENTS(replacement, (yyvsp[0].decl).node, 0);
        CREATE_RETURN(replacement->r.expr, 0);
        (yyvsp[0].decl).node = replacement;
      }

      (yyval.node) = new_node();
      (yyval.node)->kind = NODE_ANON_FUNC;
      (yyval.node)->type = TYPE_FUNCTION;
      (yyval.node)->l.number = (max_num_locals - (yyvsp[-2].argument).num_arg);
      (yyval.node)->r.expr = (yyvsp[0].decl).node;
      (yyval.node)->v.number = (yyvsp[-2].argument).num_arg;
      if (current_function_context->bindable)
        (yyval.node)->v.number |= 0x10000;
      free_all_local_names(1);

      current_number_of_locals = (yyvsp[-4].func_block).num_local;
      max_num_locals = (yyvsp[-4].func_block).max_num_locals;
      context = (yyvsp[-4].func_block).context;
      current_type = (yyvsp[-4].func_block).save_current_type;
      exact_types = (yyvsp[-4].func_block).save_exact_types;
      pop_function_context();

      locals_ptr -= current_number_of_locals;
      type_of_locals_ptr -= max_num_locals;
      reactivate_current_locals();
    }
#line 5738 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 229: /* expr4: l_new_function_open ':' ')'  */
#line 2952 "src/compiler/internal/grammar.y"
    {
      if (CONFIG_INT(__RC_WOMBLES__)) {
        if(*(outp-2) != ':') {
          yyerror("End of functional not found");
        }
      }
      (yyval.node) = new_node();
      (yyval.node)->kind = NODE_FUNCTION_CONSTRUCTOR;
      (yyval.node)->type = TYPE_FUNCTION;
      (yyval.node)->r.expr = 0;
      switch ((yyvsp[-2].number) & 0xff) {
        case FP_L_VAR:
          yyerror("Illegal to use local variable in a functional.");
          CREATE_NUMBER((yyval.node)->l.expr, 0);
          (yyval.node)->l.expr->r.expr = 0;
          (yyval.node)->l.expr->l.expr = 0;
          (yyval.node)->v.number = FP_FUNCTIONAL;
          break;
        case FP_G_VAR:
          CREATE_OPCODE_1((yyval.node)->l.expr, F_GLOBAL, 0, (yyvsp[-2].number) >> 8);
          (yyval.node)->v.number = FP_FUNCTIONAL | FP_NOT_BINDABLE;
          if (VAR_TEMP((yyval.node)->l.expr->l.number)->type & DECL_HIDDEN) {
            char buf[256];
            char *end = EndOf(buf);
            char *p;

            p = strput(buf, end, "Illegal to use private variable '");
            p = strput(p, end, VAR_TEMP((yyval.node)->l.expr->l.number)->name);
            p = strput(p, end, "'");
            yyerror("%s", buf);
          }
          break;
        default:
          (yyval.node)->v.number = (yyvsp[-2].number);
          break;
      }
    }
#line 5780 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 230: /* expr4: l_new_function_open ',' expr_list2 ':' ')'  */
#line 2990 "src/compiler/internal/grammar.y"
    {
      if (CONFIG_INT(__RC_WOMBLES__)) {
        if(*(outp-2) != ':') {
          yyerror("End of functional not found");
        }
      }
      (yyval.node) = new_node();
      (yyval.node)->kind = NODE_FUNCTION_CONSTRUCTOR;
      (yyval.node)->type = TYPE_FUNCTION;
      (yyval.node)->v.number = (yyvsp[-4].number);
      (yyval.node)->r.expr = (yyvsp[-2].node);

      switch ((yyvsp[-4].number) & 0xff) {
        case FP_EFUN: {
                        int *argp;
                        int f = (yyvsp[-4].number) >>8;
                        int num = (yyvsp[-2].node)->kind;
                        int max_arg = predefs[f].max_args;
                        if(f!=-1){
                          if (num > max_arg && max_arg != -1) {
                            parse_node_t *pn = (yyvsp[-2].node);

                            while (pn) {
                              if (pn->type & 1) break;
                              pn = pn->r.expr;
                            }

                            if (!pn) {
                              char bff[256];
                              char *end = EndOf(bff);
                              char *p;

                              p = strput(bff, end, "Too many arguments to ");
                              p = strput(p, end, predefs[f].word);
                              yyerror("%s", bff);
                            }
                          } else if (max_arg != -1 && exact_types) {
                            /*
                             * Now check all types of arguments to efuns.
                             */
                            int i, argn, tmp;
                            parse_node_t *enode = (yyvsp[-2].node);
                            argp = &efun_arg_types[predefs[f].arg_index];

                            for (argn = 0; argn < num; argn++) {
                              if (enode->type & 1) break;

                              tmp = enode->v.expr->type;
                              for (i=0; !compatible_types(tmp, argp[i])
                                  && argp[i] != 0; i++)
                                ;
                              if (argp[i] == 0) {
                                char buf[256];
                                char *end = EndOf(buf);
                                char *p;

                                p = strput(buf, end, "Bad argument ");
                                p = strput_int(p, end, argn+1);
                                p = strput(p, end, " to efun ");
                                p = strput(p, end, predefs[f].word);
                                p = strput(p, end, "()");
                                yyerror("%s", buf);
                              } else {
                                /* this little section necessary b/c in the
                                   case float | int we dont want to do
                                   promoting. */
                                if (tmp == TYPE_NUMBER && argp[i] == TYPE_REAL) {
                                  for (i++; argp[i] && argp[i] != TYPE_NUMBER; i++)
                                    ;
                                  if (!argp[i])
                                    enode->v.expr = promote_to_float(enode->v.expr);
                                }
                                if (tmp == TYPE_REAL && argp[i] == TYPE_NUMBER) {
                                  for (i++; argp[i] && argp[i] != TYPE_REAL; i++)
                                    ;
                                  if (!argp[i])
                                    enode->v.expr = promote_to_int(enode->v.expr);
                                }
                              }
                              while (argp[i] != 0)
                                i++;
                              argp += i + 1;
                              enode = enode->r.expr;
                            }
                          }
                        }
                        break;
                      }
        case FP_L_VAR:
        case FP_G_VAR:
                      yyerror("Can't give parameters to functional.");
                      break;
      }
    }
#line 5879 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 231: /* expr4: L_FUNCTION_OPEN comma_expr ':' ')'  */
#line 3085 "src/compiler/internal/grammar.y"
    {
      if (CONFIG_INT(__RC_WOMBLES__)) {
        if(*(outp-2) != ':') {
          yyerror("End of functional not found");
        }
      }
      if (current_function_context->num_locals)
        yyerror("Illegal to use local variable in functional.");
      if (current_function_context->values_list->r.expr)
        current_function_context->values_list->r.expr->kind = current_function_context->values_list->kind;

      (yyval.node) = new_node();
      (yyval.node)->kind = NODE_FUNCTION_CONSTRUCTOR;
      (yyval.node)->type = TYPE_FUNCTION;
      (yyval.node)->l.expr = (yyvsp[-2].node);
      if ((yyvsp[-2].node)->kind == NODE_STRING)
        yywarn("Function pointer returning string constant is NOT a function call");
      (yyval.node)->r.expr = current_function_context->values_list->r.expr;
      (yyval.node)->v.number = FP_FUNCTIONAL + current_function_context->bindable
        + (current_function_context->num_parameters << 8);
      pop_function_context();
    }
#line 5906 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 232: /* expr4: L_MAPPING_OPEN expr_list3 ']' ')'  */
#line 3108 "src/compiler/internal/grammar.y"
    {
      if (CONFIG_INT(__RC_WOMBLES__)) {
        if(*(outp-2) != ']') {
          yyerror("End of mapping not found");
        }
      }
      CREATE_CALL((yyval.node), F_AGGREGATE_ASSOC, TYPE_MAPPING, (yyvsp[-2].node));
    }
#line 5919 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 233: /* expr4: L_ARRAY_OPEN expr_list '}' ')'  */
#line 3117 "src/compiler/internal/grammar.y"
    {
      if (CONFIG_INT(__RC_WOMBLES__)) {
        if(*(outp-2) != '}') {
          yyerror("End of array not found");
        }
      }
      CREATE_CALL((yyval.node), F_AGGREGATE, TYPE_ANY | TYPE_MOD_ARRAY, (yyvsp[-2].node));
    }
#line 5932 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 234: /* expr_or_block: block  */
#line 3129 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = (yyvsp[0].decl).node;
      // Expression-position blocks have the same lexical lifetime as
      // statement blocks; do not leak their names into the enclosing scope.
      pop_n_locals((yyvsp[0].decl).num);
    }
#line 5943 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 235: /* expr_or_block: '(' comma_expr ')'  */
#line 3136 "src/compiler/internal/grammar.y"
    {
      /* catch/acatch/time_expression bodies run for their errors and cost;
       * retain operations that can fail before discarding their result. */
      (yyval.node) = insert_pop_value_keep_errors((yyvsp[-1].node));
    }
#line 5953 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 236: /* @15: %empty  */
#line 3145 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = PACK_SAVED_CONTEXT(context, current_type);
      context = SPECIAL_CONTEXT | NO_SUSPEND_CONTEXT;
    }
#line 5962 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 237: /* catch: L_CATCH @15 expr_or_block  */
#line 3150 "src/compiler/internal/grammar.y"
    {
      CREATE_CATCH((yyval.node), (yyvsp[0].node));
      context = SAVED_CONTEXT_FLAGS((yyvsp[-1].number));
      current_type = SAVED_CONTEXT_TYPE((yyvsp[-1].number));
    }
#line 5972 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 238: /* @16: %empty  */
#line 3159 "src/compiler/internal/grammar.y"
    {
      if (!compiling_async_function) {
        yyerror("acatch is only allowed inside an async function.");
      }
      (yyval.number) = PACK_SAVED_CONTEXT(context, current_type);
      context = SPECIAL_CONTEXT | ASYNC_CATCH_CONTEXT |
          (context & NO_SUSPEND_CONTEXT);
    }
#line 5985 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 239: /* acatch: L_ACATCH @16 expr_or_block  */
#line 3168 "src/compiler/internal/grammar.y"
    {
      CREATE_ACATCH((yyval.node), (yyvsp[0].node));
      context = SAVED_CONTEXT_FLAGS((yyvsp[-1].number));
      current_type = SAVED_CONTEXT_TYPE((yyvsp[-1].number));
    }
#line 5995 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 240: /* @17: %empty  */
#line 3177 "src/compiler/internal/grammar.y"
    {
      /* __TREE__ {} is a block in expression position: it owes the same two
       * duties as expr_or_block -- end the block's local scope and leave the
       * enclosing declarator's type untouched. Both are read after the block
       * has been reduced, so the entry type has to be saved here. */
      (yyval.number) = current_type;
    }
#line 6007 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 241: /* tree: L_TREE @17 block  */
#line 3185 "src/compiler/internal/grammar.y"
    {
#ifdef DEBUG
      (yyval.node) = new_node_no_line();
      lpc_tree_form((yyvsp[0].decl).node, (yyval.node));
#else
      (yyval.node) = 0;
#endif
      pop_n_locals((yyvsp[0].decl).num);
      current_type = (yyvsp[-1].number);
    }
#line 6022 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 242: /* tree: L_TREE '(' comma_expr ')'  */
#line 3196 "src/compiler/internal/grammar.y"
    {
#ifdef DEBUG
      (yyval.node) = new_node_no_line();
      lpc_tree_form((yyvsp[-1].node), (yyval.node));
#endif
    }
#line 6033 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 243: /* sscanf: L_SSCANF '(' expr0 ',' expr0 lvalue_list ')'  */
#line 3206 "src/compiler/internal/grammar.y"
    {
      int p = (yyvsp[-1].node)->v.number;
      CREATE_LVALUE_EFUN((yyval.node), TYPE_NUMBER, (yyvsp[-1].node));
      CREATE_BINARY_OP_1((yyval.node)->l.expr, F_SSCANF, 0, (yyvsp[-4].node), (yyvsp[-2].node), p);
    }
#line 6043 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 244: /* parse_command: L_PARSE_COMMAND '(' expr0 ',' expr0 ',' expr0 lvalue_list ')'  */
#line 3215 "src/compiler/internal/grammar.y"
    {
      int p = (yyvsp[-1].node)->v.number;
      CREATE_LVALUE_EFUN((yyval.node), TYPE_NUMBER, (yyvsp[-1].node));
      CREATE_TERNARY_OP_1((yyval.node)->l.expr, F_PARSE_COMMAND, 0,
          (yyvsp[-6].node), (yyvsp[-4].node), (yyvsp[-2].node), p);
    }
#line 6054 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 245: /* @18: %empty  */
#line 3225 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = PACK_SAVED_CONTEXT(context, current_type);
      context = SPECIAL_CONTEXT | NO_SUSPEND_CONTEXT;
    }
#line 6063 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 246: /* time_expression: L_TIME_EXPRESSION @18 expr_or_block  */
#line 3230 "src/compiler/internal/grammar.y"
    {
      CREATE_TIME_EXPRESSION((yyval.node), (yyvsp[0].node));
      context = SAVED_CONTEXT_FLAGS((yyvsp[-1].number));
      current_type = SAVED_CONTEXT_TYPE((yyvsp[-1].number));
    }
#line 6073 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 247: /* lvalue_list: %empty  */
#line 3239 "src/compiler/internal/grammar.y"
            {
      (yyval.node) = new_node_no_line();
      (yyval.node)->r.expr = 0;
      (yyval.node)->v.number = 0;
    }
#line 6083 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 248: /* lvalue_list: ',' lvalue lvalue_list  */
#line 3245 "src/compiler/internal/grammar.y"
    {
      parse_node_t *insert;

      (yyval.node) = (yyvsp[0].node);
      insert = new_node_no_line();
      insert->r.expr = (yyvsp[0].node)->r.expr;
      insert->l.expr = (yyvsp[-1].node);
      (yyvsp[0].node)->r.expr = insert;
      (yyval.node)->v.number++;
    }
#line 6098 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 249: /* string: string_con2  */
#line 3259 "src/compiler/internal/grammar.y"
    {
      CREATE_STRING((yyval.node), (yyvsp[0].string));
      scratch_free((yyvsp[0].string));
    }
#line 6107 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 252: /* string_like: string_like string  */
#line 3273 "src/compiler/internal/grammar.y"
    {
      parse_node_t *node;
      CREATE_BINARY_OP(node, F_ADD, TYPE_STRING, (yyvsp[-1].node), (yyvsp[0].node));
      (yyval.node) = node;
    }
#line 6117 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 253: /* string_like: string_like template_literal  */
#line 3279 "src/compiler/internal/grammar.y"
    {
      parse_node_t *node;
      CREATE_BINARY_OP(node, F_ADD, TYPE_STRING, (yyvsp[-1].node), (yyvsp[0].node));
      (yyval.node) = node;
    }
#line 6127 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 254: /* template_literal: L_TEMPLATE_HEAD expr0 template_parts  */
#line 3292 "src/compiler/internal/grammar.y"
    {
      parse_node_t *head_node, *coerced, *acc, *node;
      CREATE_STRING(head_node, (yyvsp[-2].string));
      CREATE_UNARY_OP(coerced, F_TEMPLATE_COERCE, TYPE_STRING, (yyvsp[-1].node));
      CREATE_BINARY_OP(acc, F_ADD, TYPE_STRING, head_node, coerced);
      CREATE_BINARY_OP(node, F_ADD, TYPE_STRING, acc, (yyvsp[0].node));
      (yyval.node) = node;
    }
#line 6140 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 255: /* template_parts: L_TEMPLATE_TAIL  */
#line 3304 "src/compiler/internal/grammar.y"
    {
      CREATE_STRING((yyval.node), (yyvsp[0].string));
    }
#line 6148 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 256: /* template_parts: L_TEMPLATE_MIDDLE expr0 template_parts  */
#line 3308 "src/compiler/internal/grammar.y"
    {
      parse_node_t *mid_node, *coerced, *acc, *node;
      CREATE_STRING(mid_node, (yyvsp[-2].string));
      CREATE_UNARY_OP(coerced, F_TEMPLATE_COERCE, TYPE_STRING, (yyvsp[-1].node));
      CREATE_BINARY_OP(acc, F_ADD, TYPE_STRING, mid_node, coerced);
      CREATE_BINARY_OP(node, F_ADD, TYPE_STRING, acc, (yyvsp[0].node));
      (yyval.node) = node;
    }
#line 6161 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 258: /* string_con1: '(' string_con1 ')'  */
#line 3321 "src/compiler/internal/grammar.y"
    {
      (yyval.string) = (yyvsp[-1].string);
    }
#line 6169 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 259: /* string_con1: string_con1 '+' string_con1  */
#line 3325 "src/compiler/internal/grammar.y"
    {
      (yyval.string) = scratch_join((yyvsp[-2].string), (yyvsp[0].string));
    }
#line 6177 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 261: /* string_con2: string_con2 L_STRING  */
#line 3333 "src/compiler/internal/grammar.y"
    {
      (yyval.string) = scratch_join((yyvsp[-1].string), (yyvsp[0].string));
    }
#line 6185 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 262: /* class_init: identifier ':' expr0  */
#line 3340 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = new_node();
      (yyval.node)->l.expr = (parse_node_t *)(yyvsp[-2].string);
      (yyval.node)->v.expr = (yyvsp[0].node);
      (yyval.node)->r.expr = 0;
    }
#line 6196 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 263: /* opt_class_init: %empty  */
#line 3350 "src/compiler/internal/grammar.y"
            {
      (yyval.node) = 0;
    }
#line 6204 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 264: /* opt_class_init: opt_class_init ',' class_init  */
#line 3354 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = (yyvsp[0].node);
      (yyval.node)->r.expr = (yyvsp[-2].node);
    }
#line 6213 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 265: /* @19: %empty  */
#line 3362 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = context;
      (yyvsp[0].number) = num_refs;
      context |= ARG_LIST;
    }
#line 6223 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 266: /* function_call: efun_override '(' @19 expr_list ')'  */
#line 3368 "src/compiler/internal/grammar.y"
    {
      context = (yyvsp[-2].number);
      (yyval.node) = validate_efun_call((yyvsp[-4].number),(yyvsp[-1].node));
      (yyval.node) = check_refs(num_refs - (yyvsp[-3].number), (yyvsp[-1].node), (yyval.node));
      num_refs = (yyvsp[-3].number);
    }
#line 6234 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 267: /* @20: %empty  */
#line 3375 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = context;
      (yyvsp[0].number) = num_refs;
      context |= ARG_LIST;
    }
#line 6244 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 268: /* function_call: L_NEW '(' @20 expr_list ')'  */
#line 3381 "src/compiler/internal/grammar.y"
    {
      ident_hash_elem_t *ihe;
      int f;

      context = (yyvsp[-2].number);
      ihe = lookup_ident("clone_object");

      if ((f = ihe->dn.simul_num) != -1) {
        (yyval.node) = (yyvsp[-1].node);
        (yyval.node)->kind = NODE_CALL_1;
        (yyval.node)->v.number = F_SIMUL_EFUN;
        (yyval.node)->l.number = f;
        (yyval.node)->type = simul_efun_call_type(f) & ~DECL_MODS;
      } else {
        (yyval.node) = validate_efun_call(lookup_predef("clone_object"), (yyvsp[-1].node));
#ifdef CAST_CALL_OTHERS
        (yyval.node)->type = TYPE_UNKNOWN;
#else
        (yyval.node)->type = TYPE_ANY;
#endif
      }
      (yyval.node) = check_refs(num_refs - (yyvsp[-3].number), (yyvsp[-1].node), (yyval.node));
      num_refs = (yyvsp[-3].number);
    }
#line 6273 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 269: /* function_call: L_NEW '(' L_CLASS L_DEFINED_NAME opt_class_init ')'  */
#line 3406 "src/compiler/internal/grammar.y"
    {
      parse_node_t *node;

      if ((yyvsp[-2].ihe)->dn.class_num == -1) {
        char buf[256];
        char *end = EndOf(buf);
        char *p;

        p = strput(buf, end, "Undefined class '");
        p = strput(p, end, (yyvsp[-2].ihe)->name);
        p = strput(p, end, "'");
        yyerror("%s", buf);
        CREATE_ERROR((yyval.node));
        node = (yyvsp[-1].node);
        while (node) {
          scratch_free((char *)node->l.expr);
          node = node->r.expr;
        }
      } else {
        int type = (yyvsp[-2].ihe)->dn.class_num | TYPE_MOD_CLASS;

        if ((node = (yyvsp[-1].node))) {
          CREATE_TWO_VALUES((yyval.node), type, 0, 0);
          (yyval.node)->l.expr = reorder_class_values((yyvsp[-2].ihe)->dn.class_num,
              node);
          CREATE_OPCODE_1((yyval.node)->r.expr, F_NEW_CLASS,
              type, (yyvsp[-2].ihe)->dn.class_num);

        } else {
          CREATE_OPCODE_1((yyval.node), F_NEW_EMPTY_CLASS,
              type, (yyvsp[-2].ihe)->dn.class_num);
        }
      }
    }
#line 6312 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 270: /* function_call: L_NEW '(' L_CLASS L_IDENTIFIER opt_class_init ')'  */
#line 3441 "src/compiler/internal/grammar.y"
    {
      parse_node_t *node;
      char buf[256];
      char *end = EndOf(buf);
      char *p;

      p = strput(buf, end, "Undefined class '");
      p = strput(p, end, (yyvsp[-2].string));
      p = strput(p, end, "'");
      yyerror("%s", buf);
      CREATE_ERROR((yyval.node));
      node = (yyvsp[-1].node);
      while (node) {
        scratch_free((char *)node->l.expr);
        node = node->r.expr;
      }
    }
#line 6334 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 271: /* @21: %empty  */
#line 3459 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = context;
      (yyvsp[0].number) = num_refs;
      context |= ARG_LIST;
    }
#line 6344 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 272: /* function_call: L_DEFINED_NAME '(' @21 expr_list ')'  */
#line 3465 "src/compiler/internal/grammar.y"
    {
      int f;
      int i;

      context = (yyvsp[-2].number);
      (yyval.node) = (yyvsp[-1].node);
      if ((f = (yyvsp[-4].ihe)->dn.function_num) != -1) {
        if (current_function_context)
          current_function_context->bindable = FP_NOT_BINDABLE;

        (yyval.node)->kind = NODE_CALL_1;
        (yyval.node)->v.number = F_CALL_FUNCTION_BY_ADDRESS;
        (yyval.node)->l.number = f;
        (yyval.node)->type = validate_function_call(f, (yyvsp[-1].node)->r.expr);
      } else if ((f=(yyvsp[-4].ihe)->dn.simul_num) != -1) {
        (yyval.node)->kind = NODE_CALL_1;
        (yyval.node)->v.number = F_SIMUL_EFUN;
        (yyval.node)->l.number = f;
        (yyval.node)->type = simul_efun_call_type(f) & ~DECL_MODS;
      } else if ((f=(yyvsp[-4].ihe)->dn.efun_num) != -1) {
        (yyval.node) = validate_efun_call(f, (yyvsp[-1].node));
      } else if ((i = (yyvsp[-4].ihe)->dn.local_num) != -1 && 
                 ((type_of_locals_ptr[i] & ~LOCAL_MODS) == TYPE_FUNCTION ||
                  (type_of_locals_ptr[i] & ~LOCAL_MODS) == TYPE_ANY ||
                  (type_of_locals_ptr[i] & ~LOCAL_MODS) == TYPE_UNKNOWN)) {
        /* Local variable that may hold a function pointer - generate evaluate() call */
        parse_node_t *expr;
        parse_node_t *func_node;
        int local_type = type_of_locals_ptr[i] & ~LOCAL_MODS;
        
        type_of_locals_ptr[i] &= ~LOCAL_MOD_UNUSED;
        
        /* Create node to load the function variable */
        if (type_of_locals_ptr[i] & LOCAL_MOD_REF)
          CREATE_OPCODE_1(func_node, F_REF, local_type, i & 0xff);
        else
          CREATE_OPCODE_1(func_node, F_LOCAL, local_type, i & 0xff);
        
        /* Generate evaluate(func_var, args...) */
        (yyval.node)->kind = NODE_EFUN;
        (yyval.node)->l.number = (yyval.node)->v.number + 1;
        (yyval.node)->v.number = predefs[evaluate_efun].token;
#ifdef CAST_CALL_OTHERS
        (yyval.node)->type = TYPE_UNKNOWN;
#else
        (yyval.node)->type = TYPE_ANY;
#endif
        expr = new_node_no_line();
        expr->type = 0;
        expr->v.expr = func_node;
        expr->r.expr = (yyval.node)->r.expr;
        (yyval.node)->r.expr = expr;
        
        if (current_function_context)
          current_function_context->num_locals++;
      } else if ((i = (yyvsp[-4].ihe)->dn.global_num) != -1 && 
                 ((VAR_TEMP(i)->type & ~DECL_MODS) == TYPE_FUNCTION ||
                  (VAR_TEMP(i)->type & ~DECL_MODS) == TYPE_ANY ||
                  (VAR_TEMP(i)->type & ~DECL_MODS) == TYPE_UNKNOWN)) {
        /* Global variable that may hold a function pointer - generate evaluate() call */
        parse_node_t *expr;
        parse_node_t *func_node;
        int global_type = VAR_TEMP(i)->type & ~DECL_MODS;
        
        if (current_function_context)
          current_function_context->bindable = FP_NOT_BINDABLE;
        
        /* Create node to load the function variable */
        CREATE_OPCODE_1(func_node, F_GLOBAL, global_type, i);
        
        if (VAR_TEMP(i)->type & DECL_HIDDEN) {
          char buf[256];
          char *end = EndOf(buf);
          char *p;

          p = strput(buf, end, "Illegal to use private variable '");
          p = strput(p, end, (yyvsp[-4].ihe)->name);
          p = strput(p, end, "'");
          yyerror("%s", buf);
        }
        
        /* Generate evaluate(func_var, args...) */
        (yyval.node)->kind = NODE_EFUN;
        (yyval.node)->l.number = (yyval.node)->v.number + 1;
        (yyval.node)->v.number = predefs[evaluate_efun].token;
#ifdef CAST_CALL_OTHERS
        (yyval.node)->type = TYPE_UNKNOWN;
#else
        (yyval.node)->type = TYPE_ANY;
#endif
        expr = new_node_no_line();
        expr->type = 0;
        expr->v.expr = func_node;
        expr->r.expr = (yyval.node)->r.expr;
        (yyval.node)->r.expr = expr;
      } else {
        /* This here is a really nasty case that only occurs with
         * exact_types off.  The user has done something gross like:
         *
         * func() { int f; f(); } // if f was prototyped we wouldn't
         * f() { }                // need this case
         */
        if (exact_types) {
          char buf[256];
          char *end = EndOf(buf);
          char *p;
          const char *n = (yyvsp[-4].ihe)->name;
          if (*n == ':') n++;
          p = strput(buf, end, "Undefined function ");
          p = strput(p, end, n);
          if (const char *package = missing_efun_package(n)) {
            p = strput(p, end, " (an efun of ");
            p = strput(p, end, package);
            p = strput(p, end, ", which this driver was not built with)");
          }
          yyerror("%s", buf);
        } else {
          /*
           * Don't complain, just grok it.
           */
          if (current_function_context)
            current_function_context->bindable = FP_NOT_BINDABLE;

          f = define_new_function((yyvsp[-4].ihe)->name, 0, 0, DECL_PUBLIC|FUNC_UNDEFINED, TYPE_ANY);
          (yyval.node)->kind = NODE_CALL_1;
          (yyval.node)->v.number = F_CALL_FUNCTION_BY_ADDRESS;
          (yyval.node)->l.number = f;
          (yyval.node)->type = TYPE_ANY; /* just a guess */
        }
      }
      (yyval.node) = check_refs(num_refs - (yyvsp[-3].number), (yyvsp[-1].node), (yyval.node));
      num_refs = (yyvsp[-3].number);
    }
#line 6482 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 273: /* @22: %empty  */
#line 3599 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = context;
      (yyvsp[0].number) = num_refs;
      context |= ARG_LIST;
    }
#line 6492 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 274: /* function_call: function_name '(' @22 expr_list ')'  */
#line 3605 "src/compiler/internal/grammar.y"
    {
      char *name = (yyvsp[-4].string);

      context = (yyvsp[-2].number);
      (yyval.node) = (yyvsp[-1].node);

      if (current_function_context)
        current_function_context->bindable = FP_NOT_BINDABLE;

      if (*name == ':') {
        int f;

        if ((f = arrange_call_inherited(name + 1, (yyval.node))) != -1)
          /* Can't do this; f may not be the correct function
             entry.  It might be overloaded.

             validate_function_call(f, $$->r.expr)
             */
          ;
      } else {
        /* The only way this can happen is if function_name
         * below made the function name. (directly or inherited.)
         * The lexer would return L_DEFINED_NAME otherwise.
         */
        int f;
        ident_hash_elem_t *ihe;

        f = (ihe = lookup_ident(name)) ? ihe->dn.function_num : -1;

        // Funciton is not yet defined. for exact_types case, we simply return error,
        // otherwise attempt to create a function, hoping later it will be defined by inherit.
        if (f == -1) {
          if (exact_types) {
            char buf[256];
            char *end = EndOf(buf);
            char *p;
            char *n = (yyvsp[-4].string);
            if (*n == ':') n++;
            p = strput(buf, end, "Undefined function ");
            p = strput(p, end, n);
            if (const char *package = missing_efun_package(n)) {
              yyerror("Undefined function %s (an efun of %s, which this driver was not built with)",
                      n, package);
            } else {
              yyerror("%s", buf);
            }
          } else {
            f = define_new_function(name, 0, 0, DECL_PUBLIC|FUNC_UNDEFINED, TYPE_ANY);
          }
        }

        if (f != -1) {
          (yyval.node)->kind = NODE_CALL_1;
          (yyval.node)->v.number = F_CALL_FUNCTION_BY_ADDRESS;
          (yyval.node)->l.number = f;
          if (FUNCTION_FLAGS(f) & FUNC_UNDEFINED) {
            (yyval.node)->type = TYPE_ANY;  /* Just a guess */
          } else {
            (yyval.node)->type = validate_function_call(f, (yyvsp[-1].node)->r.expr);
          }
        }
      }
      (yyval.node) = check_refs(num_refs - (yyvsp[-3].number), (yyvsp[-1].node), (yyval.node));
      num_refs = (yyvsp[-3].number);
      scratch_free(name);
    }
#line 6563 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 275: /* @23: %empty  */
#line 3672 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = context;
      (yyvsp[0].number) = num_refs;
      context |= ARG_LIST;
    }
#line 6573 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 276: /* function_call: expr4 '[' comma_expr ']' '(' @23 expr_list ')'  */
#line 3678 "src/compiler/internal/grammar.y"
    {
      parse_node_t *expr;
      parse_node_t *index_expr;

      context = (yyvsp[-2].number);
      (yyval.node) = (yyvsp[-1].node);

      /* Create the indexing expression */
      CREATE_BINARY_OP(index_expr, F_INDEX, 0, (yyvsp[-5].node), (yyvsp[-7].node));
      if (exact_types) {
        switch((yyvsp[-7].node)->type) {
          case TYPE_MAPPING:
          case TYPE_ANY:
            index_expr->type = TYPE_ANY;
            break;
          default:
            if ((yyvsp[-7].node)->type & TYPE_MOD_ARRAY) {
              index_expr->type = (yyvsp[-7].node)->type & ~TYPE_MOD_ARRAY;
            } else {
              index_expr->type = TYPE_ANY;
            }
            break;
        }
      } else {
        index_expr->type = TYPE_ANY;
      }

      /* Generate evaluate(indexed_expr, args...) */
      (yyval.node)->kind = NODE_EFUN;
      (yyval.node)->l.number = (yyval.node)->v.number + 1;
      (yyval.node)->v.number = predefs[evaluate_efun].token;
#ifdef CAST_CALL_OTHERS
      (yyval.node)->type = TYPE_UNKNOWN;
#else
      (yyval.node)->type = TYPE_ANY;
#endif
      expr = new_node_no_line();
      expr->type = 0;
      expr->v.expr = index_expr;
      expr->r.expr = (yyval.node)->r.expr;
      (yyval.node)->r.expr = expr;
      (yyval.node) = check_refs(num_refs - (yyvsp[-3].number), (yyvsp[-1].node), (yyval.node));
      num_refs = (yyvsp[-3].number);
    }
#line 6622 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 277: /* @24: %empty  */
#line 3723 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = context;
      (yyvsp[0].number) = num_refs;
      context |= ARG_LIST;
    }
#line 6632 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 278: /* function_call: expr4 L_ARROW identifier '(' @24 expr_list ')'  */
#line 3729 "src/compiler/internal/grammar.y"
    {
      ident_hash_elem_t *ihe;
      int f;
      parse_node_t *pn1, *pn2;

      (yyvsp[-1].node)->v.number += 2;

      pn1 = new_node_no_line();
      pn1->type = 0;
      pn1->v.expr = (yyvsp[-6].node);
      pn1->kind = (yyvsp[-1].node)->v.number;

      pn2 = new_node_no_line();
      pn2->type = 0;
      CREATE_STRING(pn2->v.expr, (yyvsp[-4].string));
      scratch_free((yyvsp[-4].string));

      /* insert the two nodes */
      pn2->r.expr = (yyvsp[-1].node)->r.expr;
      pn1->r.expr = pn2;
      (yyvsp[-1].node)->r.expr = pn1;

      if (!(yyvsp[-1].node)->l.expr) (yyvsp[-1].node)->l.expr = pn2;

      context = (yyvsp[-2].number);
      ihe = lookup_ident("call_other");

      if ((f = ihe->dn.simul_num) != -1) {
        (yyval.node) = (yyvsp[-1].node);
        (yyval.node)->kind = NODE_CALL_1;
        (yyval.node)->v.number = F_SIMUL_EFUN;
        (yyval.node)->l.number = f;
        (yyval.node)->type = simul_efun_call_type(f) & ~DECL_MODS;
      } else {
        (yyval.node) = validate_efun_call(arrow_efun, (yyvsp[-1].node));
#ifdef CAST_CALL_OTHERS
        (yyval.node)->type = TYPE_UNKNOWN;
#else
        (yyval.node)->type = TYPE_ANY;
#endif
      }
      (yyval.node) = check_refs(num_refs - (yyvsp[-3].number), (yyvsp[-1].node), (yyval.node));
      num_refs = (yyvsp[-3].number);
    }
#line 6681 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 279: /* @25: %empty  */
#line 3774 "src/compiler/internal/grammar.y"
    {
      (yyval.number) = context;
      (yyvsp[0].number) = num_refs;
      context |= ARG_LIST;
    }
#line 6691 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 280: /* function_call: '(' '*' comma_expr ')' '(' @25 expr_list ')'  */
#line 3780 "src/compiler/internal/grammar.y"
    {
      parse_node_t *expr;

      context = (yyvsp[-2].number);
      (yyval.node) = (yyvsp[-1].node);
      (yyval.node)->kind = NODE_EFUN;
      (yyval.node)->l.number = (yyval.node)->v.number + 1;
      (yyval.node)->v.number = predefs[evaluate_efun].token;
#ifdef CAST_CALL_OTHERS
      (yyval.node)->type = TYPE_UNKNOWN;
#else
      (yyval.node)->type = TYPE_ANY;
#endif
      expr = new_node_no_line();
      expr->type = 0;
      expr->v.expr = (yyvsp[-5].node);
      expr->r.expr = (yyval.node)->r.expr;
      (yyval.node)->r.expr = expr;
      (yyval.node) = check_refs(num_refs - (yyvsp[-3].number), (yyvsp[-1].node), (yyval.node));
      num_refs = (yyvsp[-3].number);
    }
#line 6717 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 281: /* efun_override: L_EFUN L_COLON_COLON identifier  */
#line 3805 "src/compiler/internal/grammar.y"
    {
      svalue_t *res;
      ident_hash_elem_t *ihe;

      (yyval.number) = (ihe = lookup_ident((yyvsp[0].string))) ? ihe->dn.efun_num : -1;
      if ((yyval.number) == -1) {
        yyerror("Unknown efun: %s", (yyvsp[0].string));
      } else {
        push_malloced_string(the_file_name(current_file));
        share_and_push_string((yyvsp[0].string));
        push_malloced_string(add_slash(main_file_name()));
        res = safe_apply_master_ob(APPLY_VALID_OVERRIDE, 3);
        if (!MASTER_APPROVED(res)) {
          yyerror("Invalid simulated efunction override");
          (yyval.number) = -1;
        }
      }
      scratch_free((yyvsp[0].string));
    }
#line 6741 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 282: /* efun_override: L_EFUN L_COLON_COLON L_NEW  */
#line 3825 "src/compiler/internal/grammar.y"
    {
      svalue_t *res;

      push_malloced_string(the_file_name(current_file));
      push_constant_string("new");
      push_malloced_string(add_slash(main_file_name()));
      res = safe_apply_master_ob(APPLY_VALID_OVERRIDE, 3);
      if (!MASTER_APPROVED(res)) {
        yyerror("Invalid simulated efunction override");
        (yyval.number) = -1;
      } else (yyval.number) = new_efun;
    }
#line 6758 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 284: /* function_name: L_COLON_COLON identifier  */
#line 3842 "src/compiler/internal/grammar.y"
    {
      int l = strlen((yyvsp[0].string)) + 1;
      char *p;
      /* here we be a bit cute.  we put a : on the front so we
       * don't have to strchr for it.  Here we do:
       * "name" -> ":::name"
       */
      (yyval.string) = scratch_realloc((yyvsp[0].string), l + 3);
      p = (yyval.string) + l;
      while (p--,l--)
        *(p+3) = *p;
      (yyval.string)[0] = ':';
      (yyval.string)[1] = ':';
      (yyval.string)[2] = ':';
    }
#line 6778 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 285: /* function_name: L_BASIC_TYPE L_COLON_COLON identifier  */
#line 3858 "src/compiler/internal/grammar.y"
    {
      int z, l = strlen((yyvsp[0].string)) + 1;
      char *p;
      /* <type> and "name" -> ":type::name" */
      z = strlen(compiler_type_names[(yyvsp[-2].number)]) + 3; /* length of :type:: */
      (yyval.string) = scratch_realloc((yyvsp[0].string), l + z);
      p = (yyval.string) + l;
      while (p--,l--)
        *(p+z) = *p;
      (yyval.string)[0] = ':';
      strncpy((yyval.string) + 1, compiler_type_names[(yyvsp[-2].number)], z - 3);
      (yyval.string)[z-2] = ':';
      (yyval.string)[z-1] = ':';
    }
#line 6797 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 286: /* function_name: identifier L_COLON_COLON identifier  */
#line 3873 "src/compiler/internal/grammar.y"
    {
      int l = strlen((yyvsp[-2].string));
      /* "ob" and "name" -> ":ob::name" */
      (yyval.string) = scratch_alloc(l + strlen((yyvsp[0].string)) + 4);
      *((yyval.string)) = ':';
      strcpy((yyval.string) + 1, (yyvsp[-2].string));
      strcpy((yyval.string) + l + 1, "::");
      strcpy((yyval.string) + l + 3, (yyvsp[0].string));
      scratch_free((yyvsp[-2].string));
      scratch_free((yyvsp[0].string));
    }
#line 6813 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 287: /* cond: L_IF '(' comma_expr ')' statement optional_else_part  */
#line 3888 "src/compiler/internal/grammar.y"
    {
      /* x != 0 -> x */
      if (IS_NODE((yyvsp[-3].node), NODE_BINARY_OP, F_NE)) {
        if (IS_NODE((yyvsp[-3].node)->r.expr, NODE_NUMBER, 0))
          (yyvsp[-3].node) = (yyvsp[-3].node)->l.expr;
        else if (IS_NODE((yyvsp[-3].node)->l.expr, NODE_NUMBER, 0))
          (yyvsp[-3].node) = (yyvsp[-3].node)->r.expr;
      }

      /* TODO: should optimize if (0), if (1) here.
       * Also generalize this.
       */

      if ((yyvsp[-1].node) == 0) {
        if ((yyvsp[0].node) == 0) {
          /* if (x) ; -> x; */
          (yyval.node) = pop_value((yyvsp[-3].node));
          break;
        } else {
          /* if (x) {} else y; -> if (!x) y; */
          parse_node_t *repl;

          CREATE_UNARY_OP(repl, F_NOT, TYPE_NUMBER, (yyvsp[-3].node));
          (yyvsp[-3].node) = repl;
          (yyvsp[-1].node) = (yyvsp[0].node);
          (yyvsp[0].node) = 0;
        }
      }
      CREATE_IF((yyval.node), (yyvsp[-3].node), (yyvsp[-1].node), (yyvsp[0].node));
    }
#line 6848 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 288: /* optional_else_part: %empty  */
#line 3922 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = 0;
    }
#line 6856 "src/compiler/internal/grammar.autogen.cc"
    break;

  case 289: /* optional_else_part: L_ELSE statement  */
#line 3926 "src/compiler/internal/grammar.y"
    {
      (yyval.node) = (yyvsp[0].node);
    }
#line 6864 "src/compiler/internal/grammar.autogen.cc"
    break;


#line 6868 "src/compiler/internal/grammar.autogen.cc"

        default: break;
      }
    if (yychar_backup != yychar)
      YY_LAC_DISCARD ("yychar change");
  }
  /* User semantic actions sometimes alter yychar, and that requires
     that yytoken be updated with the new translation.  We take the
     approach of translating immediately before every use of yytoken.
     One alternative is translating here after every semantic action,
     but that translation would be missed if the semantic action invokes
     YYABORT, YYACCEPT, or YYERROR immediately after altering yychar or
     if it invokes YYBACKUP.  In the case of YYABORT or YYACCEPT, an
     incorrect destructor might then be invoked immediately.  In the
     case of YYERROR or YYBACKUP, subsequent parser actions might lead
     to an incorrect destructor call or verbose syntax error message
     before the lookahead is translated.  */
  YY_SYMBOL_PRINT ("-> $$ =", YY_CAST (yysymbol_kind_t, yyr1[yyn]), &yyval, &yyloc);

  YYPOPSTACK (yylen);
  yylen = 0;

  *++yyvsp = yyval;

  /* Now 'shift' the result of the reduction.  Determine what state
     that goes to, based on the state we popped back to and the rule
     number reduced by.  */
  {
    const int yylhs = yyr1[yyn] - YYNTOKENS;
    const int yyi = yypgoto[yylhs] + *yyssp;
    yystate = (0 <= yyi && yyi <= YYLAST && yycheck[yyi] == *yyssp
               ? yytable[yyi]
               : yydefgoto[yylhs]);
  }

  goto yynewstate;


/*--------------------------------------.
| yyerrlab -- here on detecting error.  |
`--------------------------------------*/
yyerrlab:
  /* Make sure we have latest lookahead translation.  See comments at
     user semantic actions for why this is necessary.  */
  yytoken = yychar == YYEMPTY ? YYSYMBOL_YYEMPTY : YYTRANSLATE (yychar);
  /* If not already recovering from an error, report this error.  */
  if (!yyerrstatus)
    {
      ++yynerrs;
      {
        yypcontext_t yyctx
          = {yyssp, yyesa, &yyes, &yyes_capacity, yytoken};
        char const *yymsgp = YY_("syntax error");
        int yysyntax_error_status;
        if (yychar != YYEMPTY)
          YY_LAC_ESTABLISH;
        yysyntax_error_status = yysyntax_error (&yymsg_alloc, &yymsg, &yyctx);
        if (yysyntax_error_status == 0)
          yymsgp = yymsg;
        else if (yysyntax_error_status == -1)
          {
            if (yymsg != yymsgbuf)
              YYSTACK_FREE (yymsg);
            yymsg = YY_CAST (char *,
                             YYSTACK_ALLOC (YY_CAST (YYSIZE_T, yymsg_alloc)));
            if (yymsg)
              {
                yysyntax_error_status
                  = yysyntax_error (&yymsg_alloc, &yymsg, &yyctx);
                yymsgp = yymsg;
              }
            else
              {
                yymsg = yymsgbuf;
                yymsg_alloc = sizeof yymsgbuf;
                yysyntax_error_status = YYENOMEM;
              }
          }
        yyerror (yymsgp);
        if (yysyntax_error_status == YYENOMEM)
          YYNOMEM;
      }
    }

  if (yyerrstatus == 3)
    {
      /* If just tried and failed to reuse lookahead token after an
         error, discard it.  */

      if (yychar <= YYEOF)
        {
          /* Return failure if at end of input.  */
          if (yychar == YYEOF)
            YYABORT;
        }
      else
        {
          yydestruct ("Error: discarding",
                      yytoken, &yylval);
          yychar = YYEMPTY;
        }
    }

  /* Else will try to reuse lookahead token after shifting the error
     token.  */
  goto yyerrlab1;


/*---------------------------------------------------.
| yyerrorlab -- error raised explicitly by YYERROR.  |
`---------------------------------------------------*/
yyerrorlab:
  /* Pacify compilers when the user code never invokes YYERROR and the
     label yyerrorlab therefore never appears in user code.  */
  if (0)
    YYERROR;
  ++yynerrs;

  /* Do not reclaim the symbols of the rule whose action triggered
     this YYERROR.  */
  YYPOPSTACK (yylen);
  yylen = 0;
  YY_STACK_PRINT (yyss, yyssp);
  yystate = *yyssp;
  goto yyerrlab1;


/*-------------------------------------------------------------.
| yyerrlab1 -- common code for both syntax error and YYERROR.  |
`-------------------------------------------------------------*/
yyerrlab1:
  yyerrstatus = 3;      /* Each real token shifted decrements this.  */

  /* Pop stack until we find a state that shifts the error token.  */
  for (;;)
    {
      yyn = yypact[yystate];
      if (!yypact_value_is_default (yyn))
        {
          yyn += YYSYMBOL_YYerror;
          if (0 <= yyn && yyn <= YYLAST && yycheck[yyn] == YYSYMBOL_YYerror)
            {
              yyn = yytable[yyn];
              if (0 < yyn)
                break;
            }
        }

      /* Pop the current state because it cannot handle the error token.  */
      if (yyssp == yyss)
        YYABORT;


      yydestruct ("Error: popping",
                  YY_ACCESSING_SYMBOL (yystate), yyvsp);
      YYPOPSTACK (1);
      yystate = *yyssp;
      YY_STACK_PRINT (yyss, yyssp);
    }

  /* If the stack popping above didn't lose the initial context for the
     current lookahead token, the shift below will for sure.  */
  YY_LAC_DISCARD ("error recovery");

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END


  /* Shift the error token.  */
  YY_SYMBOL_PRINT ("Shifting", YY_ACCESSING_SYMBOL (yyn), yyvsp, yylsp);

  yystate = yyn;
  goto yynewstate;


/*-------------------------------------.
| yyacceptlab -- YYACCEPT comes here.  |
`-------------------------------------*/
yyacceptlab:
  yyresult = 0;
  goto yyreturnlab;


/*-----------------------------------.
| yyabortlab -- YYABORT comes here.  |
`-----------------------------------*/
yyabortlab:
  yyresult = 1;
  goto yyreturnlab;


/*-----------------------------------------------------------.
| yyexhaustedlab -- YYNOMEM (memory exhaustion) comes here.  |
`-----------------------------------------------------------*/
yyexhaustedlab:
  yyerror (YY_("memory exhausted"));
  yyresult = 2;
  goto yyreturnlab;


/*----------------------------------------------------------.
| yyreturnlab -- parsing is finished, clean up and return.  |
`----------------------------------------------------------*/
yyreturnlab:
  if (yychar != YYEMPTY)
    {
      /* Make sure we have latest lookahead translation.  See comments at
         user semantic actions for why this is necessary.  */
      yytoken = YYTRANSLATE (yychar);
      yydestruct ("Cleanup: discarding lookahead",
                  yytoken, &yylval);
    }
  /* Do not reclaim the symbols of the rule whose action triggered
     this YYABORT or YYACCEPT.  */
  YYPOPSTACK (yylen);
  YY_STACK_PRINT (yyss, yyssp);
  while (yyssp != yyss)
    {
      yydestruct ("Cleanup: popping",
                  YY_ACCESSING_SYMBOL (+*yyssp), yyvsp);
      YYPOPSTACK (1);
    }
#ifndef yyoverflow
  if (yyss != yyssa)
    YYSTACK_FREE (yyss);
#endif
  if (yyes != yyesa)
    YYSTACK_FREE (yyes);
  if (yymsg != yymsgbuf)
    YYSTACK_FREE (yymsg);
  return yyresult;
}

#line 3930 "src/compiler/internal/grammar.y"

