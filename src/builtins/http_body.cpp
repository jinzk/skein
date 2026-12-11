#include "http_body.h"

#include "builtins_io.h"
#include "eval.h"
#include "http_async.h"
#include "io_options.h"
#include "net_internal.h"
#include "symbol.h"
#include "valuetype.h"

#include <cstring>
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

namespace {

std::string request_body_describe(const void *) {
    return "<request body>";
}

const native_type request_body_type = {
    "request body", request_body_describe
};

value_t *dict_get(value_t *dict, const char *key) {
    if (!dict || dict->type != T_dict)
        return NULL;
    dict_value_t *object = (dict_value_t *)dict;
    for (size_t i = 0; i < object->payload->items.size(); ++i) {
        value_t *item_key = object->payload->items[i].first;
        if (item_key->type == T_string &&
            std::strcmp(((string_value_t *)item_key)->value, key) == 0)
            return object->payload->items[i].second;
    }
    return NULL;
}

} // namespace

value_t *new_request_body_value(std::shared_ptr<request_body> body) {
    return newuserdataval(&request_body_type, std::move(body));
}

bool get_request_body_value(value_t *value,
                            std::shared_ptr<request_body> &body) {
    if (!value || value->type != T_userdata ||
        ((userdata_value_t *)value)->meta != &request_body_type) {
        yyerror("expected a request body reader, got %s",
                typename_of(value));
        return false;
    }
    body = std::static_pointer_cast<request_body>(
        ((userdata_value_t *)value)->data);
    if (!body) {
        yyerror("invalid request body reader");
        return false;
    }
    return true;
}

value_t *http_read_body(const std::vector<value_t *> &args) {
    if (args.size() != 1 || args[0]->type != T_dict) {
        yyerror("std.http.read_body expects a request dict");
        return NULL;
    }
    value_t *reader_value = dict_get(args[0], "body_reader");
    if (!reader_value) {
        yyerror("std.http.read_body expects a streaming request body");
        return NULL;
    }
    std::shared_ptr<request_body> body;
    if (!get_request_body_value(reader_value, body))
        return NULL;
    value_t *value = NULL;
    bool done = false;
    if (!body->next(value, done)) {
        freeval(value);
        return NULL;
    }
    if (done) {
        freeval(value);
        return newnull();
    }
    return value ? value : newnull();
}
