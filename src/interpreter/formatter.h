#ifndef SKEIN_FORMATTER_H
#define SKEIN_FORMATTER_H

#include <cstddef>
#include <string>

namespace skein {
namespace formatter {

struct FormatOptions {
    /* Maximum display width before comma/semicolon-separated groups are
     * wrapped.  Zero disables automatic wrapping. */
    std::size_t max_width = 100;
};

/*
 * Format decoded UTF-8 Skein source.  Only trivia (whitespace, comments and
 * line breaks) is changed; every semantic token keeps its raw spelling.
 *
 * Returns false and fills `error` when the input cannot be tokenized or when
 * the formatter detects that the token stream would change.
 */
bool format_source(const std::string &source, std::string &formatted,
                    std::string &error,
                    const FormatOptions &options = FormatOptions{});

} // namespace formatter
} // namespace skein

#endif
