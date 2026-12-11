#ifndef SKI_TYPECHECK_NARROW_H
#define SKI_TYPECHECK_NARROW_H

#include "typecheck_types.h"

namespace ski {
namespace typecheck {

const TypeNode *narrow_include(const TypeNode *type,
                               const TypeNode *pattern);
const TypeNode *narrow_exclude(const TypeNode *type,
                               const TypeNode *pattern);

} // namespace typecheck
} // namespace ski

#endif
