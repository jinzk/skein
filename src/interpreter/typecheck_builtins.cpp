#include "typecheck_builtins.h"

#include "ast.h"
#include "builtin_ids.h"
#include "typecheck_types.h"

#include <cstdio>
#include <initializer_list>

namespace skein {
namespace typecheck {
namespace detail {

namespace {

const TypeNode *container_type(const TypeNode *type,
                               enum type_constraint_kind kind,
                               std::size_t arity) {
    if (type && type->kind == kind)
        return type;
    std::vector<const TypeNode *> args(arity, type_any());
    return type_container(kind, args);
}

const TypeNode *expected_element(const TypeNode *expected,
                                 enum type_constraint_kind kind,
                                 std::size_t index) {
    if (expected && expected->kind == kind &&
        index < expected->args.size())
        return expected->args[index];
    return type_any();
}

} // namespace

bool check_builtin(BuiltinContext &context, const std::string &path,
               const std::vector<struct ast *> &args,
               const TypeNode *expected, Env &env,
               const TypeNode *&result) {
    auto arg_type = [&](std::size_t i) -> const TypeNode * {
        return i < args.size() ? context.infer(args[i], env) : type_any();
    };
    auto check_arg = [&](std::size_t i, const TypeNode *type,
                         bool force) -> bool {
        return i >= args.size() ||
               context.check_expr(args[i], type, env, false, force);
    };
    /* Handles often arrive through dict envelopes or untyped values.  Keep
     * those gradual paths warning-free while still rejecting known bad types. */
    auto check_gradual_arg = [&](std::size_t i,
                                 const TypeNode *type) -> bool {
        if (i >= args.size())
            return true;
        if (type_is_any(arg_type(i)))
            return true;
        return context.check_expr(args[i], type, env, false, false);
    };
    auto function_type = [](std::initializer_list<const TypeNode *> params,
                            const TypeNode *return_type) {
        std::vector<const TypeNode *> types(params);
        types.push_back(return_type);
        return type_container(TYPE_CALLABLE, types);
    };
    auto require_kind = [&](std::size_t i,
                            enum type_constraint_kind kind) -> bool {
        if (i >= args.size())
            return true;
        const TypeNode *actual = context.infer(args[i], env);
        if (actual->kind == TYPE_ANY || actual->kind == kind)
            return true;
        const TypeNode *wanted = type_builtin(kind);
        char message[256];
        std::snprintf(message, sizeof(message), "expected %s, got %s",
                      type_display(wanted), type_display(actual));
        context.report_error(args[i]->line, args[i]->column, message);
        return false;
    };
    auto require_key_contract = [&](const TypeNode *type, std::size_t arg,
                                    const char *what) -> bool {
        if (key_contract(type) != KeyContract::No)
            return true;
        std::string message = std::string(what) + " type " +
                              type_display(type) +
                              " is not hashable; remove mutable fields or "
                              "implement std.dict_key.DictHashable";
        struct ast *where = arg < args.size()
                                ? args[arg]
                                : (args.empty() ? nullptr : args.back());
        context.report_error(where ? where->line : 0,
                             where ? where->column : 0, message.c_str());
        return false;
    };
    auto pair_parts = [](const TypeNode *element, const TypeNode *&key,
                         const TypeNode *&value) -> bool {
        if (!element || element->args.empty())
            return false;
        if (element->kind != TYPE_PAIR && element->kind != TYPE_LIST &&
            element->kind != TYPE_TUPLE)
            return false;
        /* A list type records only its joined element type, so a two-item
         * list literal appears as list[T].  Accept it as a potential pair and
         * let the runtime builtin validate the actual length. */
        key = element->args[0];
        value = element->args.size() > 1 ? element->args[1] : key;
        return true;
    };
    auto check_arity = [&](std::size_t min_args, std::size_t max_args) {
        if (args.size() >= min_args && args.size() <= max_args)
            return true;
        char message[160];
        if (min_args == max_args) {
            std::snprintf(message, sizeof(message),
                          "expected %zu argument(s), got %zu", min_args,
                          args.size());
        } else {
            std::snprintf(message, sizeof(message),
                          "expected %zu to %zu argument(s), got %zu",
                          min_args, max_args, args.size());
        }
        struct ast *where = args.empty() ? nullptr : args.back();
        context.report_error(where ? where->line : 0,
                             where ? where->column : 0, message);
        return false;
    };

    const TypeNode *endpoint_type = type_builtin(TYPE_ENDPOINT);
    const TypeNode *thread_type = type_builtin(TYPE_THREAD);
    const TypeNode *thread_message_type = type_builtin(TYPE_THREAD_MESSAGE);
    const TypeNode *thread_pool_type = type_builtin(TYPE_THREAD_POOL);
    const TypeNode *worker_pool_type = type_builtin(TYPE_WORKER_POOL);
    const TypeNode *worker_job_type = type_builtin(TYPE_WORKER_JOB);
    const TypeNode *process_type = type_builtin(TYPE_PROCESS);
    const TypeNode *process_io_type = type_builtin(TYPE_PROCESS_IO);
    const TypeNode *process_handle_type = type_builtin(TYPE_PROCESS_HANDLE);
    const TypeNode *dict_any = type_container(
        TYPE_DICT, {type_builtin(TYPE_STRING), type_any()});
    const TypeNode *any_list = type_container(TYPE_LIST, {type_any()});
    const TypeNode *int_list = type_container(TYPE_LIST,
                                              {type_builtin(TYPE_INT)});
    const TypeNode *process_target = type_container(
        TYPE_UNION, {process_handle_type, dict_any});
    const TypeNode *process_query_target = type_container(
        TYPE_UNION, {process_target, type_builtin(TYPE_INT)});
    const TypeNode *endpoint_pair = type_container(
        TYPE_PAIR, {endpoint_type, endpoint_type});
    const TypeNode *endpoint_list = type_container(TYPE_LIST, {endpoint_type});

    if (path == "std.thread.Message.from") {
        if (!check_arity(1, 2) || !check_arg(1, dict_any, false))
            return true;
        result = thread_message_type;
        return true;
    }
    if (path == "std.thread.Channel") {
        if (!check_arity(1, 1) ||
            !check_arg(0, type_builtin(TYPE_INT), false))
            return true;
        result = endpoint_pair;
        return true;
    }
    if (path == "std.thread.Channel.unbounded") {
        if (!check_arity(0, 0))
            return true;
        result = endpoint_pair;
        return true;
    }
    if (path == "std.thread.pool") {
        if (!check_arity(2, 3) ||
            !check_arg(0, type_builtin(TYPE_INT), false) ||
            !check_arg(1, type_builtin(TYPE_STRING), false) ||
            !check_arg(2, dict_any, false))
            return true;
        result = thread_pool_type;
        return true;
    }
    if (path == "std.thread.spawn_script" ||
        path == "std.thread.spawn_source") {
        if (!check_arity(2, 3) ||
            !check_arg(0, type_builtin(TYPE_STRING), false) ||
            !check_arg(1, thread_message_type, false) ||
            !check_arg(2, dict_any, false))
            return true;
        result = thread_type;
        return true;
    }
    if (path == "std.thread.spawn_function") {
        if (!check_arity(2, 2) ||
            !check_arg(1, thread_message_type, false))
            return true;
        result = thread_type;
        return true;
    }
    if (path == "std.thread.spawn_entry") {
        if (!check_arity(2, 2) ||
            !check_arg(0, type_builtin(TYPE_BYTES), false) ||
            !check_arg(1, thread_message_type, false))
            return true;
        result = thread_type;
        return true;
    }
    if (path == "std.thread.select") {
        if (!check_arity(1, 2) || !check_arg(0, endpoint_list, false) ||
            !check_arg(1, type_builtin(TYPE_INT), false))
            return true;
        result = dict_any;
        return true;
    }
    if (path == "std.thread.try_broadcast" ||
        path == "std.thread.broadcast") {
        if (!check_arity(2, 2) || !check_arg(0, endpoint_list, false) ||
            !check_arg(1, thread_message_type, false))
            return true;
        result = path == "std.thread.try_broadcast"
                     ? dict_any
                     : type_builtin(TYPE_NULL);
        return true;
    }
    if (path == "std.thread.debug_counts") {
        if (!check_arity(0, 0))
            return true;
        result = dict_any;
        return true;
    }
    if (path == "std.sys.capabilities") {
        if (!check_arity(0, 0))
            return true;
        result = dict_any;
        return true;
    }
    if (path == "std.thread.collect") {
        if (!check_arity(0, 0))
            return true;
        result = type_builtin(TYPE_NULL);
        return true;
    }
    if (path == "std.worker.pool") {
        if (!check_arity(2, 3) ||
            !check_arg(0, type_builtin(TYPE_INT), false) ||
            !check_arg(1, type_builtin(TYPE_STRING), false) ||
            !check_arg(2, dict_any, false))
            return true;
        result = worker_pool_type;
        return true;
    }
    if (path == "std.worker.submit") {
        if (!check_arity(3, 3) ||
            !check_arg(0, worker_pool_type, false) ||
            !check_arg(1, type_builtin(TYPE_STRING), false) ||
            !check_arg(2, any_list, false))
            return true;
        result = worker_job_type;
        return true;
    }
    if (path == "std.worker.submit_bytes") {
        if (!check_arity(4, 4) ||
            !check_arg(0, worker_pool_type, false) ||
            !check_arg(1, type_builtin(TYPE_STRING), false) ||
            !check_arg(2, any_list, false) ||
            !check_arg(3, type_builtin(TYPE_BYTES), false))
            return true;
        result = worker_job_type;
        return true;
    }
    if (path == "std.worker.call" || path == "std.worker.map") {
        if (!check_arity(3, 4) ||
            !check_arg(0, worker_pool_type, false) ||
            !check_arg(1, type_builtin(TYPE_STRING), false) ||
            !check_arg(2, any_list, false) ||
            !check_arg(3, type_builtin(TYPE_INT), false))
            return true;
        result = path == "std.worker.map" ? any_list : type_any();
        return true;
    }
    if (path == "std.worker.call_bytes") {
        if (!check_arity(4, 5) ||
            !check_arg(0, worker_pool_type, false) ||
            !check_arg(1, type_builtin(TYPE_STRING), false) ||
            !check_arg(2, any_list, false) ||
            !check_arg(3, type_builtin(TYPE_BYTES), false) ||
            !check_arg(4, type_builtin(TYPE_INT), false))
            return true;
        result = type_any();
        return true;
    }
    if (path == "std.worker.wait") {
        if (!check_arity(1, 2) ||
            !check_arg(0, worker_job_type, false) ||
            !check_arg(1, type_builtin(TYPE_INT), false))
            return true;
        result = type_any();
        return true;
    }
    if (path == "std.worker.shutdown") {
        if (!check_arity(1, 1) || !check_arg(0, worker_pool_type, false))
            return true;
        result = type_builtin(TYPE_NULL);
        return true;
    }
    if (path == "std.worker.stats") {
        if (!check_arity(1, 1) || !check_arg(0, worker_pool_type, false))
            return true;
        result = dict_any;
        return true;
    }
    if (path == "std.process.command") {
        if (!check_arity(1, 2) ||
            !check_arg(0, type_builtin(TYPE_STRING), false) ||
            !check_arg(1, dict_any, false))
            return true;
        result = type_builtin(TYPE_STRING);
        return true;
    }
    if (path == "std.process.command_status") {
        if (!check_arity(1, 2) ||
            !check_arg(0, type_builtin(TYPE_STRING), false) ||
            !check_arg(1, dict_any, false))
            return true;
        result = type_builtin(TYPE_INT);
        return true;
    }
    if (path == "std.process.run_command") {
        if (!check_arity(1, 2) ||
            !check_arg(0, type_builtin(TYPE_STRING), false) ||
            !check_arg(1, dict_any, false))
            return true;
        result = dict_any;
        return true;
    }
    if (path == "std.process.spawn_command" ||
        path == "std.process.spawn_pipe") {
        if (!check_arity(1, 2) ||
            !check_arg(0, type_builtin(TYPE_STRING), false) ||
            !check_arg(1, dict_any, false))
            return true;
        result = dict_any;
        return true;
    }
    if (path == "std.process.io") {
        if (!check_arity(1, 1) || !check_arg(0, dict_any, false))
            return true;
        result = process_io_type;
        return true;
    }
    if (path == "std.process.spawn_entry" ||
        path == "std.process.run_entry") {
        if (!check_arity(2, 3) ||
            !check_arg(0, type_builtin(TYPE_BYTES), false) ||
            !check_gradual_arg(1, thread_message_type) ||
            !check_arg(2, dict_any, false))
            return true;
        result = path == "std.process.spawn_entry" ? process_type : type_any();
        return true;
    }
    if (path == "std.process.spawn_function" ||
        path == "std.process.run_function") {
        if (!check_arity(2, 3) || !check_arg(1, thread_message_type, false) ||
            !check_arg(2, dict_any, false))
            return true;
        result = path == "std.process.spawn_function" ? process_type
                                                      : type_any();
        return true;
    }
    if (path == "std.process.result") {
        if (!check_arity(1, 2) ||
            !check_gradual_arg(0, process_target) ||
            !check_arg(1, type_builtin(TYPE_INT), false))
            return true;
        result = type_any();
        return true;
    }
    if (path == "std.process.wait") {
        if (!check_arity(1, 3) ||
            !check_gradual_arg(0, process_target) ||
            !check_arg(1, type_builtin(TYPE_INT), false) ||
            !check_arg(2, dict_any, false))
            return true;
        result = type_builtin(TYPE_INT);
        return true;
    }
    if (path == "std.process.kill") {
        if (!check_arity(1, 2) ||
            !check_gradual_arg(0, process_target) ||
            !check_arg(1, type_builtin(TYPE_INT), false))
            return true;
        result = type_builtin(TYPE_NULL);
        return true;
    }
    if (path == "std.process.close") {
        if (!check_arity(1, 1) ||
            !check_gradual_arg(0, process_target))
            return true;
        result = type_builtin(TYPE_NULL);
        return true;
    }
    if (path == "std.process.pid") {
        if (!check_arity(1, 1) ||
            !check_gradual_arg(0, process_target))
            return true;
        result = type_builtin(TYPE_INT);
        return true;
    }
    if (path == "std.process.rss" || path == "std.process.tree_rss") {
        if (!check_arity(1, 1) ||
            !check_gradual_arg(0, process_query_target))
            return true;
        result = type_builtin(TYPE_INT);
        return true;
    }
    if (path == "std.process.children") {
        if (!check_arity(1, 1) ||
            !check_gradual_arg(0, process_query_target))
            return true;
        result = int_list;
        return true;
    }
    if (path == "std.entry.encode") {
        if (!check_arity(1, 1))
            return true;
        result = type_builtin(TYPE_BYTES);
        return true;
    }

    if (path == "std.io.write_all") {
        /* Only reject handles whose static type is known not to be a
         * stream; gradual `any` values stay compatible with existing code. */
        const TypeNode *stream = type_builtin(TYPE_STREAM);
        const TypeNode *actual =
            args.empty() ? type_any() : context.infer(args[0], env);
        if (!type_is_any(actual) &&
            match_type(actual, stream) == MatchResult::Mismatch) {
            char message[256];
            std::snprintf(message, sizeof(message), "expected %s, got %s",
                          type_display(stream), type_display(actual));
            context.report_error(args[0]->line, args[0]->column, message);
        }
        result = type_builtin(TYPE_INT);
        return true;
    }

    if (path == "std.generator.next" ||
        path == "std.generator.done" ||
        path == "std.generator.close") {
        const TypeNode *actual =
            args.empty() ? type_any() : context.infer(args[0], env);
        if (actual->kind == TYPE_GENERATOR) {
            const TypeNode *element = type_element(actual, 0);
            if (path == "std.generator.next") {
                if (args.size() > 1) {
                    const TypeNode *send = type_element(actual, 1);
                    if (!type_is_any(send) &&
                        !context.check_expr(args[1], send, env, false,
                                            true))
                        return true;
                }
                result = type_container(
                    TYPE_DICT, {type_builtin(TYPE_STRING), element});
            } else {
                result = type_builtin(TYPE_BOOL);
            }
        } else if (!type_is_any(actual) && actual->kind != TYPE_NULL) {
            char message[256];
            std::snprintf(message, sizeof(message),
                          "expected generator, got %s",
                          type_display(actual));
            context.report_error(args.empty() ? 0 : args[0]->line,
                                 args.empty() ? 0 : args[0]->column, message);
            result = type_any();
        } else {
            /* Keep unknown generator values gradual. */
            result = type_any();
        }
        return true;
    }

    if (path == "std.string.length" || path == "std.bytes.length") {
        if (!require_kind(
                0, path == "std.string.length" ? TYPE_STRING : TYPE_BYTES))
            return true;
        result = type_builtin(TYPE_INT);
        return true;
    }

    if (path == "std.iter.take" || path == "std.iter.drop") {
        if (!check_arity(2, 2) ||
            !check_arg(1, type_builtin(TYPE_INT), false))
            return true;
        const TypeNode *element = context.infer_iterable_element(
            args[0], false, env);
        result = type_container(TYPE_GENERATOR, {element, type_any()});
        return true;
    }

    if (path == "std.iter.enumerate") {
        if (!check_arity(1, 1))
            return true;
        const TypeNode *element = context.infer_iterable_element(
            args[0], false, env);
        result = type_container(
            TYPE_GENERATOR,
            {type_container(TYPE_PAIR,
                            {type_builtin(TYPE_INT), element}),
             type_any()});
        return true;
    }

    if (path == "std.iter.collect") {
        if (!check_arity(1, 1))
            return true;
        const TypeNode *element =
            context.infer_iterable_element(args[0], false, env);
        result = type_container(TYPE_LIST, {element});
        return true;
    }

    if (path == "std.iter.for_each") {
        if (!check_arity(2, 2))
            return true;
        const TypeNode *callback = context.infer(args[1], env);
        if (!type_is_any(callback) && callback->kind != TYPE_FUNCTION &&
            callback->kind != TYPE_BUILTIN &&
            callback->kind != TYPE_CALLABLE &&
            callback->kind != TYPE_NAMED) {
            char message[256];
            std::snprintf(message, sizeof(message),
                          "std.iter.for_each expects a callable, got %s",
                          type_display(callback));
            context.report_error(args[1]->line, args[1]->column, message);
            return true;
        }
        result = type_builtin(TYPE_NULL);
        return true;
    }

    if (path == "std.iter.elements") {
        const TypeNode *element = type_any();
        if (!args.empty())
            element = context.infer_iterable_element(args[0], false, env);
        result = type_container(TYPE_GENERATOR, {element, type_any()});
        return true;
    }

    if (path == "std.iter.keys" || path == "std.iter.values" ||
        path == "std.iter.items") {
        if (!require_kind(0, TYPE_DICT))
            return true;
        const TypeNode *iterable =
            args.empty() ? type_any() : context.infer(args[0], env);
        const TypeNode *key = type_any();
        const TypeNode *value = type_any();
        if (iterable && iterable->kind == TYPE_DICT) {
            if (iterable->args.size() > 0)
                key = iterable->args[0];
            if (iterable->args.size() > 1)
                value = iterable->args[1];
        }
        const TypeNode *element =
            path == "std.iter.keys"
                ? key
                : (path == "std.iter.values"
                       ? value
                       : type_container(TYPE_PAIR, {key, value}));
        result = type_container(TYPE_GENERATOR, {element, type_any()});
        return true;
    }

    if (path == "std.iter.map" || path == "std.iter.filter") {
        if (!check_arity(2, 2))
            return true;
        bool is_map = path == "std.iter.map";
        const TypeNode *element = type_any();
        if (!args.empty())
            element = context.infer_iterable_element(args[0], false, env);
        const TypeNode *mapped = element;
        if (args.size() > 1) {
            struct ast *mapper = args[1];
            const TypeNode *expected = function_type(
                {element}, is_map ? type_any() : type_builtin(TYPE_BOOL));
            if (!context.check_expr(mapper, expected, env, false, false))
                return true;
            if (is_map) {
                if (mapper->nodetype == 'Z') {
                    mapped = context.infer_lambda_result(mapper, element,
                                                         env);
                } else {
                    const TypeNode *mapper_type =
                        context.infer(mapper, env);
                    if (type_is_function_signature(mapper_type)) {
                        mapped = type_function_result(mapper_type);
                    } else if (mapper->nodetype == 'N') {
                        const char *mapper_name =
                            ((struct symref *)mapper)->name;
                        mapped = context.named_function_result(
                            mapper_name ? mapper_name : "");
                    }
                }
            }
        }
        result = type_container(TYPE_GENERATOR, {mapped, type_any()});
        return true;
    }

    if (path == "std.heap.new") {
        if (!check_arity(1, 1))
            return true;
        const TypeNode *less = function_type(
            {type_any(), type_any()}, type_builtin(TYPE_BOOL));
        if (!type_is_any(arg_type(0)) && !check_arg(0, less, false))
            return true;
        result = expected && expected->kind == TYPE_HEAP
                     ? expected
                     : type_container(TYPE_HEAP, {type_any()});
        return true;
    }

    if (path == "std.set.new" || path == "std.deque.new") {
        enum type_constraint_kind kind =
            path == "std.set.new" ? TYPE_SET : TYPE_DEQUE;
        if (expected && expected->kind == kind) {
            result = expected;
        } else {
            result = type_container(kind, {type_any()});
        }
        return true;
    }

    if (path == "std.list.new") {
        if (args.size() > 1) {
            context.report_error(args[1]->line, args[1]->column,
                                 "std.list.new expects 0 or 1 arguments");
            result = type_any();
            return true;
        }
        const TypeNode *wanted = expected_element(expected, TYPE_LIST, 0);
        const TypeNode *element = type_any();
        if (args.size() == 1) {
            const TypeNode *source = context.infer(args[0], env);
            element = source && source->kind == TYPE_DICT
                          ? expected_element(source, TYPE_DICT, 0)
                          : context.infer_iterable_element(args[0], false,
                                                           env);
            if (!element)
                element = type_any();
            if (wanted->kind != TYPE_ANY) {
                if (!check_arg(0, type_container(TYPE_LIST, {wanted}), false))
                    return true;
                element = wanted;
            }
        }
        result = type_container(TYPE_LIST, {element});
        return true;
    }

    if (path == "std.dict.new") {
        if (args.size() > 1) {
            context.report_error(args[1]->line, args[1]->column,
                                 "std.dict.new expects 0 or 1 arguments");
            result = type_any();
            return true;
        }
        const TypeNode *wanted_key = expected_element(expected, TYPE_DICT, 0);
        const TypeNode *wanted_value =
            expected_element(expected, TYPE_DICT, 1);
        const TypeNode *key = type_any();
        const TypeNode *value = type_any();
        if (args.size() == 1) {
            const TypeNode *source = context.infer(args[0], env);
            if (source && source->kind == TYPE_DICT) {
                key = expected_element(source, TYPE_DICT, 0);
                value = expected_element(source, TYPE_DICT, 1);
            } else if (!pair_parts(context.infer_iterable_element(
                                       args[0], false, env),
                                   key, value)) {
                const TypeNode *element =
                    context.infer_iterable_element(args[0], false, env);
                char message[256];
                std::snprintf(message, sizeof(message),
                              "std.dict.new expects an iterable of pairs, "
                              "got %s",
                              type_display(element));
                context.report_error(args[0]->line, args[0]->column, message);
                result = type_any();
                return true;
            }
            if (wanted_key->kind != TYPE_ANY || wanted_value->kind != TYPE_ANY) {
                if (!check_arg(0, type_container(TYPE_DICT,
                                                 {wanted_key, wanted_value}),
                               false))
                    return true;
                key = wanted_key;
                value = wanted_value;
            }
        }
        if (!require_key_contract(key, 0, "std.dict.new key"))
            return true;
        result = type_container(TYPE_DICT, {key, value});
        return true;
    }

    if (path.starts_with("std.list.")) {
        std::string name = path.substr(9);
        if (!require_kind(0, TYPE_LIST))
            return true;
        const TypeNode *list_type = container_type(arg_type(0),
                                                   TYPE_LIST, 1);
        const TypeNode *input_element =
            list_type->args.empty() ? type_any() : list_type->args[0];
        const TypeNode *element =
            expected_element(expected, TYPE_LIST, 0);
        if (element->kind == TYPE_ANY)
            element = input_element;
        /* map/zip input element types are independent from result types. */
        if (name == "map" || name == "zip")
            element = input_element;
        const TypeNode *target_list =
            type_container(TYPE_LIST, {element});
        if (!check_arg(0, target_list, false))
            return true;

        if (name == "length") {
            result = type_builtin(TYPE_INT);
            return true;
        }
        if (name == "iter") {
            result = type_container(TYPE_GENERATOR,
                                    {input_element, type_any()});
            return true;
        }
        if (name == "append") {
            if (!check_arg(1, element, true))
                return true;
            result = target_list;
            return true;
        }
        if (name == "slice") {
            if (!check_arg(1, type_builtin(TYPE_INT), false) ||
                !check_arg(2, type_builtin(TYPE_INT), false))
                return true;
            result = target_list;
            return true;
        }
        if (name == "contains" || name == "index") {
            if (!check_arg(1, element, true))
                return true;
            result = type_builtin(name == "contains" ? TYPE_BOOL
                                                      : TYPE_INT);
            return true;
        }
        if (name == "reverse" || name == "sort" ||
            name == "sort_desc" || name == "top_k") {
            if (name == "top_k" && !check_arg(1, type_builtin(TYPE_INT),
                                              false))
                return true;
            result = target_list;
            return true;
        }
        if (name == "filter") {
            if (args.size() > 1 &&
                !context.check_expr(
                    args[1], function_type({element}, type_builtin(TYPE_BOOL)),
                    env, false, false))
                return true;
            result = target_list;
            return true;
        }
        if (name == "sort_by" || name == "unique" ||
            name == "unique_by") {
            if (args.size() > 1 &&
                !context.check_expr(args[1],
                                    function_type({element}, type_any()),
                                    env, false, false))
                return true;
            result = target_list;
            return true;
        }
        if (name == "is_sorted") {
            result = type_builtin(TYPE_BOOL);
            return true;
        }
        if (name == "map") {
            const TypeNode *mapped = type_any();
            if (args.size() > 1) {
                struct ast *mapper = args[1];
                if (mapper->nodetype == 'Z') {
                    const TypeNode *expected =
                        function_type({element}, type_any());
                    if (!context.check_expr(mapper, expected, env, false,
                                            false))
                        return true;
                    mapped = context.infer_lambda_result(mapper, element, env);
                } else {
                    const TypeNode *mapper_type =
                        context.infer(mapper, env);
                    if (type_is_function_signature(mapper_type)) {
                        const TypeNode *expected =
                            function_type({element}, type_any());
                        if (match_type(mapper_type, expected) ==
                            MatchResult::Mismatch) {
                            char message[512];
                            std::snprintf(
                                message, sizeof(message),
                                "expected %s, got %s",
                                type_display(expected),
                                type_display(mapper_type));
                            context.report_error(mapper->line,
                                                 mapper->column,
                                                 message);
                            return true;
                        }
                        mapped = type_function_result(mapper_type);
                    } else if (mapper->nodetype == 'N') {
                        const char *mapper_name =
                            ((struct symref *)mapper)->name;
                        mapped = context.named_function_result(
                            mapper_name ? mapper_name : "");
                    }
                }
            }
            result = type_container(TYPE_LIST, {mapped});
            return true;
        }
        if (name == "reduce") {
            if (args.size() > 2) {
                const TypeNode *accumulator =
                    context.infer(args[2], env);
                const TypeNode *expected =
                    function_type({accumulator, element}, accumulator);
                if (!context.check_expr(args[1], expected, env, false,
                                        false))
                    return true;
                result = accumulator;
            }
            return true;
        }
        if (name == "group_by") {
            const TypeNode *key = type_any();
            if (args.size() > 1) {
                struct ast *mapper = args[1];
                if (mapper->nodetype == 'Z') {
                    key = context.infer_lambda_result(mapper, element, env);
                } else {
                    const TypeNode *mapper_type =
                        context.infer(mapper, env);
                    if (type_is_function_signature(mapper_type))
                        key = type_function_result(mapper_type);
                }
            }
            if (!require_key_contract(key, args.size() > 1 ? 1 : 0,
                                      "dict key"))
                return true;
            result = type_container(TYPE_DICT, {key, target_list});
            return true;
        }
        if (name == "chunk" || name == "window") {
            if (!check_arg(1, type_builtin(TYPE_INT), false))
                return true;
            result = type_container(
                TYPE_LIST,
                {type_container(TYPE_LIST, {element})});
            return true;
        }
        if (name == "zip") {
            if (!require_kind(1, TYPE_LIST))
                return true;
            const TypeNode *second_list =
                container_type(arg_type(1), TYPE_LIST, 1);
            const TypeNode *second_element =
                second_list->args.empty() ? type_any()
                                          : second_list->args[0];
            if (!check_arg(
                    1, type_container(TYPE_LIST, {second_element}),
                    false))
                return true;
            result = type_container(
                TYPE_LIST,
                {type_container(TYPE_PAIR, {element, second_element})});
            return true;
        }
        if (name == "binary_search") {
            if (!check_arg(1, element, true))
                return true;
            result = type_container(
                TYPE_DICT, {type_builtin(TYPE_STRING), type_any()});
            return true;
        }
        result = type_any();
        return true;
    }

    if (path == "std.dict.index_by") {
        if (!require_kind(0, TYPE_LIST))
            return true;
        const TypeNode *list_type =
            container_type(arg_type(0), TYPE_LIST, 1);
        const TypeNode *element = type_element(list_type, 0);
        if (args.size() > 1 &&
            !context.check_expr(args[1], function_type({element}, type_any()),
                                env, false, false))
            return true;
        const TypeNode *key = type_any();
        if (args.size() > 1) {
            struct ast *mapper = args[1];
            if (mapper->nodetype == 'Z') {
                key = context.infer_lambda_result(mapper, element, env);
            } else {
                const TypeNode *mapper_type = context.infer(mapper, env);
                if (type_is_function_signature(mapper_type))
                    key = type_function_result(mapper_type);
                else if (mapper->nodetype == 'N') {
                    const char *mapper_name = ((struct symref *)mapper)->name;
                    key = context.named_function_result(
                        mapper_name ? mapper_name : "");
                }
            }
        }
        if (!require_key_contract(key, args.size() > 1 ? 1 : 0, "dict key"))
            return true;
        result = type_container(TYPE_DICT, {key, element});
        return true;
    }

    if (path.starts_with("std.dict.")) {
        std::string name = path.substr(9);
        if (!require_kind(0, TYPE_DICT))
            return true;
        const TypeNode *dict_type = container_type(arg_type(0),
                                                   TYPE_DICT, 2);
        const TypeNode *key = expected_element(expected, TYPE_DICT, 0);
        const TypeNode *value = expected_element(expected, TYPE_DICT, 1);
        if (key->kind == TYPE_ANY && dict_type->args.size() > 0)
            key = dict_type->args[0];
        if (value->kind == TYPE_ANY && dict_type->args.size() > 1)
            value = dict_type->args[1];
        const TypeNode *target_dict =
            type_container(TYPE_DICT, {key, value});
        if (!require_key_contract(key, 0, "dict key"))
            return true;
        if (!check_arg(0, target_dict, false))
            return true;

        if (name == "length") {
            result = type_builtin(TYPE_INT);
            return true;
        }
        if (name == "keys") {
            result = type_container(TYPE_LIST, {key});
            return true;
        }
        if (name == "values") {
            result = type_container(TYPE_LIST, {value});
            return true;
        }
        if (name == "items") {
            result = type_container(
                TYPE_LIST,
                {type_container(TYPE_PAIR, {key, value})});
            return true;
        }
        if (name == "iter" || name == "iter_items") {
            result = type_container(
                TYPE_GENERATOR,
                {type_container(TYPE_PAIR, {key, value}), type_any()});
            return true;
        }
        if (name == "iter_keys") {
            result = type_container(TYPE_GENERATOR,
                                    {key, type_any()});
            return true;
        }
        if (name == "iter_values") {
            result = type_container(TYPE_GENERATOR,
                                    {value, type_any()});
            return true;
        }
        if (name == "get") {
            if (!check_arg(1, key, true))
                return true;
            if (args.size() > 2) {
                if (!check_arg(2, value, true))
                    return true;
                result = value;
            } else {
                result = type_nullable(value);
            }
            return true;
        }
        if (name == "has") {
            if (!check_arg(1, key, true))
                return true;
            result = type_builtin(TYPE_BOOL);
            return true;
        }
        if (name == "delete") {
            if (!check_arg(1, key, true))
                return true;
            result = target_dict;
            return true;
        }
        if (name == "merge") {
            if (!require_kind(1, TYPE_DICT) ||
                !check_arg(1, target_dict, false))
                return true;
            result = target_dict;
            return true;
        }
        result = type_any();
        return true;
    }

    if (path.starts_with("std.set.")) {
        std::string name = path.substr(8);
        if (name == "from_list") {
            if (!require_kind(0, TYPE_LIST))
                return true;
            const TypeNode *element =
                expected_element(expected, TYPE_SET, 0);
            const TypeNode *list_type = container_type(arg_type(0),
                                                       TYPE_LIST, 1);
            if (element->kind == TYPE_ANY && list_type->args.size() > 0)
                element = list_type->args[0];
            if (!require_key_contract(element, 0, "set element"))
                return true;
            if (!check_arg(0,
                           type_container(TYPE_LIST, {element}), false))
                return true;
            result = type_container(TYPE_SET, {element});
            return true;
        }
        if (!require_kind(0, TYPE_SET))
            return true;
        const TypeNode *set_type = container_type(arg_type(0), TYPE_SET,
                                                  1);
        const TypeNode *element =
            expected_element(expected, TYPE_SET, 0);
        if (element->kind == TYPE_ANY && set_type->args.size() > 0)
            element = set_type->args[0];
        const TypeNode *target_set =
            type_container(TYPE_SET, {element});
        if (!require_key_contract(element, 0, "set element"))
            return true;
        if (!check_arg(0, target_set, false))
            return true;
        if (name == "add" || name == "remove") {
            if (!check_arg(1, element, true))
                return true;
            result = target_set;
            return true;
        }
        if (name == "has") {
            if (!check_arg(1, element, true))
                return true;
            result = type_builtin(TYPE_BOOL);
            return true;
        }
        if (name == "values") {
            result = type_container(TYPE_LIST, {element});
            return true;
        }
        if (name == "iter") {
            result = type_container(TYPE_GENERATOR,
                                    {element, type_any()});
            return true;
        }
        if (name == "size" || name == "length") {
            result = type_builtin(TYPE_INT);
            return true;
        }
        if (name == "union" || name == "intersect" ||
            name == "difference") {
            if (!require_kind(1, TYPE_SET) ||
                !check_arg(1, target_set, false))
                return true;
            result = target_set;
            return true;
        }
        if (name == "is_subset") {
            if (!require_kind(1, TYPE_SET) ||
                !check_arg(1, target_set, false))
                return true;
            result = type_builtin(TYPE_BOOL);
            return true;
        }
        result = type_any();
        return true;
    }

    if (path.starts_with("std.deque.")) {
        std::string name = path.substr(10);
        if (name == "from_list") {
            if (!require_kind(0, TYPE_LIST))
                return true;
            const TypeNode *element =
                expected_element(expected, TYPE_DEQUE, 0);
            const TypeNode *list_type = container_type(arg_type(0),
                                                       TYPE_LIST, 1);
            if (element->kind == TYPE_ANY && list_type->args.size() > 0)
                element = list_type->args[0];
            if (!check_arg(0,
                           type_container(TYPE_LIST, {element}), false))
                return true;
            result = type_container(TYPE_DEQUE, {element});
            return true;
        }
        if (!require_kind(0, TYPE_DEQUE))
            return true;
        const TypeNode *deque_type =
            container_type(arg_type(0), TYPE_DEQUE, 1);
        const TypeNode *element =
            expected_element(expected, TYPE_DEQUE, 0);
        if (element->kind == TYPE_ANY && deque_type->args.size() > 0)
            element = deque_type->args[0];
        const TypeNode *target_deque =
            type_container(TYPE_DEQUE, {element});
        if (!check_arg(0, target_deque, false))
            return true;
        if (name == "push_front" || name == "push_back") {
            if (!check_arg(1, element, true))
                return true;
            result = target_deque;
            return true;
        }
        if (name == "to_list") {
            result = type_container(TYPE_LIST, {element});
            return true;
        }
        if (name == "iter") {
            result = type_container(TYPE_GENERATOR,
                                    {element, type_any()});
            return true;
        }
        if (name == "size" || name == "length") {
            result = type_builtin(TYPE_INT);
            return true;
        }
        if (name == "peek_front" || name == "peek_back") {
            result = type_nullable(element);
            return true;
        }
        if (name == "pop_front" || name == "pop_back") {
            result = dict_any;
            return true;
        }
        result = type_any();
        return true;
    }

    if (path.starts_with("std.heap.")) {
        std::string name = path.substr(9);
        if (name == "from_list") {
            if (!require_kind(0, TYPE_LIST))
                return true;
            const TypeNode *element =
                expected_element(expected, TYPE_HEAP, 0);
            const TypeNode *list_type = container_type(arg_type(0),
                                                       TYPE_LIST, 1);
            if (element->kind == TYPE_ANY && list_type->args.size() > 0)
                element = list_type->args[0];
            if (!check_arg(0,
                           type_container(TYPE_LIST, {element}), false))
                return true;
            const TypeNode *less = function_type(
                {element, element}, type_builtin(TYPE_BOOL));
            if (!type_is_any(arg_type(1)) && !check_arg(1, less, false))
                return true;
            result = type_container(TYPE_HEAP, {element});
            return true;
        }
        if (!require_kind(0, TYPE_HEAP))
            return true;
        const TypeNode *heap_type = container_type(arg_type(0),
                                                   TYPE_HEAP, 1);
        const TypeNode *element =
            expected_element(expected, TYPE_HEAP, 0);
        if (element->kind == TYPE_ANY && heap_type->args.size() > 0)
            element = heap_type->args[0];
        const TypeNode *target_heap =
            type_container(TYPE_HEAP, {element});
        if (!check_arg(0, target_heap, false))
            return true;
        if (name == "push") {
            if (!check_arg(1, element, true))
                return true;
            result = target_heap;
            return true;
        }
        if (name == "to_list") {
            result = type_container(TYPE_LIST, {element});
            return true;
        }
        if (name == "iter") {
            result = type_container(TYPE_GENERATOR,
                                    {element, type_any()});
            return true;
        }
        if (name == "size" || name == "length") {
            result = type_builtin(TYPE_INT);
            return true;
        }
        if (name == "peek") {
            result = type_nullable(element);
            return true;
        }
        if (name == "pop") {
            result = dict_any;
            return true;
        }
        result = type_any();
        return true;
    }

    return false;
}



namespace {

const TypeNode *builtin_sig(
    std::initializer_list<const TypeNode *> params,
    const TypeNode *result) {
    std::vector<const TypeNode *> args(params);
    args.push_back(result);
    return type_container(TYPE_BUILTIN, args);
}

const TypeNode *num() { return type_builtin(TYPE_NUMBER); }
const TypeNode *integer() { return type_builtin(TYPE_INT); }
const TypeNode *real() { return type_builtin(TYPE_FLOAT); }
const TypeNode *boolean() { return type_builtin(TYPE_BOOL); }
const TypeNode *text() { return type_builtin(TYPE_STRING); }
const TypeNode *any_type() { return type_any(); }
const TypeNode *file_type() { return type_builtin(TYPE_FILE); }
const TypeNode *watcher_type() { return type_builtin(TYPE_FS_WATCHER); }
const TypeNode *stream_type() { return type_builtin(TYPE_STREAM); }
const TypeNode *bytes_type() { return type_builtin(TYPE_BYTES); }
const TypeNode *byte_order_type() {
    return type_named("std.bytes", "ByteOrder");
}
const TypeNode *address_family_type() {
    return type_named("std.net", "AddressFamily");
}
const TypeNode *multicast_action_type() {
    return type_named("std.net", "MulticastAction");
}
const TypeNode *tcp_socket_type() { return type_builtin(TYPE_TCP_SOCKET); }
const TypeNode *tcp_listener_type() {
    return type_builtin(TYPE_TCP_LISTENER);
}
const TypeNode *udp_socket_type() { return type_builtin(TYPE_UDP_SOCKET); }
const TypeNode *tensor_dtype_type() {
    return type_named("std.tensor", "DType");
}
const TypeNode *open_mode_type() {
    return type_named("std.fs", "OpenMode");
}
const TypeNode *seek_whence_type() {
    return type_named("std.io", "SeekWhence");
}
const TypeNode *encoding_error_mode_type() {
    return type_named("std.encoding", "ErrorMode");
}
const TypeNode *normalization_form_type() {
    return type_named("std.unicode", "NormalizationForm");
}
const TypeNode *stderr_mode_type() {
    return type_named("std.process", "StderrMode");
}
const TypeNode *tls_client_auth_type() {
    return type_named("std.tls", "ClientAuth");
}
const TypeNode *log_format_type() {
    return type_named("std.log", "Format");
}
const TypeNode *log_output_type() {
    return type_named("std.log", "Output");
}
const TypeNode *log_timezone_type() {
    return type_named("std.log", "TimeZone");
}
const TypeNode *log_on_error_type() {
    return type_named("std.log", "OnError");
}
const TypeNode *http_protocol_type() {
    return type_named("std.http", "Protocol");
}
const TypeNode *http_same_site_type() {
    return type_named("std.http", "SameSite");
}
const TypeNode *tensor_type() { return type_builtin(TYPE_TENSOR); }
const TypeNode *null_type() { return type_builtin(TYPE_NULL); }

const TypeNode *poly_var(const char *name) { return type_variable(name); }

const TypeNode *poly_list(const TypeNode *element) {
    return type_container(TYPE_LIST, {element});
}

const TypeNode *poly_dict(const TypeNode *key, const TypeNode *value) {
    return type_container(TYPE_DICT, {key, value});
}

const TypeNode *poly_set(const TypeNode *element) {
    return type_container(TYPE_SET, {element});
}

const TypeNode *poly_deque(const TypeNode *element) {
    return type_container(TYPE_DEQUE, {element});
}

const TypeNode *poly_heap(const TypeNode *element) {
    return type_container(TYPE_HEAP, {element});
}

const TypeNode *poly_task(const TypeNode *result) {
    return type_container(TYPE_TASK, {result});
}

const TypeNode *poly_generator(const TypeNode *element,
                               const TypeNode *send = nullptr) {
    return type_container(
        TYPE_GENERATOR,
        {element, send ? send : static_cast<const TypeNode *>(type_any())});
}

const TypeNode *poly_iterable(const TypeNode *element) {
    /* Protocol binding narrows built-in iterables; unknown implementations
     * fall back to `any` so first-class builtins stay gradual. */
    return type_container(
        TYPE_UNION,
        {type_named_generic("std.traits", "Iterable", {element}),
         type_any()});
}

const TypeNode *poly_builtin(
    std::initializer_list<const TypeNode *> params,
    const TypeNode *result, int optional_params = 0,
    bool variadic = false) {
    std::vector<const TypeNode *> args(params);
    args.push_back(result);
    return make_function_type(TYPE_BUILTIN, args, optional_params, variadic);
}

const TypeNode *poly_callback(
    std::initializer_list<const TypeNode *> params,
    const TypeNode *result) {
    std::vector<const TypeNode *> args(params);
    args.push_back(result);
    return type_container(TYPE_CALLABLE, args);
}

} // namespace

const TypeNode *builtin_polymorphic_type(const std::string &path) {
    const TypeNode *T = poly_var("T");
    const TypeNode *U = poly_var("U");
    const TypeNode *K = poly_var("K");
    const TypeNode *V = poly_var("V");
    const TypeNode *A = poly_var("A");
    const TypeNode *B = poly_var("B");
    const TypeNode *C = poly_var("C");

    const TypeNode *list_t = poly_list(T);
    const TypeNode *iterable_t = poly_iterable(T);
    const TypeNode *dict_kv = poly_dict(K, V);
    const TypeNode *set_t = poly_set(T);
    const TypeNode *deque_t = poly_deque(T);
    const TypeNode *heap_t = poly_heap(T);
    const TypeNode *integer_type = integer();
    const TypeNode *bool_type = boolean();

    if (path == "std.list.new")
        return poly_builtin({any_type()}, list_t, 1);
    if (path == "std.tuple.new")
        return poly_builtin(
            {any_type()},
            type_container(TYPE_TUPLE, {any_type(), any_type()}), 1);
    if (path == "std.tuple.length")
        return poly_builtin({any_type()}, integer_type);
    if (path == "std.tuple.iter")
        return poly_builtin({any_type()}, poly_generator(any_type()));
    if (path == "std.pair.new")
        return poly_builtin(
            {any_type(), any_type()},
            type_container(TYPE_PAIR, {any_type(), any_type()}), 1);
    if (path == "std.pair.length")
        return poly_builtin({any_type()}, integer_type);
    if (path == "std.pair.iter")
        return poly_builtin({any_type()}, poly_generator(any_type()));
    if (path == "std.list.length")
        return poly_builtin({list_t}, integer_type);
    if (path == "std.list.iter")
        return poly_builtin({list_t}, poly_generator(T));
    if (path == "std.list.slice")
        return poly_builtin({list_t, integer_type, integer_type}, list_t,
                            1);
    if (path == "std.list.contains")
        return poly_builtin({list_t, T}, bool_type);
    if (path == "std.list.index")
        return poly_builtin({list_t, T}, integer_type);
    if (path == "std.list.reverse")
        return poly_builtin({list_t}, list_t);
    if (path == "std.list.sort")
        return poly_builtin({list_t, any_type()}, list_t, 1);
    if (path == "std.list.sort_desc")
        return poly_builtin({list_t}, list_t);
    if (path == "std.list.unique")
        return poly_builtin({list_t, poly_callback({T}, U)}, list_t,
                            1);
    if (path == "std.list.is_sorted")
        return poly_builtin({list_t, any_type()}, bool_type, 1);
    if (path == "std.list.append")
        return poly_builtin({list_t, T}, list_t);
    if (path == "std.list.top_k")
        return poly_builtin({list_t, integer_type, any_type()}, list_t,
                            1);
    if (path == "std.list.map")
        return poly_builtin({list_t, poly_callback({T}, U)},
                            poly_list(U));
    if (path == "std.list.filter")
        return poly_builtin({list_t, poly_callback({T}, bool_type)},
                            list_t);
    if (path == "std.list.reduce")
        return poly_builtin(
            {list_t, poly_callback({A, T}, A), A}, A, 1);
    if (path == "std.list.sort_by")
        return poly_builtin(
            {list_t, poly_callback({T}, U), any_type()}, list_t, 1);
    if (path == "std.list.unique_by")
        return poly_builtin({list_t, poly_callback({T}, U)}, list_t);
    if (path == "std.list.group_by")
        return poly_builtin({list_t, poly_callback({T}, K)},
                            poly_dict(K, list_t));
    if (path == "std.list.chunk")
        return poly_builtin({list_t, integer_type},
                            poly_list(poly_list(T)));
    if (path == "std.list.window")
        return poly_builtin({list_t, integer_type, integer_type},
                            poly_list(poly_list(T)), 1);
    if (path == "std.list.zip")
        return poly_builtin(
            {list_t, poly_list(U)},
            poly_list(type_container(TYPE_PAIR, {T, U})), 0, true);
    if (path == "std.list.binary_search")
        return poly_builtin(
            {list_t, T, any_type()},
            poly_dict(text(), any_type()), 1);

    if (path == "std.iter.map")
        return poly_builtin({iterable_t, poly_callback({T}, U)},
                            poly_generator(U));
    if (path == "std.iter.filter")
        return poly_builtin({iterable_t, poly_callback({T}, bool_type)},
                            poly_generator(T));
    if (path == "std.iter.take" || path == "std.iter.drop")
        return poly_builtin({iterable_t, integer_type}, poly_generator(T));
    if (path == "std.iter.enumerate")
        return poly_builtin(
            {iterable_t},
            poly_generator(type_container(TYPE_PAIR, {integer_type, T})));
    if (path == "std.iter.collect")
        return poly_builtin({iterable_t}, poly_list(T));
    if (path == "std.iter.elements")
        return poly_builtin({any_type()}, poly_generator(T));
    if (path == "std.iter.keys")
        return poly_builtin({dict_kv}, poly_generator(K));
    if (path == "std.iter.values")
        return poly_builtin({dict_kv}, poly_generator(V));
    if (path == "std.iter.items")
        return poly_builtin(
            {dict_kv},
            poly_generator(type_container(TYPE_PAIR, {K, V})));
    if (path == "std.iter.for_each")
        return poly_builtin({any_type(), any_type()},
                            type_builtin(TYPE_NULL));

    if (path == "std.ref.set") {
        const TypeNode *ref_t = type_container(TYPE_REF, {T});
        return poly_builtin({ref_t, T}, type_builtin(TYPE_NULL));
    }
    if (path == "std.ref.upgrade") {
        const TypeNode *ref_t = type_container(TYPE_REF, {T});
        const TypeNode *weak_t = type_container(TYPE_WEAK, {T});
        return poly_builtin({type_nullable(weak_t)},
                            type_nullable(ref_t));
    }
    if (path == "std.ref.snapshot")
        return poly_builtin({any_type()}, any_type());

    if (path == "std.fn.compose")
        return poly_builtin(
            {poly_callback({B}, C), poly_callback({A}, B)},
            poly_callback({A}, C));
    if (path == "std.fn.pipe")
        return poly_builtin(
            {poly_callback({A}, B), poly_callback({B}, C)},
            poly_callback({A}, C));

    if (path == "std.task.launch")
        return poly_builtin({poly_callback({}, T)}, poly_task(T));
    if (path == "std.task.wait")
        return poly_builtin({poly_task(T), integer_type}, T, 1);
    if (path == "std.task.wait_all")
        return poly_builtin(
            {poly_list(poly_task(T)), integer_type}, poly_list(T), 1);
    if (path == "std.task.done" || path == "std.task.cancel")
        return poly_builtin({poly_task(T)}, bool_type);
    if (path == "std.task.detach")
        return poly_builtin({poly_task(T)}, poly_task(T));
    if (path == "std.task.sleep")
        return poly_builtin({integer_type},
                            poly_task(type_builtin(TYPE_NULL)));
    if (path == "std.task.yield")
        return poly_builtin({}, poly_task(type_builtin(TYPE_NULL)));
    if (path == "std.task.in_fiber")
        return builtin_sig({}, bool_type);

    const TypeNode *error_type = type_builtin(TYPE_ERROR);
    const TypeNode *result_t =
        type_container(TYPE_RESULT, {T, error_type});
    if (path == "std.task.catch")
        return poly_builtin({poly_task(T)}, poly_task(result_t));
    if (path == "std.task.try_wait")
        return poly_builtin({poly_task(T), integer_type}, result_t, 1);
    if (path == "std.task.try_wait_all")
        return poly_builtin(
            {poly_list(poly_task(T)), integer_type},
            type_container(TYPE_RESULT, {poly_list(T), error_type}), 1);
    if (path == "std.task.timeout")
        return poly_builtin({poly_task(T), integer_type}, result_t);
    if (path == "std.task.retry")
        return poly_builtin(
            {poly_callback({}, any_type()),
             poly_dict(text(), any_type())},
            poly_task(any_type()), 1);
    if (path == "std.task.rate_limit")
        return poly_builtin({type_builtin(TYPE_NUMBER),
                             type_builtin(TYPE_NUMBER)},
                            type_builtin(TYPE_USERDATA));
    if (path == "std.task.acquire")
        return poly_builtin({type_builtin(TYPE_USERDATA), integer_type},
                            bool_type, 1);
    if (path == "std.task.bounded_parallel_map")
        return poly_builtin(
            {poly_list(T), integer_type, poly_callback({T}, any_type())},
            poly_list(type_container(TYPE_RESULT,
                                     {any_type(), error_type})));

    if (path == "std.generator.next")
        return poly_builtin(
            {poly_generator(T, U), U},
            poly_dict(text(), T), 1);
    if (path == "std.generator.done" ||
        path == "std.generator.close")
        return poly_builtin({poly_generator(T)}, bool_type);

    const TypeNode *tcp_socket_type = type_builtin(TYPE_TCP_SOCKET);
    const TypeNode *tcp_listener_type = type_builtin(TYPE_TCP_LISTENER);
    const TypeNode *udp_socket_type = type_builtin(TYPE_UDP_SOCKET);
    const TypeNode *websocket_type = type_builtin(TYPE_WEBSOCKET);
    const TypeNode *socket_type = type_builtin(TYPE_SOCKET);
    const TypeNode *listener_type = type_builtin(TYPE_LISTENER);
    const TypeNode *stream_type = type_builtin(TYPE_STREAM);
    const TypeNode *bytes_type = type_builtin(TYPE_BYTES);
    const TypeNode *null_type = type_builtin(TYPE_NULL);
    const TypeNode *dict_any = poly_dict(text(), any_type());

    if (path == "std.net.address_family")
        return poly_builtin({text()}, address_family_type());
    if (path == "std.net.tcp_connect_async")
        return poly_builtin(
            {text(), integer_type, integer_type, address_family_type()},
            tcp_socket_type, 2);
    if (path == "std.net.tcp_listen_async")
        return poly_builtin(
            {text(), integer_type, integer_type, address_family_type(),
             dict_any},
            tcp_listener_type, 2);
    if (path == "std.net.tcp_accept_async")
        return poly_builtin({listener_type, integer_type},
                            tcp_socket_type, 1);
    if (path == "std.net.tcp_send_async")
        return poly_builtin({tcp_socket_type, any_type(), integer_type},
                            integer_type, 1);
    if (path == "std.net.tcp_recv_async")
        return poly_builtin(
            {tcp_socket_type, integer_type, integer_type},
            bytes_type, 1);
    if (path == "std.net.resolve_async")
        return poly_builtin(
            {text(), integer_type, address_family_type()},
            poly_list(dict_any), 2);
    if (path == "std.net.tcp_shutdown_async")
        return poly_builtin({tcp_socket_type, integer_type},
                            null_type, 1);

    if (path == "std.net.tcp_connect")
        return poly_builtin(
            {text(), integer_type, integer_type, address_family_type()},
            tcp_socket_type, 2);
    if (path == "std.net.tcp_listen")
        return poly_builtin(
            {text(), integer_type, integer_type, address_family_type(),
             dict_any},
            tcp_listener_type, 3);
    if (path == "std.net.tcp_accept")
        return poly_builtin({listener_type, integer_type}, tcp_socket_type, 1);
    if (path == "std.net.tcp_send")
        return poly_builtin({tcp_socket_type, any_type(), integer_type},
                            integer_type, 1);
    if (path == "std.net.tcp_recv")
        return poly_builtin({tcp_socket_type, integer_type, integer_type},
                            bytes_type, 1);
    if (path == "std.net.resolve")
        return poly_builtin(
            {text(), integer_type, address_family_type()},
            poly_list(dict_any), 2);
    if (path == "std.net.tcp_shutdown")
        return poly_builtin({tcp_socket_type, integer_type}, null_type, 1);
    if (path == "std.net.local_addr")
        return poly_builtin({socket_type}, dict_any);
    if (path == "std.net.tcp_peer_addr")
        return poly_builtin({tcp_socket_type}, dict_any);

    const TypeNode *udp_datagram = poly_dict(text(), any_type());
    if (path == "std.net.udp_open")
        return poly_builtin({address_family_type()}, udp_socket_type, 1);
    if (path == "std.net.udp_bind")
        return poly_builtin(
            {text(), integer_type, integer_type, address_family_type(),
             dict_any},
            udp_socket_type, 3);
    if (path == "std.net.udp_bind_async")
        return poly_builtin(
            {text(), integer_type, integer_type, address_family_type(),
             dict_any},
            udp_socket_type, 3);
    if (path == "std.net.udp_sendto")
        return poly_builtin(
            {udp_socket_type, any_type(), text(), integer_type,
             integer_type, address_family_type()},
            integer_type, 2);
    if (path == "std.net.udp_sendto_async")
        return poly_builtin(
            {udp_socket_type, any_type(), text(), integer_type,
             integer_type, address_family_type()},
            integer_type, 2);
    if (path == "std.net.udp_recvfrom")
        return poly_builtin({udp_socket_type, integer_type, integer_type},
                            udp_datagram, 1);
    if (path == "std.net.udp_recvfrom_async")
        return poly_builtin({udp_socket_type, integer_type, integer_type},
                            udp_datagram, 1);
    if (path == "std.net.udp_set_broadcast" ||
        path == "std.net.udp_set_multicast_loop")
        return poly_builtin({udp_socket_type, bool_type}, null_type);
    if (path == "std.net.udp_set_ttl" ||
        path == "std.net.udp_set_multicast_ttl")
        return poly_builtin({udp_socket_type, integer_type}, null_type);
    if (path == "std.net.udp_set_membership")
        return poly_builtin(
            {udp_socket_type, text(), text(), multicast_action_type()},
            null_type);

    if (path == "std.io.read_async")
        return poly_builtin({stream_type, integer_type, dict_any},
                            type_nullable(bytes_type), 1);
    if (path == "std.io.read_exact_async")
        return poly_builtin({stream_type, integer_type, dict_any},
                            bytes_type, 1);
    if (path == "std.io.read_all_async")
        return poly_builtin({stream_type, dict_any},
                            bytes_type, 1);
    if (path == "std.io.read_line_async")
        return poly_builtin({stream_type, dict_any},
                            type_nullable(bytes_type), 1);
    if (path == "std.io.read_text_async")
        return poly_builtin({stream_type, integer_type, dict_any},
                            type_nullable(text()), 1);
    if (path == "std.io.read_line_text_async")
        return poly_builtin({stream_type, dict_any},
                            type_nullable(text()), 1);
    if (path == "std.io.write_async")
        return poly_builtin({stream_type, bytes_type, dict_any},
                            integer_type, 1);
    if (path == "std.io.write_all_async")
        return poly_builtin({stream_type, bytes_type, dict_any},
                            integer_type, 1);
    if (path == "std.io.write_text_async")
        return poly_builtin({stream_type, text(), dict_any},
                            integer_type, 1);
    if (path == "std.io.copy_async")
        return poly_builtin({stream_type, stream_type, dict_any},
                            integer_type, 1);
    if (path == "std.io.flush_async")
        return poly_builtin({stream_type, dict_any},
                            null_type, 1);
    if (path == "std.io.close_async")
        return poly_builtin({stream_type, dict_any},
                            bool_type, 1);
    if (path == "std.io.buffered")
        return poly_builtin({stream_type, dict_any}, stream_type, 1);
    if (path == "std.fs.open")
        return poly_builtin({text(), open_mode_type(), dict_any},
                            file_type(), 1);
    if (path == "std.fs.open_mode")
        return builtin_sig({text()}, open_mode_type());
    if (path == "std.fs.watch")
        return poly_builtin({text(), dict_any}, watcher_type(), 1);

    if (path == "std.http.request_async")
        return poly_builtin({text(), text(), dict_any},
                            dict_any, 1);
    if (path == "std.http.get_async")
        return poly_builtin({text(), dict_any}, dict_any, 1);
    if (path == "std.http.post_async")
        return poly_builtin({text(), any_type(), dict_any},
                            dict_any, 2);
    if (path == "std.http.request_many_async")
        return poly_builtin({poly_list(any_type()), dict_any},
                            poly_list(dict_any), 1);
    if (path == "std.http.accept_async")
        return poly_builtin({dict_any, integer_type},
                            dict_any, 1);

    if (path == "std.websocket.connect_async")
        return poly_builtin({text(), dict_any},
                            websocket_type, 1);
    if (path == "std.websocket.send_async")
        return poly_builtin({websocket_type, any_type(), integer_type},
                            bool_type, 1);
    if (path == "std.websocket.receive_async")
        return poly_builtin({websocket_type, integer_type},
                            dict_any, 1);

    if (path == "std.dict.new")
        return poly_builtin({any_type()}, dict_kv, 1);
    if (path == "std.dict.length")
        return poly_builtin({dict_kv}, integer_type);
    if (path == "std.set.length")
        return poly_builtin({set_t}, integer_type);
    if (path == "std.deque.length")
        return poly_builtin({deque_t}, integer_type);
    if (path == "std.heap.length")
        return poly_builtin({heap_t}, integer_type);
    if (path == "std.dict.has")
        return poly_builtin({dict_kv, K}, bool_type);
    if (path == "std.dict.keys")
        return poly_builtin({dict_kv}, poly_list(K));
    if (path == "std.dict.values")
        return poly_builtin({dict_kv}, poly_list(V));
    if (path == "std.dict.items")
        return poly_builtin(
            {dict_kv},
            poly_list(type_container(TYPE_PAIR, {K, V})));
    if (path == "std.dict.iter" || path == "std.dict.iter_items")
        return poly_builtin(
            {dict_kv},
            poly_generator(type_container(TYPE_PAIR, {K, V})));
    if (path == "std.dict.iter_keys")
        return poly_builtin({dict_kv}, poly_generator(K));
    if (path == "std.dict.iter_values")
        return poly_builtin({dict_kv}, poly_generator(V));
    if (path == "std.dict.delete")
        return poly_builtin({dict_kv, K}, dict_kv);
    if (path == "std.dict.merge")
        return poly_builtin({dict_kv, dict_kv}, dict_kv);
    if (path == "std.dict.index_by")
        return poly_builtin({poly_list(T), poly_callback({T}, K)},
                            poly_dict(K, T));

    if (path == "std.set.from_list")
        return poly_builtin({list_t}, set_t);
    if (path == "std.set.add" || path == "std.set.remove")
        return poly_builtin({set_t, T}, set_t);
    if (path == "std.set.has")
        return poly_builtin({set_t, T}, bool_type);
    if (path == "std.set.size")
        return poly_builtin({set_t}, integer_type);
    if (path == "std.set.iter")
        return poly_builtin({set_t}, poly_generator(T));
    if (path == "std.set.values")
        return poly_builtin({set_t}, poly_list(T));
    if (path == "std.set.union" || path == "std.set.intersect" ||
        path == "std.set.difference")
        return poly_builtin({set_t, set_t}, set_t);
    if (path == "std.set.is_subset")
        return poly_builtin({set_t, set_t}, bool_type);

    if (path == "std.deque.from_list")
        return poly_builtin({list_t}, deque_t);
    if (path == "std.deque.size")
        return poly_builtin({deque_t}, integer_type);
    if (path == "std.deque.iter")
        return poly_builtin({deque_t}, poly_generator(T));
    if (path == "std.deque.push_front" || path == "std.deque.push_back")
        return poly_builtin({deque_t, T}, deque_t);
    if (path == "std.deque.peek_front" ||
        path == "std.deque.peek_back")
        return poly_builtin({deque_t}, type_nullable(T));
    if (path == "std.deque.pop_front" ||
        path == "std.deque.pop_back")
        return poly_builtin({deque_t}, poly_dict(text(), any_type()));
    if (path == "std.deque.to_list")
        return poly_builtin({deque_t}, poly_list(T));

    if (path == "std.heap.new")
        return poly_builtin({poly_callback({T, T}, bool_type)}, heap_t);
    if (path == "std.heap.from_list")
        return poly_builtin(
            {list_t, poly_callback({T, T}, bool_type)}, heap_t);
    if (path == "std.heap.size")
        return poly_builtin({heap_t}, integer_type);
    if (path == "std.heap.iter")
        return poly_builtin({heap_t}, poly_generator(T));
    if (path == "std.heap.push")
        return poly_builtin({heap_t, T}, heap_t);
    if (path == "std.heap.peek")
        return poly_builtin({heap_t}, type_nullable(T));
    if (path == "std.heap.pop")
        return poly_builtin({heap_t}, poly_dict(text(), any_type()));
    if (path == "std.heap.to_list")
        return poly_builtin({heap_t}, poly_list(T));

    return NULL;
}

const TypeNode *builtin_function_type(int functype) {
    const TypeNode *dict_any = poly_dict(text(), any_type());
    switch (functype) {
        case B_sqrt:
        case B_exp:
        case B_log:
        case B_abs:
        case B_sin:
        case B_cos:
        case B_tan:
        case B_asin:
        case B_acos:
        case B_atan:
        case B_log2:
        case B_log10:
        case B_math_cbrt:
        case B_math_exp2:
        case B_math_expm1:
        case B_math_log1p:
        case B_math_sinh:
        case B_math_cosh:
        case B_math_tanh:
        case B_math_asinh:
        case B_math_acosh:
        case B_math_atanh:
        case B_math_erf:
        case B_math_erfc:
        case B_math_gamma:
        case B_math_lgamma:
        case B_math_degrees:
        case B_math_radians:
            return builtin_sig({num()}, num());
        case B_floor:
        case B_ceil:
        case B_round:
        case B_trunc:
            return builtin_sig({num()}, integer());
        case B_atan2:
        case B_pow:
        case B_hypot:
        case B_math_copysign:
        case B_math_nextafter:
        case B_math_fmod:
        case B_math_mod:
            return builtin_sig({num(), num()}, num());
        case B_math_ipow:
            return builtin_sig({integer(), integer()}, integer());
        case B_pow_numeric:
            return builtin_sig({num(), num()}, num());
        case B_math_clamp:
        case B_math_fma:
            return builtin_sig({num(), num(), num()}, num());
        case B_math_sign:
            return builtin_sig({num()}, num());
        case B_math_is_nan:
        case B_math_is_inf:
        case B_math_is_finite:
            return builtin_sig({num()}, boolean());
        case B_complex_exp:
        case B_complex_log:
        case B_complex_sqrt:
        case B_complex_sin:
        case B_complex_cos:
        case B_complex_tan:
        case B_complex_sinh:
        case B_complex_cosh:
        case B_complex_tanh:
            return builtin_sig(
                {num(), num()},
                type_container(TYPE_PAIR, {real(), real()}));
        case B_complex_pow:
            return builtin_sig(
                {num(), num(), num(), num()},
                type_container(TYPE_PAIR, {real(), real()}));
        case B_tensor_zeros:
            return poly_builtin(
                {poly_list(integer()), tensor_dtype_type()}, tensor_type(),
                1);
        case B_tensor_full:
            return poly_builtin(
                {poly_list(integer()), num(), tensor_dtype_type()},
                tensor_type(), 1);
        case B_tensor_from_list:
            return poly_builtin({any_type(), tensor_dtype_type()},
                                tensor_type(), 1);
        case B_tensor_copy:
            return builtin_sig({tensor_type()}, tensor_type());
        case B_tensor_shape:
        case B_tensor_strides:
            return builtin_sig({tensor_type()}, poly_list(integer()));
        case B_tensor_rank:
        case B_tensor_numel:
            return builtin_sig({tensor_type()}, integer());
        case B_tensor_dtype:
            return builtin_sig({tensor_type()}, tensor_dtype_type());
        case B_tensor_dtype_name:
            return builtin_sig({tensor_type()}, text());
        case B_tensor_dtype_from_string:
            return builtin_sig({text()}, tensor_dtype_type());
        case B_tensor_is_contiguous:
            return builtin_sig({tensor_type()}, boolean());
        case B_tensor_get:
            return builtin_sig({tensor_type(), integer()}, num());
        case B_tensor_set:
            return builtin_sig({tensor_type(), integer(), num()},
                               tensor_type());
        case B_tensor_set_many:
            return builtin_sig(
                {tensor_type(), any_type(), any_type()}, tensor_type());
        case B_tensor_set_slice:
            return builtin_sig(
                {tensor_type(), integer(), integer(), integer(), any_type()},
                tensor_type());
        case B_tensor_set_at:
            return builtin_sig(
                {tensor_type(), poly_list(integer()), num()},
                tensor_type());
        case B_tensor_set_many_at:
            return builtin_sig(
                {tensor_type(), poly_list(poly_list(integer())), any_type()},
                tensor_type());
        case B_tensor_get_pair:
            return builtin_sig({tensor_type(), integer()},
                               type_container(TYPE_PAIR, {real(), real()}));
        case B_tensor_set_pair:
            return builtin_sig(
                {tensor_type(), integer(), num(), num()}, tensor_type());
        case B_tensor_real:
        case B_tensor_imag:
        case B_tensor_conj:
            return builtin_sig({tensor_type()}, tensor_type());
        case B_tensor_from_parts:
            return builtin_sig({tensor_type(), tensor_type()}, tensor_type());
        case B_tensor_bmm:
            return builtin_sig({tensor_type(), tensor_type()}, tensor_type());
        case B_tensor_broadcast_to:
            return builtin_sig({tensor_type(), poly_list(integer())},
                               tensor_type());
        case B_tensor_concat:
            return builtin_sig({poly_list(tensor_type()), integer()},
                               tensor_type());
        case B_tensor_split:
            return builtin_sig({tensor_type(), integer(), integer()},
                               poly_list(tensor_type()));
        case B_tensor_gather:
            return builtin_sig({tensor_type(), tensor_type(), integer()},
                               tensor_type());
        case B_tensor_quantize_symmetric:
            return poly_builtin({tensor_type(), integer()},
                                poly_list(tensor_type()), 1);
        case B_tensor_quantize_symmetric_axis:
            return poly_builtin({tensor_type(), integer(), integer()},
                                poly_list(tensor_type()), 2);
        case B_tensor_dequantize_symmetric:
            return poly_builtin(
                {tensor_type(), tensor_type(), integer(),
                 tensor_dtype_type()},
                tensor_type(), 3);
        case B_tensor_unfold2d:
            return poly_builtin(
                {tensor_type(), integer(), integer(), integer(), integer(),
                 integer(), integer()},
                tensor_type(), 3);
        case B_tensor_matmul_i8_scaled:
            return poly_builtin(
                {tensor_type(), tensor_type(), tensor_type(), integer(),
                 type_nullable(tensor_type()), tensor_dtype_type()},
                tensor_type(), 4);
        case B_tensor_to_list:
            return builtin_sig({tensor_type()}, poly_list(any_type()));
        case B_tensor_slice:
            return builtin_sig(
                {tensor_type(), integer(), integer(), integer()},
                tensor_type());
        case B_tensor_transpose:
        case B_tensor_contiguous:
            return builtin_sig({tensor_type()}, tensor_type());
        case B_tensor_reshape:
            return builtin_sig(
                {tensor_type(), poly_list(integer())}, tensor_type());
        case B_tensor_astype:
            return builtin_sig({tensor_type(), tensor_dtype_type()},
                               tensor_type());
        case B_tensor_add:
        case B_tensor_sub:
        case B_tensor_mul:
        case B_tensor_div:
            return builtin_sig({tensor_type(), tensor_type()}, tensor_type());
        case B_tensor_neg:
            return builtin_sig({tensor_type()}, tensor_type());
        case B_tensor_scale:
            return builtin_sig({tensor_type(), num()}, tensor_type());
        case B_tensor_sum:
        case B_tensor_mean:
        case B_tensor_min:
        case B_tensor_max:
            return builtin_sig({tensor_type()}, num());
        case B_tensor_sum_axis:
        case B_tensor_mean_axis:
        case B_tensor_min_axis:
        case B_tensor_max_axis:
        case B_tensor_argmax_axis:
        case B_tensor_argmin_axis:
            return poly_builtin(
                {tensor_type(), integer(), boolean()}, tensor_type(), 1);
        case B_tensor_argmax:
        case B_tensor_argmin:
            return builtin_sig({tensor_type()}, integer());
        case B_tensor_permute:
            return builtin_sig({tensor_type(), poly_list(integer())},
                               tensor_type());
        case B_tensor_squeeze:
            return poly_builtin({tensor_type(), integer()}, tensor_type(), 1);
        case B_tensor_unsqueeze:
            return builtin_sig({tensor_type(), integer()}, tensor_type());
        case B_tensor_slice_multi:
            return builtin_sig(
                {tensor_type(), poly_list(integer()), poly_list(integer())},
                tensor_type());
        case B_tensor_at:
            return builtin_sig({tensor_type(), poly_list(integer())}, num());
        case B_tensor_take:
            return builtin_sig({tensor_type(), tensor_type()}, tensor_type());
        case B_tensor_abs:
        case B_tensor_sqrt:
        case B_tensor_exp:
        case B_tensor_log:
            return builtin_sig({tensor_type()}, tensor_type());
        case B_tensor_pow:
            return builtin_sig({tensor_type(), tensor_type()}, tensor_type());
        case B_tensor_where:
            return builtin_sig({tensor_type(), any_type(), any_type()},
                               tensor_type());
        case B_tensor_clamp:
            return builtin_sig({tensor_type(), num(), num()}, tensor_type());
        case B_tensor_to_bytes:
            return builtin_sig({tensor_type()}, bytes_type());
        case B_tensor_from_bytes:
            return poly_builtin({bytes_type(), tensor_dtype_type()},
                                tensor_type(), 1);
        case B_tensor_rand:
        case B_tensor_randn:
            return poly_builtin(
                {poly_list(integer()), tensor_dtype_type()}, tensor_type(),
                1);
        case B_tensor_randint:
            return poly_builtin(
                {poly_list(integer()), integer(), integer(),
                 tensor_dtype_type()},
                tensor_type(), 1);
        case B_tensor_seed:
            return builtin_sig({integer()}, boolean());
        case B_tensor_sort:
        case B_tensor_argsort:
            return poly_builtin({tensor_type(), integer(), boolean()},
                                tensor_type(), 2);
        case B_tensor_top_k:
            return poly_builtin({tensor_type(), integer(), integer()},
                                poly_list(tensor_type()), 1);
        case B_tensor_matmul:
            return builtin_sig({tensor_type(), tensor_type()}, tensor_type());
        case B_tensor_equal:
        case B_tensor_all_close:
            return builtin_sig({tensor_type(), tensor_type()}, boolean());
        case B_tensor_call:
            return poly_builtin({text(), any_type(), any_type()}, any_type(),
                                1);
        case B_tensor_has_op:
            return builtin_sig({text()}, boolean());
        case B_tensor_ops:
            return builtin_sig({}, poly_list(text()));
        case B_tensor_plugin_load:
            return builtin_sig({text()}, text());
        case B_tensor_plugin_unload:
            return builtin_sig({text()}, boolean());
        case B_tensor_plugin_list:
            return builtin_sig({}, poly_list(any_type()));
        case B_tensor_bind:
            return builtin_sig({text()}, any_type());
        case B_tensor_call_bound:
            return poly_builtin({any_type(), any_type(), any_type()},
                                any_type(), 1);
        case B_tensor_op_close:
            return builtin_sig({any_type()}, boolean());
        case B_tensor_set_backend:
            return poly_builtin({text(), text(), any_type()}, text(), 1);
        case B_tensor_clear_backend:
            return poly_builtin({text(), any_type()}, boolean(), 1);
        case B_tensor_backend:
            return poly_builtin({text(), any_type()}, any_type(), 1);
        case B_tensor_backends:
            return builtin_sig({}, poly_list(poly_dict(text(), text())));
        case B_linalg_det:
            return builtin_sig({tensor_type()}, num());
        case B_linalg_solve:
            return builtin_sig({tensor_type(), tensor_type()}, tensor_type());
        case B_linalg_inverse:
            return builtin_sig({tensor_type()}, tensor_type());
        case B_linalg_identity:
            return poly_builtin({integer(), text()}, tensor_type(), 1);
        case B_linalg_diag:
            return builtin_sig({tensor_type()}, tensor_type());
        case B_linalg_qr:
        case B_linalg_svd:
            return builtin_sig({tensor_type()}, poly_list(tensor_type()));
        case B_linalg_cholesky:
            return builtin_sig({tensor_type()}, tensor_type());
        case B_linalg_lstsq:
            return builtin_sig({tensor_type(), tensor_type()}, tensor_type());
        case B_math_gcd:
        case B_math_lcm:
            return builtin_sig({integer(), integer()}, integer());
        case B_math_isqrt:
            return builtin_sig({integer()}, integer());
        case B_len:
            return builtin_sig({any_type()}, integer());
        case B_list:
            return poly_builtin({any_type()}, poly_list(any_type()), 1);
        case B_dict:
            return poly_builtin({any_type()},
                                poly_dict(any_type(), any_type()), 1);
        case B_tuple:
            return poly_builtin(
                {any_type()},
                type_container(TYPE_TUPLE, {any_type(), any_type()}), 1);
        case B_pair:
            return poly_builtin(
                {any_type(), any_type()},
                type_container(TYPE_PAIR, {any_type(), any_type()}), 1);
        case B_int:
            return builtin_sig({any_type()}, integer());
        case B_float:
            return builtin_sig({any_type()}, real());
        case B_bool:
            return builtin_sig({any_type()}, boolean());
        case B_str:
            return builtin_sig({any_type()}, text());
        case B_char:
            return builtin_sig({any_type()}, type_builtin(TYPE_CHAR));
        case B_byte:
            return builtin_sig({any_type()}, type_builtin(TYPE_BYTE));
        case B_kind_of:
        case B_type_name:
        case B_type_package:
        case B_type_module_name:
        case B_type_source:
            return builtin_sig({any_type()}, text());
        case B_string_replace:
            return builtin_sig({text(), text(), text()}, text());
        case B_string_starts_with:
        case B_string_ends_with:
        case B_string_contains:
            return builtin_sig({text(), text()}, boolean());
        case B_string_repeat:
            return builtin_sig({text(), integer()}, text());
        case B_string_trim_start:
        case B_string_trim_end:
        case B_trim:
            return builtin_sig({text()}, text());
        case B_string_to_lower:
        case B_string_to_upper:
        case B_unicode_casefold:
            return builtin_sig({text()}, text());
        case B_unicode_normalize:
            return builtin_sig({text(), normalization_form_type()}, text());
        case B_unicode_is_normalized:
            return builtin_sig({text(), normalization_form_type()}, boolean());
        case B_unicode_normalization_form:
            return builtin_sig({text()}, normalization_form_type());
        case B_process_stderr_mode:
            return builtin_sig({text()}, stderr_mode_type());
        case B_tls_client_auth:
            return builtin_sig({text()}, tls_client_auth_type());
        case B_log_format:
            return builtin_sig({text()}, log_format_type());
        case B_log_output:
            return builtin_sig({text()}, log_output_type());
        case B_log_timezone:
            return builtin_sig({text()}, log_timezone_type());
        case B_log_on_error:
            return builtin_sig({text()}, log_on_error_type());
        case B_http_protocol:
            return builtin_sig({text()}, http_protocol_type());
        case B_http_protocol_name:
            return builtin_sig({http_protocol_type()}, text());
        case B_http_same_site:
            return builtin_sig({text()}, http_same_site_type());
        case B_http_same_site_name:
            return builtin_sig({http_same_site_type()}, text());
        case B_error_trace:
            return builtin_sig(
                {type_builtin(TYPE_ERROR)},
                type_container(TYPE_LIST, {any_type()}));
        case B_error_location:
            return builtin_sig({type_builtin(TYPE_ERROR)}, any_type());
        case B_error_format_trace:
            return builtin_sig({type_builtin(TYPE_ERROR)}, text());
        case B_split:
            return poly_builtin(
                {text(), text()},
                type_container(TYPE_LIST, {text()}), 1);
        case B_find:
            return builtin_sig({text(), text()}, integer());
        case B_bytes_from_string:
            return builtin_sig({text()}, type_builtin(TYPE_BYTES));
        case B_bytes_to_string:
            return builtin_sig({type_builtin(TYPE_BYTES)}, text());
        case B_bytes_from_char:
            return builtin_sig({type_builtin(TYPE_CHAR)},
                               type_builtin(TYPE_BYTES));
        case B_char_from_bytes:
            return builtin_sig({type_builtin(TYPE_BYTES)},
                               type_builtin(TYPE_CHAR));
        case B_bytes_len:
            return builtin_sig({type_builtin(TYPE_BYTES)}, integer());
        case B_bytes_get:
            return builtin_sig({type_builtin(TYPE_BYTES), integer()},
                               type_builtin(TYPE_BYTE));
        case B_bytes_concat:
            return builtin_sig(
                {type_builtin(TYPE_BYTES), type_builtin(TYPE_BYTES)},
                type_builtin(TYPE_BYTES));
        case B_bytes_find:
            return poly_builtin(
                {type_builtin(TYPE_BYTES), any_type(), integer()},
                integer(), 1);
        case B_bytes_hex:
            return builtin_sig({type_builtin(TYPE_BYTES)}, text());
        case B_bytes_from_hex:
            return builtin_sig({text()}, type_builtin(TYPE_BYTES));
        case B_int_to_bytes:
            return builtin_sig(
                {integer(), integer(), byte_order_type()},
                type_builtin(TYPE_BYTES));
        case B_bytes_to_int:
            return poly_builtin(
                {bytes_type(), integer(), byte_order_type(), integer(),
                 boolean()},
                integer(), 2);
        case B_bytes_byte_order:
            return builtin_sig({text()}, byte_order_type());
        case B_net_address_family:
            return builtin_sig({text()}, address_family_type());
        case B_net_tcp_connect:
            return poly_builtin(
                {text(), integer(), integer(), address_family_type()},
                tcp_socket_type(), 2);
        case B_net_tcp_connect_async:
            return poly_builtin(
                {text(), integer(), integer(), address_family_type()},
                poly_task(tcp_socket_type()), 2);
        case B_net_tcp_listen:
            return poly_builtin(
                {text(), integer(), integer(), address_family_type(),
                 dict_any},
                tcp_listener_type(), 3);
        case B_net_tcp_listen_async:
            return poly_builtin(
                {text(), integer(), integer(), address_family_type(),
                 dict_any},
                poly_task(tcp_listener_type()), 3);
        case B_net_resolve:
            return poly_builtin(
                {text(), integer(), address_family_type()},
                poly_list(dict_any), 2);
        case B_net_resolve_async:
            return poly_builtin(
                {text(), integer(), address_family_type()},
                poly_task(poly_list(dict_any)), 2);
        case B_net_udp_open:
            return poly_builtin({address_family_type()},
                                udp_socket_type(), 1);
        case B_net_udp_bind:
            return poly_builtin(
                {text(), integer(), integer(), address_family_type(),
                 dict_any},
                udp_socket_type(), 3);
        case B_net_udp_bind_async:
            return poly_builtin(
                {text(), integer(), integer(), address_family_type(),
                 dict_any},
                poly_task(udp_socket_type()), 3);
        case B_net_udp_sendto:
            return poly_builtin(
                {udp_socket_type(), any_type(), text(), integer(),
                 integer(), address_family_type()},
                integer(), 2);
        case B_net_udp_sendto_async:
            return poly_builtin(
                {udp_socket_type(), any_type(), text(), integer(),
                 integer(), address_family_type()},
                poly_task(integer()), 2);
        case B_net_udp_set_membership:
            return builtin_sig(
                {udp_socket_type(), text(), text(),
                 multicast_action_type()},
                null_type());
        case B_fs_exists:
            return builtin_sig({text()}, boolean());
        case B_fs_open:
            return poly_builtin({text(), open_mode_type(), dict_any},
                                file_type(), 1);
        case B_fs_open_mode:
            return builtin_sig({text()}, open_mode_type());
        case B_io_seek_whence:
            return builtin_sig({text()}, seek_whence_type());
        case B_encoding_error_mode:
            return builtin_sig({text()}, encoding_error_mode_type());
        case B_encoding_decode:
            return poly_builtin(
                {bytes_type(), text(), encoding_error_mode_type()},
                text(), 1);
        case B_encoding_encode:
            return poly_builtin(
                {text(), text(), encoding_error_mode_type()},
                bytes_type(), 1);
        case B_encoding_supports:
            return builtin_sig({text()}, boolean());
        case B_input:
            return poly_builtin({text()}, type_nullable(text()), 1);
        case B_console_read_line:
            return builtin_sig({}, type_nullable(text()));
        case B_console_write:
        case B_console_write_line:
            return poly_builtin({any_type()}, null_type(), 1);

        case B_read_bytes:
            return poly_builtin({text(), dict_any}, bytes_type(), 1);
        case B_write_bytes:
        case B_append_bytes:
            return poly_builtin({text(), bytes_type(), dict_any},
                                integer(), 1);

        case B_read_text:
            return poly_builtin({text(), dict_any}, text(), 1);
        case B_write_text:
        case B_fs_append_text:
            return poly_builtin({text(), text(), dict_any}, integer(), 1);

        case B_fs_read_bytes_async:
            return poly_builtin({text(), dict_any},
                                bytes_type(), 1);
        case B_fs_read_text_async:
            return poly_builtin({text(), dict_any}, text(), 1);
        case B_fs_write_bytes_async:
        case B_fs_append_bytes_async:
            return poly_builtin({text(), bytes_type(), dict_any},
                                integer(), 1);
        case B_fs_write_text_async:
        case B_fs_append_text_async:
            return poly_builtin({text(), text(), dict_any},
                                integer(), 1);
        case B_fs_exists_async:
            return poly_builtin({text(), dict_any}, boolean(), 1);

        case B_io_read:
            return poly_builtin({stream_type(), integer(), dict_any},
                                type_nullable(bytes_type()), 1);
        case B_io_write:
        case B_io_write_all:
            return poly_builtin({stream_type(), bytes_type(), dict_any},
                                integer(), 1);
        case B_io_flush:
            return builtin_sig({stream_type()}, null_type());
        case B_io_close:
        case B_io_eof:
        case B_io_readable:
        case B_io_writable:
        case B_io_seekable:
            return builtin_sig({stream_type()}, boolean());
        case B_io_seek:
            return poly_builtin({stream_type(), integer(), dict_any},
                                integer(), 1);
        case B_io_tell:
            return builtin_sig({stream_type()}, integer());
        case B_io_read_exact:
            return poly_builtin({stream_type(), integer(), dict_any},
                                bytes_type(), 1);
        case B_io_read_all:
            return poly_builtin({stream_type(), dict_any}, bytes_type(), 1);
        case B_io_read_line:
            return poly_builtin({stream_type(), dict_any},
                                type_nullable(bytes_type()), 1);
        case B_io_read_text:
            return poly_builtin({stream_type(), integer(), dict_any},
                                type_nullable(text()), 1);
        case B_io_read_line_text:
            return poly_builtin({stream_type(), dict_any},
                                type_nullable(text()), 1);
        case B_io_write_text:
            return poly_builtin({stream_type(), text(), dict_any},
                                integer(), 1);
        case B_io_copy:
            return poly_builtin({stream_type(), stream_type(), dict_any},
                                integer(), 1);
        case B_io_buffered:
            return poly_builtin({stream_type(), dict_any}, stream_type(), 1);
        case B_io_read_async:
            return poly_builtin({stream_type(), integer(), dict_any},
                                type_nullable(bytes_type()), 1);
        case B_io_read_exact_async:
            return poly_builtin({stream_type(), integer(), dict_any},
                                bytes_type(), 1);
        case B_io_read_all_async:
            return poly_builtin({stream_type(), dict_any},
                                bytes_type(), 1);
        case B_io_read_line_async:
            return poly_builtin({stream_type(), dict_any},
                                type_nullable(bytes_type()), 1);
        case B_io_read_text_async:
            return poly_builtin({stream_type(), integer(), dict_any},
                                type_nullable(text()), 1);
        case B_io_read_line_text_async:
            return poly_builtin({stream_type(), dict_any},
                                type_nullable(text()), 1);
        case B_io_write_async:
            return poly_builtin({stream_type(), bytes_type(), dict_any},
                                integer(), 1);
        case B_io_write_all_async:
            return poly_builtin({stream_type(), bytes_type(), dict_any},
                                integer(), 1);
        case B_io_write_text_async:
            return poly_builtin({stream_type(), text(), dict_any},
                                integer(), 1);
        case B_io_copy_async:
            return poly_builtin({stream_type(), stream_type(), dict_any},
                                integer(), 1);
        case B_io_flush_async:
            return poly_builtin({stream_type(), dict_any},
                                null_type(), 1);
        case B_io_close_async:
            return poly_builtin({stream_type(), dict_any},
                                boolean(), 1);

        case B_fs_listdir:
        case B_fs_glob:
            return poly_builtin({text(), dict_any}, poly_list(text()), 1);
        case B_fs_mkdir:
        case B_fs_remove:
            return poly_builtin({text(), dict_any}, boolean(), 1);
        case B_fs_rename:
            return poly_builtin({text(), text(), dict_any}, null_type(), 1);
        case B_fs_copy:
            return poly_builtin({text(), text(), dict_any}, integer(), 1);
        case B_fs_stat:
            return poly_builtin({text(), dict_any},
                                poly_dict(text(), any_type()), 1);
        case B_fs_cwd:
            return builtin_sig({}, text());
        case B_fs_chdir:
            return builtin_sig({text()}, null_type());
        case B_fs_which:
            return builtin_sig({text()}, type_nullable(text()));
        case B_fs_mkdtemp:
            return poly_builtin({dict_any}, text(), 1);
        case B_fs_stat_async:
            return poly_builtin(
                {text(), dict_any},
                poly_dict(text(), any_type()), 1);
        case B_fs_listdir_async:
        case B_fs_glob_async:
            return poly_builtin({text(), dict_any},
                                poly_list(text()), 1);
        case B_fs_mkdir_async:
        case B_fs_remove_async:
            return poly_builtin({text(), dict_any}, boolean(), 1);
        case B_fs_rename_async:
            return poly_builtin({text(), text(), dict_any},
                                null_type(), 1);
        case B_fs_copy_async:
            return poly_builtin({text(), text(), dict_any},
                                integer(), 1);
        case B_fs_which_async:
            return poly_builtin({text(), dict_any},
                                type_nullable(text()), 1);
        case B_fs_mkdtemp_async:
            return poly_builtin({dict_any}, text(), 1);
        case B_fs_watch:
            return poly_builtin({text(), dict_any}, watcher_type(), 1);
        default:
            return NULL;
    }
}

} // namespace detail
} // namespace typecheck
} // namespace skein
