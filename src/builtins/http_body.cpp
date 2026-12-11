#include "http_body.h"

#include "builtins_io.h"
#include "eval.h"
#include "http_async.h"
#include "io_options.h"
#include "net_internal.h"
#include "symbol.h"
#include "valuetype.h"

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

void fail_pull_body(http1_pull_body *body, const std::string &message) {
    body->failed = true;
    body->error = message;
    yyerror("std.server: %s", message.c_str());
}

bool read_pull_body_chunk(http1_pull_body *body) {
    std::vector<value_t *> args;
    args.push_back(dupval(body->stream));
    args.push_back(newintval(8192));
    args.push_back(io_timeout_options(body->timeout_ms));
    value_t *chunk = await_task_value(call_io(B_io_read_async, args));
    if (!chunk)
        return false;

    if (chunk->type == T_null) {
        freeval(chunk);
        if (!body->parser.finish()) {
            std::string message = body->parser.error().empty()
                                      ? "incomplete request body"
                                      : body->parser.error();
            fail_pull_body(body, message);
            return false;
        }
        if (body->parser.messages().empty()) {
            fail_pull_body(body, "incomplete request body");
            return false;
        }
        body->complete = true;
        return true;
    }
    if (chunk->type != T_bytes) {
        freeval(chunk);
        fail_pull_body(body, "read returned non-bytes");
        return false;
    }

    std::string data = ((bytes_value_t *)chunk)->value;
    freeval(chunk);
    if (!body->parser.execute(data)) {
        std::string message = body->parser.error().empty()
                                  ? "request parse error"
                                  : body->parser.error();
        fail_pull_body(body, message);
        return false;
    }
    if (!body->parser.messages().empty())
        body->complete = true;
    return true;
}

} // namespace

http1_pull_body::http1_pull_body(value_t *socket, long long timeout,
                                 const http1::parser_options &options)
    : stream(dupval(socket)), parser(true, options), timeout_ms(timeout) {
    parser.set_body_sink([this](const char *data, std::size_t length) {
        chunks.push_back(std::string(data, length));
        return true;
    });
}

http1_pull_body::~http1_pull_body() {
    freeval(stream);
    stream = NULL;
}

bool http1_pull_body::next(value_t *&value, bool &done) {
    done = false;
    while (chunks.empty()) {
        if (failed) {
            yyerror("std.server: %s", error.c_str());
            return false;
        }
        if (complete) {
            done = true;
            value = newnull();
            return true;
        }
        if (!read_pull_body_chunk(this))
            return false;
    }
    value = newbytesval(std::move(chunks.front()));
    chunks.pop_front();
    return true;
}

bool read_request_headers_async(
    value_t *socket, long long timeout_ms, http1::message &message,
    std::shared_ptr<http1_pull_body> &body, bool *clean_eof,
    const http1::parser_options &options) {
    if (clean_eof)
        *clean_eof = false;
    body = std::make_shared<http1_pull_body>(socket, timeout_ms, options);
    for (;;) {
        if (!body->parser.messages().empty()) {
            message = body->parser.messages()[0];
            body->complete = true;
            return true;
        }
        if (body->parser.headers_complete()) {
            message = body->parser.current_message();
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
            if (!body->parser.finish()) {
                yyerror("http: incomplete message: %s",
                        body->parser.error().c_str());
                return false;
            }
            if (body->parser.messages().empty()) {
                if (clean_eof && body->parser.error().empty()) {
                    *clean_eof = true;
                    return false;
                }
                yyerror("http: incomplete message");
                return false;
            }
            message = body->parser.messages()[0];
            body->complete = true;
            return true;
        }
        if (chunk->type != T_bytes) {
            freeval(chunk);
            yyerror("http: read returned non-bytes");
            return false;
        }

        std::string data = ((bytes_value_t *)chunk)->value;
        freeval(chunk);
        if (!body->parser.execute(data)) {
            yyerror("http: parse error: %s", body->parser.error().c_str());
            return false;
        }
    }
}

void drain_http1_pull_body(const std::shared_ptr<http1_pull_body> &body) {
    if (!body || body->complete || body->failed)
        return;
    eval_capture_snapshot snapshot;
    eval_capture_begin(snapshot);
    for (;;) {
        value_t *chunk = NULL;
        bool done = false;
        if (!body->next(chunk, done)) {
            freeval(chunk);
            break;
        }
        freeval(chunk);
        if (done || body->complete || body->failed)
            break;
    }
    eval_capture_result captured = eval_capture_end(snapshot);
    freeval(captured.error);
}

} // namespace http_internal
} // namespace ski
