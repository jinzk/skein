#ifndef SKI_TYPECHECK_COMPOUND_H
#define SKI_TYPECHECK_COMPOUND_H

#include "typecheck_types.h"

#include <string>

namespace ski {
namespace typecheck {

bool compound_type_known(const TypeNode *type);
bool compound_number(const TypeNode *type);
bool compound_chars(const TypeNode *type);
bool compound_sequence(const TypeNode *type);
const TypeNode *compound_number_result(const TypeNode *left,
                                       const TypeNode *right);
const TypeNode *compound_sequence_element(const TypeNode *type);
const TypeNode *compound_sequence_result(const TypeNode *left,
                                         const TypeNode *right);
const TypeNode *compound_result_type(int op, const TypeNode *left,
                                     const TypeNode *right, bool &invalid,
                                     std::string &message);

} // namespace typecheck
} // namespace ski

#endif
