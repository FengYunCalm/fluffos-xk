/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison interface for Yacc-like parsers in C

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

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

#ifndef YY_YY_SRC_COMPILER_INTERNAL_GRAMMAR_AUTOGEN_H_INCLUDED
# define YY_YY_SRC_COMPILER_INTERNAL_GRAMMAR_AUTOGEN_H_INCLUDED
/* Debug traces.  */
#ifndef YYDEBUG
# define YYDEBUG 0
#endif
#if YYDEBUG
extern int yydebug;
#endif

/* Token kinds.  */
#ifndef YYTOKENTYPE
# define YYTOKENTYPE
  enum yytokentype
  {
    YYEMPTY = -2,
    YYEOF = 0,                     /* "end of file"  */
    YYerror = 256,                 /* error  */
    YYUNDEF = 257,                 /* "invalid token"  */
    L_STRING = 258,                /* L_STRING  */
    L_NUMBER = 259,                /* L_NUMBER  */
    L_REAL = 260,                  /* L_REAL  */
    L_TEMPLATE_HEAD = 261,         /* L_TEMPLATE_HEAD  */
    L_TEMPLATE_MIDDLE = 262,       /* L_TEMPLATE_MIDDLE  */
    L_TEMPLATE_TAIL = 263,         /* L_TEMPLATE_TAIL  */
    L_BASIC_TYPE = 264,            /* L_BASIC_TYPE  */
    L_TYPE_MODIFIER = 265,         /* L_TYPE_MODIFIER  */
    L_DEFINED_NAME = 266,          /* L_DEFINED_NAME  */
    L_IDENTIFIER = 267,            /* L_IDENTIFIER  */
    L_EFUN = 268,                  /* L_EFUN  */
    L_INC = 269,                   /* L_INC  */
    L_DEC = 270,                   /* L_DEC  */
    L_ASSIGN = 271,                /* L_ASSIGN  */
    L_LAND = 272,                  /* L_LAND  */
    L_LOR = 273,                   /* L_LOR  */
    L_QUESTION_QUESTION = 274,     /* L_QUESTION_QUESTION  */
    L_LSH = 275,                   /* L_LSH  */
    L_RSH = 276,                   /* L_RSH  */
    L_ORDER = 277,                 /* L_ORDER  */
    L_NOT = 278,                   /* L_NOT  */
    L_IF = 279,                    /* L_IF  */
    L_ELSE = 280,                  /* L_ELSE  */
    L_SWITCH = 281,                /* L_SWITCH  */
    L_CASE = 282,                  /* L_CASE  */
    L_DEFAULT = 283,               /* L_DEFAULT  */
    L_RANGE = 284,                 /* L_RANGE  */
    L_DOT_DOT_DOT = 285,           /* L_DOT_DOT_DOT  */
    L_WHILE = 286,                 /* L_WHILE  */
    L_DO = 287,                    /* L_DO  */
    L_FOR = 288,                   /* L_FOR  */
    L_FOREACH = 289,               /* L_FOREACH  */
    L_IN = 290,                    /* L_IN  */
    L_BREAK = 291,                 /* L_BREAK  */
    L_CONTINUE = 292,              /* L_CONTINUE  */
    L_RETURN = 293,                /* L_RETURN  */
    L_ARROW = 294,                 /* L_ARROW  */
    L_DOT = 295,                   /* L_DOT  */
    L_INHERIT = 296,               /* L_INHERIT  */
    L_COLON_COLON = 297,           /* L_COLON_COLON  */
    L_OPTIONAL_DOT = 298,          /* L_OPTIONAL_DOT  */
    L_DOT_OPTIONAL = 299,          /* L_DOT_OPTIONAL  */
    L_ARRAY_OPEN = 300,            /* L_ARRAY_OPEN  */
    L_MAPPING_OPEN = 301,          /* L_MAPPING_OPEN  */
    L_FUNCTION_OPEN = 302,         /* L_FUNCTION_OPEN  */
    L_NEW_FUNCTION_OPEN = 303,     /* L_NEW_FUNCTION_OPEN  */
    L_SSCANF = 304,                /* L_SSCANF  */
    L_CATCH = 305,                 /* L_CATCH  */
    L_ACATCH = 306,                /* L_ACATCH  */
    L_AWAIT = 307,                 /* L_AWAIT  */
    L_ARRAY = 308,                 /* L_ARRAY  */
    L_PROMISE = 309,               /* L_PROMISE  */
    L_REF = 310,                   /* L_REF  */
    L_PARSE_COMMAND = 311,         /* L_PARSE_COMMAND  */
    L_TIME_EXPRESSION = 312,       /* L_TIME_EXPRESSION  */
    L_CLASS = 313,                 /* L_CLASS  */
    L_NEW = 314,                   /* L_NEW  */
    L_PARAMETER = 315,             /* L_PARAMETER  */
    L_TREE = 316,                  /* L_TREE  */
    L_PREPROCESSOR_COMMAND = 317,  /* L_PREPROCESSOR_COMMAND  */
    LOWER_THAN_ELSE = 318,         /* LOWER_THAN_ELSE  */
    L_EQ = 319,                    /* L_EQ  */
    L_NE = 320                     /* L_NE  */
  };
  typedef enum yytokentype yytoken_kind_t;
#endif

/* Value type.  */
#if ! defined YYSTYPE && ! defined YYSTYPE_IS_DECLARED
union YYSTYPE
{
#line 156 "src/compiler/internal/grammar.y"

  LPC_INT number; /* 8 */
  LPC_FLOAT real; /* 8 */
  char *string;
  struct argument_t argument;
  ident_hash_elem_t *ihe;
  parse_node_t *node;
  function_context_t *contextp;
  struct {
    parse_node_t *node;
    char num;
  } decl; /* 9 */
  struct {
    uint8_t num_local;
    uint8_t max_num_locals;
    uint16_t context;
    LPC_INT save_current_type;
    uint16_t save_exact_types;
  } func_block; /* 8 */

#line 150 "src/compiler/internal/grammar.autogen.h"

};
typedef union YYSTYPE YYSTYPE;
# define YYSTYPE_IS_TRIVIAL 1
# define YYSTYPE_IS_DECLARED 1
#endif


extern YYSTYPE yylval;


int yyparse (void);


#endif /* !YY_YY_SRC_COMPILER_INTERNAL_GRAMMAR_AUTOGEN_H_INCLUDED  */
