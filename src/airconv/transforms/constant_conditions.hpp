#pragma once

#include "../airconv_public.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/IR/Module.h"
#include <vector>

namespace dxmt {

std::vector<SM50_CONSTANT_CONDITION> findConstantConditions(llvm::Module &M);

bool fixConstantConditions(llvm::Module &M, llvm::ArrayRef<SM50_CONSTANT_CONDITION> Conditions);

} // namespace dxmt
