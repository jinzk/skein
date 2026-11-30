#ifndef SKEIN_MACROS_H
#define SKEIN_MACROS_H

/*
 * Restricted AST-level expansion for the first batch of built-in macros.
 * The parser calls this before typechecking; macros never produce a new AST
 * node kind and never introduce a runtime opcode.
 */
#include <string>

struct ast;

/* Resolve a default bare macro alias to its canonical std path.  Canonical
 * paths and unrelated names are returned unchanged. */
std::string default_macro_path(const std::string &name);

/* True when `name` is a canonical built-in macro path or one of its default
 * bare aliases. */
bool builtin_macro_is_defined(const char *name);

/* True when `name` denotes a built-in macro that consumes a postfix receiver. */
bool builtin_macro_is_postfix(const char *name);

/* `receiver` is non-NULL only for postfix calls.  Built-in macros opt in to
 * receiver binding through `builtin_macro_is_postfix`; all others reject it at
 * expansion time. */
struct ast *expand_builtin_macro(struct ast *receiver, struct ast *callee,
                                 struct ast *args, struct ast *block,
                                 int line, int column, bool is_generator);

#endif
