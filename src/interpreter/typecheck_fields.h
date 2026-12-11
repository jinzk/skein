#ifndef SKI_TYPECHECK_FIELDS_H
#define SKI_TYPECHECK_FIELDS_H

#include "typecheck_types.h"

namespace ski {
namespace typecheck {

const TypeNode *unwrap_ref_type(const TypeNode *type);
const TypeNode *native_handle_field_type(const TypeNode *base_type,
                                         const char *name);

} // namespace typecheck
} // namespace ski

#endif
