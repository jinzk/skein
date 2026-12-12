#ifndef SKI_PACKAGE_STD_H
#define SKI_PACKAGE_STD_H

#include <string>

struct value_t;

void bind_std_member(const std::string &name, value_t *namespace_value);

bool package_install_std_native_aliases_impl(value_t *root,
                                             std::string &error);
bool package_install_std_script_placeholders_impl(value_t *root,
                                                  std::string &error);
bool package_ensure_std_namespace(std::string &error);
void package_install_default_std_impl();

const char *package_embedded_source(const std::string &dotted);
value_t *package_dict_lookup_string(const struct dict_value_t *dict,
                                    const std::string &key);
std::string package_builtin_std_key();
bool package_parse_source_for_std(
    const std::string &source_text, const std::string &source_name,
    const std::string &expected_name, const std::string &package_name,
    value_t *&result, std::string &error);

#endif
