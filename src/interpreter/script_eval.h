#ifndef SKEIN_SCRIPT_EVAL_H
#define SKEIN_SCRIPT_EVAL_H

#include <string>

struct value_t;

struct script_eval_options {
    std::string source_name = "<eval>";
    std::string package_name = "eval";
    std::string module_name = "eval";
    std::string base_dir;
    bool isolated_scope = true;
    bool typecheck = true;
    /* Capture structured diagnostics for parse failures and fill `error`.
     * Intended for embedding hosts that do not print diagnostics. */
    bool collect_diagnostics = false;
};

/* Parse and evaluate one script source in the current VM.  On success `result`
 * owns the last top-level expression value (or null).  On failure it is null
 * and `error` describes the failure. */
bool script_eval(const std::string &source,
                 const script_eval_options &options,
                 struct value_t *&result, std::string &error);

#endif
