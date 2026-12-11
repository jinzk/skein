#ifndef SKI_TYPECHECK_FIELDS_H
#define SKI_TYPECHECK_FIELDS_H

#include "typecheck_types.h"
#include "typecheck_state.h"

#include <string>
#include <unordered_map>

namespace ski {
namespace typecheck {

using StaticTypeMap = std::unordered_map<std::string, detail::StaticTypeInfo>;


const TypeNode *unwrap_ref_type(const TypeNode *type);
const TypeNode *native_handle_field_type(const TypeNode *base_type,
                                         const char *name);
detail::StaticTypeInfo *find_static_info(StaticTypeMap &types,
                                 const TypeNode *type);
const TypeNode *static_field_type(StaticTypeMap &types,
                                  const TypeNode *type,
                                  const char *field);

} // namespace typecheck
} // namespace ski

#endif
