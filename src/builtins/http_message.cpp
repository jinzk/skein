#include "http_message.h"

#include "builtins_io.h"
#include "eval.h"
#include "http_async.h"
#include "io_options.h"
#include "net_internal.h"
#include "runtime_context.h"
#include "symbol.h"

#include <string>
#include <utility>
#include <vector>

namespace ski {
namespace http_internal {

namespace {

using ski::builtins_internal::free_args;

value_t *call_io(int functype, std::vector<value_t *> args) {
    value_t *result = call_io_builtin(functype, args);
    free_args(args);
    return result;
}

} // namespace

bool read_message(value_t *socket, bool request, long long timeout_ms,
                  http1::message &message, bool *clean_eof,
                  bool *timed_out, value_t *on_body,
                  std::size_t max_body_bytes,
                  std::size_t max_header_bytes,
                  std::size_t max_headers) {
    if (clean_eof)
        *clean_eof = false;
    if (timed_out)
        *timed_out = false;
    http1::parser_options parser_options;
    parser_options.max_body_bytes = max_body_bytes;
    parser_options.max_header_bytes = max_header_bytes;
    parser_options.max_headers = max_headers;
    http1::parser parser(request, parser_options);
    bool sink_failed = false;
    if (on_body) {
        parser.set_body_sink([&](const char *data, std::size_t length) {
            value_t *chunk = newbytesval(std::string(data, length));
            value_t *result =
                ski_call_function(on_body, std::vector<value_t *>{chunk});
            if (!result) {
                sink_failed = true;
                return false;
            }
            freeval(result);
            return true;
        });
    }
    for (;;) {
        if (!parser.messages().empty()) {
            message = parser.messages()[0];
            return true;
        }

        std::vector<value_t *> args;
        args.push_back(dupval(socket));
        args.push_back(newintval(8192));
        args.push_back(io_timeout_options(timeout_ms));
        value_t *chunk = NULL;
        if (timed_out) {
            eval_capture_snapshot snapshot;
            eval_capture_begin(snapshot);
            chunk = call_io(B_io_read, args);
            eval_capture_result captured = eval_capture_end(snapshot);
            if (captured.failed) {
                std::string message = error_message_of(captured.error);
                freeval(captured.error);
                if (message.find("timed out") != std::string::npos) {
                    *timed_out = true;
                    return true;
                }
                yyerror("http: %s", message.c_str());
                return false;
            }
        } else {
            chunk = call_io(B_io_read, args);
        }
        if (!chunk)
            return false;

        if (chunk->type == T_null) {
            freeval(chunk);
            if (!parser.finish()) {
                if (sink_failed)
                    return false;
                if (!parser.error().empty())
                    yyerror("http: incomplete message: %s",
                            parser.error().c_str());
                else
                    yyerror("http: incomplete message");
                return false;
            }
            break;
        }
        if (chunk->type != T_bytes) {
            freeval(chunk);
            yyerror("http: read returned non-bytes");
            return false;
        }

        std::string data = ((bytes_value_t *)chunk)->value;
        freeval(chunk);
        if (!parser.execute(data)) {
            if (sink_failed)
                return false;
            yyerror("http: parse error: %s", parser.error().c_str());
            return false;
        }
    }

    if (parser.messages().empty()) {
        if (clean_eof && parser.error().empty()) {
            *clean_eof = true;
            return true;
        }
        yyerror("http: incomplete message");
        return false;
    }
    message = parser.messages()[0];
    return true;
}

bool read_message_async(value_t *socket, bool request, long long timeout_ms,
                        http1::message &message, value_t *on_body,
                        std::size_t max_body_bytes, bool *clean_eof,
                        std::size_t max_header_bytes,
                        std::size_t max_headers) {
    if (clean_eof)
        *clean_eof = false;
    http1::parser_options parser_options;
    parser_options.max_body_bytes = max_body_bytes;
    parser_options.max_header_bytes = max_header_bytes;
    parser_options.max_headers = max_headers;
    http1::parser parser(request, parser_options);
    bool sink_failed = false;
    if (on_body) {
        parser.set_body_sink([&](const char *data, std::size_t length) {
            value_t *chunk = newbytesval(std::string(data, length));
            value_t *result =
                ski_call_function(on_body, std::vector<value_t *>{chunk});
            if (!result) {
                sink_failed = true;
                return false;
            }
            freeval(result);
            return true;
        });
    }
    for (;;) {
        if (!parser.messages().empty()) {
            message = parser.messages()[0];
            return true;
        }

        std::vector<value_t *> args;
        args.push_back(dupval(socket));
        args.push_back(newintval(8192));
        args.push_back(io_timeout_options(timeout_ms));
        value_t *chunk = await_task_value(call_io(B_io_read_async, args));
        if (!chunk)
            return false;

        if (chunk->type == T_null) {
            freeval(chunk);
            if (!parser.finish()) {
                if (sink_failed)
                    return false;
                if (!parser.error().empty())
                    yyerror("http: incomplete message: %s",
                            parser.error().c_str());
                else
                    yyerror("http: incomplete message");
                return false;
            }
            break;
        }
        if (chunk->type != T_bytes) {
            freeval(chunk);
            yyerror("http: read returned non-bytes");
            return false;
        }

        std::string data = ((bytes_value_t *)chunk)->value;
        freeval(chunk);
        if (!parser.execute(data)) {
            if (sink_failed)
                return false;
            yyerror("http: parse error: %s", parser.error().c_str());
            return false;
        }
    }

    if (parser.messages().empty()) {
        if (clean_eof && parser.error().empty()) {
            *clean_eof = true;
            return true;
        }
        yyerror("http: incomplete message");
        return false;
    }
    message = parser.messages()[0];
    return true;
}

} // namespace http_internal
} // namespace ski
