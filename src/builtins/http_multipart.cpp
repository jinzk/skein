#include "http_multipart.h"

#include "ast.h"
#include "builtin_ids.h"
#include "http.h"
#include "valuetype.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

struct multipart_limits {
    long long max_parts = 256;
    long long max_fields = 128;
    long long max_files = 128;
    long long max_field_bytes = 1024 * 1024;
    long long max_file_bytes = 16 * 1024 * 1024;
    long long max_header_bytes = 16 * 1024;
};

static struct value_t *dict_get(struct value_t *dict, const char *key) {
    if (!dict || dict->type != T_dict || !key)
        return nullptr;
    for (const auto &item : ((dict_value_t *)dict)->payload->items) {
        if (!item.first || item.first->type != T_string)
            continue;
        const char *name = ((string_value_t *)item.first)->value;
        if (name && std::string(name) == key)
            return item.second;
    }
    return nullptr;
}

static void dict_set(struct value_t *dict, const std::string &key,
                     struct value_t *value) {
    if (!dict || dict->type != T_dict) {
        freeval(value);
        return;
    }
    dict_value_t *object = (dict_value_t *)dict;
    for (auto &item : object->payload->items) {
        if (item.first && item.first->type == T_string &&
            std::string(((string_value_t *)item.first)->value) == key) {
            freeval(item.second);
            item.second = value;
            return;
        }
    }
    object->payload->items.push_back(
        std::make_pair(newstrval(key.c_str()), value));
}

static void list_push(struct value_t *list, struct value_t *value) {
    if (!list || list->type != T_list) {
        freeval(value);
        return;
    }
    ((list_value_t *)list)->payload->items.push_back(value);
}

static bool read_int_option(struct value_t *options, const char *key,
                            long long minimum, long long &out) {
    struct value_t *value = dict_get(options, key);
    if (!value)
        return true;
    if (value->type != T_int || ((int_value_t *)value)->value < minimum) {
        yyerror("std.http.multipart %s must be an integer >= %lld",
                key, minimum);
        return false;
    }
    out = ((int_value_t *)value)->value;
    return true;
}

static std::string trim_ascii(const std::string &text) {
    std::size_t begin = 0;
    while (begin < text.size() &&
           std::isspace((unsigned char)text[begin]))
        ++begin;
    std::size_t end = text.size();
    while (end > begin &&
           std::isspace((unsigned char)text[end - 1]))
        --end;
    return text.substr(begin, end - begin);
}

static std::string lower_ascii(const std::string &text) {
    std::string out = text;
    for (char &ch : out)
        ch = (char)std::tolower((unsigned char)ch);
    return out;
}

static bool is_token_char(unsigned char ch) {
    return std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' ||
           ch == '!';
}

struct parameter_list {
    std::string main;
    std::vector<std::pair<std::string, std::string>> params;
};

static bool parse_parameters(const std::string &value,
                             parameter_list &out) {
    std::size_t i = 0;
    const std::size_t n = value.size();
    while (i < n && std::isspace((unsigned char)value[i]))
        ++i;
    const std::size_t main_begin = i;
    while (i < n && value[i] != ';')
        ++i;
    out.main = trim_ascii(value.substr(main_begin, i - main_begin));
    while (i < n) {
        while (i < n && (value[i] == ';' ||
                         std::isspace((unsigned char)value[i])))
            ++i;
        if (i >= n)
            break;
        const std::size_t name_begin = i;
        while (i < n && is_token_char((unsigned char)value[i]))
            ++i;
        std::string name =
            lower_ascii(value.substr(name_begin, i - name_begin));
        while (i < n && std::isspace((unsigned char)value[i]))
            ++i;
        if (i >= n || value[i] != '=') {
            if (i < n && value[i] != ';')
                ++i;
            continue;
        }
        ++i;
        while (i < n && std::isspace((unsigned char)value[i]))
            ++i;
        std::string parameter;
        if (i < n && value[i] == '"') {
            ++i;
            while (i < n) {
                const char ch = value[i++];
                if (ch == '\\' && i < n) {
                    parameter.push_back(value[i++]);
                    continue;
                }
                if (ch == '"')
                    break;
                parameter.push_back(ch);
            }
        } else {
            const std::size_t value_begin = i;
            while (i < n && value[i] != ';')
                ++i;
            parameter = trim_ascii(
                value.substr(value_begin, i - value_begin));
        }
        if (!name.empty())
            out.params.push_back(std::make_pair(name, parameter));
    }
    return true;
}

static const std::string *find_parameter(const parameter_list &parsed,
                                         const char *name) {
    for (const auto &entry : parsed.params) {
        if (entry.first == name)
            return &entry.second;
    }
    return nullptr;
}

static bool has_parameter(const parameter_list &parsed, const char *name) {
    return find_parameter(parsed, name) != nullptr;
}

static bool read_content_disposition(const std::string &line,
                                    std::string &name,
                                    std::string &filename,
                                    bool &has_filename) {
    parameter_list parsed;
    if (!parse_parameters(line, parsed))
        return false;
    if (lower_ascii(trim_ascii(parsed.main)) != "form-data")
        return false;
    const std::string *field_name = find_parameter(parsed, "name");
    if (!field_name)
        return false;
    name = *field_name;
    has_filename = has_parameter(parsed, "filename");
    if (has_filename) {
        filename = *find_parameter(parsed, "filename");
    } else {
        filename.clear();
    }
    return true;
}

static void append_field(struct value_t *fields, const std::string &name,
                         const std::string &text) {
    struct value_t *item = newstrval(text.c_str());
    struct value_t *existing = dict_get(fields, name.c_str());
    if (!existing) {
        dict_set(fields, name, item);
        return;
    }
    if (existing->type == T_list) {
        list_push(existing, item);
        return;
    }
    struct value_t *list = (struct value_t *)newlistval();
    list_push(list, dupval(existing));
    list_push(list, item);
    dict_set(fields, name, list);
}

static struct value_t *parse_multipart(struct value_t *body_value,
                                       struct value_t *content_type_value,
                                       struct value_t *options);
static struct value_t *parse_request_multipart(struct value_t *request,
                                               struct value_t *options);

} // namespace

struct value_t *call_http_multipart_builtin(
    int functype, const std::vector<struct value_t *> &args) {
    switch (functype) {
        case B_http_multipart: {
            if (args.empty()) {
                yyerror("std.http.multipart expects a request or body");
                return nullptr;
            }
            if (args[0] && args[0]->type == T_dict) {
                if (args.size() > 2) {
                    yyerror("std.http.multipart request form expects "
                            "request and optional options");
                    return nullptr;
                }
                struct value_t *options =
                    args.size() == 2 ? args[1] : nullptr;
                return parse_request_multipart(args[0], options);
            }
            if (args.size() < 2 || args.size() > 3) {
                yyerror("std.http.multipart expects body, content type "
                        "and optional options");
                return nullptr;
            }
            struct value_t *options =
                args.size() == 3 ? args[2] : nullptr;
            return parse_multipart(args[0], args[1], options);
        }
        default:
            yyerror("unknown web body function");
            return nullptr;
    }
}

namespace {

static struct value_t *parse_multipart(struct value_t *body_value,
                                       struct value_t *content_type_value,
                                       struct value_t *options) {
    if (!body_value || body_value->type != T_bytes) {
        yyerror("std.http.multipart body must be bytes");
        return nullptr;
    }
    if (!content_type_value || content_type_value->type != T_string) {
        yyerror("std.http.multipart content type must be a string");
        return nullptr;
    }
    if (options && options->type != T_dict) {
        yyerror("std.http.multipart options must be a dict");
        return nullptr;
    }

    const std::string &body = ((bytes_value_t *)body_value)->value.read();
    const std::string content_type =
        ((string_value_t *)content_type_value)->value;
    parameter_list type_params;
    parse_parameters(content_type, type_params);
    if (lower_ascii(trim_ascii(type_params.main)) != "multipart/form-data") {
        yyerror("std.http.multipart expects multipart/form-data");
        return nullptr;
    }
    const std::string *boundary = find_parameter(type_params, "boundary");
    if (!boundary || boundary->empty()) {
        yyerror("std.http.multipart missing boundary");
        return nullptr;
    }

    multipart_limits limits;
    if (!read_int_option(options, "max_parts", 1, limits.max_parts) ||
        !read_int_option(options, "max_fields", 1, limits.max_fields) ||
        !read_int_option(options, "max_files", 1, limits.max_files) ||
        !read_int_option(options, "max_field_bytes", 0,
                         limits.max_field_bytes) ||
        !read_int_option(options, "max_file_bytes", 0,
                         limits.max_file_bytes) ||
        !read_int_option(options, "max_header_bytes", 0,
                         limits.max_header_bytes))
        return nullptr;

    const std::string delimiter = "--" + *boundary;
    std::size_t position = body.find(delimiter);
    if (position == std::string::npos) {
        yyerror("std.http.multipart boundary not found");
        return nullptr;
    }

    struct value_t *result = (struct value_t *)newdictval();
    struct value_t *fields = (struct value_t *)newdictval();
    struct value_t *files = (struct value_t *)newlistval();
    dict_set(result, "fields", fields);
    dict_set(result, "files", files);

    long long part_count = 0;
    long long field_count = 0;
    long long file_count = 0;

    position += delimiter.size();
    while (true) {
        if (position + 2 > body.size()) {
            freeval(result);
            yyerror("std.http.multipart truncated body");
            return nullptr;
        }
        if (body.compare(position, 2, "--") == 0) {
            break;
        }
        if (body.compare(position, 2, "\r\n") != 0) {
            freeval(result);
            yyerror("std.http.multipart malformed boundary");
            return nullptr;
        }
        position += 2;

        const std::size_t headers_end = body.find("\r\n\r\n", position);
        if (headers_end == std::string::npos) {
            freeval(result);
            yyerror("std.http.multipart missing part headers");
            return nullptr;
        }
        const std::size_t headers_size = headers_end - position;
        if ((long long)headers_size > limits.max_header_bytes) {
            freeval(result);
            yyerror("std.http.multipart part headers too large");
            return nullptr;
        }

        std::string field_name;
        std::string filename;
        bool has_filename = false;
        bool has_disposition = false;
        std::string part_content_type;
        std::size_t line_start = position;
        while (line_start < headers_end) {
            std::size_t line_end = body.find("\r\n", line_start);
            if (line_end == std::string::npos || line_end > headers_end)
                line_end = headers_end;
            const std::string line =
                body.substr(line_start, line_end - line_start);
            const std::size_t colon = line.find(':');
            if (colon == std::string::npos) {
                freeval(result);
                yyerror("std.http.multipart malformed part header");
                return nullptr;
            }
            const std::string header_name =
                lower_ascii(trim_ascii(line.substr(0, colon)));
            const std::string header_value =
                trim_ascii(line.substr(colon + 1));
            if (header_name == "content-disposition") {
                if (!read_content_disposition(header_value, field_name,
                                              filename, has_filename)) {
                    freeval(result);
                    yyerror("std.http.multipart invalid "
                            "content-disposition");
                    return nullptr;
                }
                has_disposition = true;
            } else if (header_name == "content-type") {
                part_content_type = header_value;
            }
            if (line_end == headers_end)
                break;
            line_start = line_end + 2;
        }
        if (!has_disposition || field_name.empty()) {
            freeval(result);
            yyerror("std.http.multipart part missing name");
            return nullptr;
        }

        const std::size_t content_start = headers_end + 4;
        const std::string marker = "\r\n" + delimiter;
        const std::size_t next = body.find(marker, content_start);
        if (next == std::string::npos) {
            freeval(result);
            yyerror("std.http.multipart missing final boundary");
            return nullptr;
        }
        const std::string part_content =
            body.substr(content_start, next - content_start);

        ++part_count;
        if (part_count > limits.max_parts) {
            freeval(result);
            yyerror("std.http.multipart too many parts");
            return nullptr;
        }

        if (has_filename) {
            ++file_count;
            if (file_count > limits.max_files) {
                freeval(result);
                yyerror("std.http.multipart too many files");
                return nullptr;
            }
            if ((long long)part_content.size() > limits.max_file_bytes) {
                freeval(result);
                yyerror("std.http.multipart file too large");
                return nullptr;
            }
            struct value_t *file = (struct value_t *)newdictval();
            dict_set(file, "name", newstrval(field_name.c_str()));
            dict_set(file, "filename", newstrval(filename.c_str()));
            dict_set(file, "content_type",
                     newstrval(part_content_type.c_str()));
            dict_set(file, "data", newbytesval(part_content));
            dict_set(file, "size",
                     newintval((long long)part_content.size()));
            list_push(files, file);
        } else {
            ++field_count;
            if (field_count > limits.max_fields) {
                freeval(result);
                yyerror("std.http.multipart too many fields");
                return nullptr;
            }
            if ((long long)part_content.size() > limits.max_field_bytes) {
                freeval(result);
                yyerror("std.http.multipart field too large");
                return nullptr;
            }
            append_field(fields, field_name, part_content);
        }

        position = next + marker.size();
    }

    return result;
}

static struct value_t *parse_request_multipart(struct value_t *request,
                                               struct value_t *options) {
    if (options && options->type != T_dict) {
        yyerror("std.http.multipart options must be a dict");
        return nullptr;
    }
    long long limit = 16 * 1024 * 1024;
    if (!read_int_option(options, "max_bytes", 0, limit))
        return nullptr;

    std::string data;
    struct value_t *body = dict_get(request, "body");
    if (body && body->type == T_bytes) {
        data = ((bytes_value_t *)body)->value.read();
    } else if (body && body->type == T_string) {
        data = ((string_value_t *)body)->value;
    } else if (body && body->type != T_null) {
        yyerror("std.http.multipart req.body must be bytes");
        return nullptr;
    }

    if (data.empty()) {
        struct value_t *reader_value = dict_get(request, "body_reader");
        if (reader_value) {
            std::shared_ptr<request_body> reader;
            if (!get_request_body_value(reader_value, reader))
                return nullptr;
            while (true) {
                struct value_t *chunk = nullptr;
                bool done = false;
                if (!reader->next(chunk, done)) {
                    freeval(chunk);
                    return nullptr;
                }
                if (done) {
                    freeval(chunk);
                    break;
                }
                if (!chunk || chunk->type != T_bytes) {
                    freeval(chunk);
                    yyerror("std.http.multipart body chunks must be bytes");
                    return nullptr;
                }
                data += ((bytes_value_t *)chunk)->value.read();
                freeval(chunk);
                if ((long long)data.size() > limit) {
                    yyerror("std.http.multipart body exceeds max_bytes");
                    return nullptr;
                }
            }
        }
    }
    if ((long long)data.size() > limit) {
        yyerror("std.http.multipart body exceeds max_bytes");
        return nullptr;
    }

    struct value_t *content_type = nullptr;
    struct value_t *headers = dict_get(request, "headers");
    struct value_t *header =
        headers ? dict_get(headers, "content-type") : nullptr;
    if (header && header->type == T_string)
        content_type = dupval(header);
    else
        content_type = newstrval("");

    struct value_t *body_value = newbytesval(std::move(data));
    struct value_t *result =
        parse_multipart(body_value, content_type, options);
    freeval(body_value);
    freeval(content_type);
    return result;
}

} // namespace
