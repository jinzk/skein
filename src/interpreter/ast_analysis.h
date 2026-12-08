#ifndef SKEIN_AST_ANALYSIS_H
#define SKEIN_AST_ANALYSIS_H

#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

struct ast;

namespace skein {
namespace ast_analysis {

/* Read-only traversal for analysis passes.  `enter` may skip the current
 * node's children or stop the walk; `leave` runs after a node's children.
 * This is intentionally not used by the evaluator or bytecode compiler hot
 * paths. */
enum class AstWalkAction { Continue, SkipChildren, Stop };
using AstWalkEnter = std::function<AstWalkAction(const struct ast *)>;
using AstWalkLeave = std::function<void(const struct ast *)>;

void walk_ast(const struct ast *node, const AstWalkEnter &enter,
              const AstWalkLeave &leave = AstWalkLeave());

/* Flatten a pure name/member chain such as aa.bb.T into "aa.bb.T". */
bool ast_name_path(const struct ast *node, std::string &path);

/* True for top-level statements that primarily declare symbols/types.
 * Analysis-only modes keep evaluating these so imports, type definitions and
 * packages can populate the symbol and type tables. */
bool ast_is_declaration(const struct ast *node);
bool ast_is_external_import(const struct ast *node);

/* Collect names bound by a match/destructuring pattern. */
void collect_pattern_bindings(const struct ast *node,
                              std::vector<std::string> &names);

/* Collect every identifier referenced by an expression/statement tree. */
void collect_referenced_names(const struct ast *node,
                              std::unordered_set<std::string> &names);

} // namespace ast_analysis
} // namespace skein

#endif
