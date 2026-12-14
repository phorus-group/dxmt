#include "constant_conditions.hpp"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Operator.h"
#include <optional>

using namespace llvm;

namespace dxmt {

namespace {

constexpr unsigned kConstantAddressSpace = 2;

struct Source {
  uint32_t Buffer;
  uint32_t Value;
};

std::optional<Source>
findLoadSource(LoadInst *Load, unsigned Element) {
  auto *Scalar = Load->getType()->getScalarType();
  if (Load->isVolatile() || !(Scalar->isIntegerTy(32) || Scalar->isFloatTy()))
    return {};
  auto &Layout = Load->getModule()->getDataLayout();
  APInt Offset(Layout.getIndexTypeSizeInBits(Load->getPointerOperandType()), 0);
  auto *Base = Load->getPointerOperand()->stripAndAccumulateConstantOffsets(Layout, Offset, true);
  auto *Pointer = dyn_cast<LoadInst>(Base);
  if (!Pointer || Pointer->getType()->getPointerAddressSpace() != kConstantAddressSpace)
    return {};
  auto *Pointee = dyn_cast<FixedVectorType>(Pointer->getType()->getNonOpaquePointerElementType());
  if (!Pointee || Pointee->getNumElements() != 4 || !Pointee->getElementType()->isIntegerTy(32))
    return {};
  auto *Entry = dyn_cast<GEPOperator>(Pointer->getPointerOperand());
  if (!Entry || !isa<Argument>(Entry->getPointerOperand()) || Entry->getNumIndices() != 2)
    return {};
  auto *First = dyn_cast<ConstantInt>(Entry->getOperand(1)), *Index = dyn_cast<ConstantInt>(Entry->getOperand(2));
  if (!First || !First->isZero() || !Index)
    return {};
  auto Bytes = Offset.getSExtValue() + int64_t(Element) * 4;
  if (Bytes < 0 || Bytes % 4 || Bytes >= 65536)
    return {};
  return Source{uint32_t(Index->getZExtValue()), uint32_t(Bytes / 4)};
}

std::optional<Source>
findSource(Value *V, unsigned Element = 0) {
  for (unsigned Depth = 0; Depth < 16; Depth++) {
    if (auto *Constant = dyn_cast<llvm::Constant>(V)) {
      if (V->getType()->isVectorTy())
        Constant = Constant->getAggregateElement(Element);
      if (auto *Int = dyn_cast_or_null<ConstantInt>(Constant); Int && Int->getBitWidth() == 32)
        return Source{SM50_CONSTANT_CONDITION_NUMBER, uint32_t(Int->getZExtValue())};
      if (auto *Float = dyn_cast_or_null<ConstantFP>(Constant); Float && Float->getType()->isFloatTy())
        return Source{SM50_CONSTANT_CONDITION_NUMBER, uint32_t(Float->getValueAPF().bitcastToAPInt().getZExtValue())};
      return {};
    }
    if (auto *Load = dyn_cast<LoadInst>(V))
      return findLoadSource(Load, Element);
    if (auto *Cast = dyn_cast<BitCastInst>(V)) {
      if (Cast->getSrcTy()->getScalarSizeInBits() != 32 || Cast->getDestTy()->getScalarSizeInBits() != 32)
        return {};
      V = Cast->getOperand(0);
    } else if (auto *Extract = dyn_cast<ExtractElementInst>(V)) {
      auto *Index = dyn_cast<ConstantInt>(Extract->getIndexOperand());
      if (!Index || Index->getZExtValue() >= cast<FixedVectorType>(Extract->getVectorOperandType())->getNumElements())
        return {};
      Element = Index->getZExtValue();
      V = Extract->getVectorOperand();
    } else if (auto *Shuffle = dyn_cast<ShuffleVectorInst>(V)) {
      int Index = Shuffle->getMaskValue(Element);
      int Count = cast<FixedVectorType>(Shuffle->getOperand(0)->getType())->getNumElements();
      if (Index < 0)
        return {};
      Element = Index % Count;
      V = Shuffle->getOperand(Index / Count);
    } else if (auto *Insert = dyn_cast<InsertElementInst>(V)) {
      auto *Index = dyn_cast<ConstantInt>(Insert->getOperand(2));
      if (!Index)
        return {};
      if (Index->getZExtValue() == Element) {
        V = Insert->getOperand(1);
        Element = 0;
      } else {
        V = Insert->getOperand(0);
      }
    } else {
      return {};
    }
  }
  return {};
}

bool
reachesBranch(Instruction *I) {
  SmallVector<Instruction *, 16> Pending{I};
  SmallPtrSet<Instruction *, 16> Seen;
  while (!Pending.empty()) {
    auto *Next = Pending.pop_back_val();
    if (!Seen.insert(Next).second)
      continue;
    for (auto *U : Next->users()) {
      if (isa<BranchInst>(U))
        return true;
      auto *User = dyn_cast<Instruction>(U);
      if (User && User->getType()->isIntegerTy(1) && (isa<BinaryOperator>(User) || isa<SelectInst>(User)))
        Pending.push_back(User);
    }
  }
  return false;
}

std::optional<SM50_CONSTANT_CONDITION>
describe(CmpInst *Compare) {
  if (Compare->getType()->isVectorTy())
    return {};
  auto Left = findSource(Compare->getOperand(0));
  auto Right = findSource(Compare->getOperand(1));
  if (!Left || !Right)
    return {};
  if (Left->Buffer == SM50_CONSTANT_CONDITION_NUMBER && Right->Buffer == SM50_CONSTANT_CONDITION_NUMBER)
    return {};
  return SM50_CONSTANT_CONDITION{uint32_t(Compare->getPredicate()), {Left->Buffer, Right->Buffer},
                                 {Left->Value, Right->Value}, 0};
}

bool
isSame(const SM50_CONSTANT_CONDITION &A, const SM50_CONSTANT_CONDITION &B) {
  return A.Predicate == B.Predicate && A.Buffer[0] == B.Buffer[0] && A.Buffer[1] == B.Buffer[1] &&
         A.Value[0] == B.Value[0] && A.Value[1] == B.Value[1];
}

} // namespace

std::vector<SM50_CONSTANT_CONDITION>
findConstantConditions(Module &M) {
  std::vector<SM50_CONSTANT_CONDITION> Found;
  for (auto &F : M)
    for (auto &I : instructions(F)) {
      auto *Compare = dyn_cast<CmpInst>(&I);
      if (!Compare || !reachesBranch(Compare))
        continue;
      auto Condition = describe(Compare);
      if (Condition && none_of(Found, [&](auto &Other) { return isSame(Other, *Condition); }))
        Found.push_back(*Condition);
    }
  return Found;
}

bool
fixConstantConditions(Module &M, ArrayRef<SM50_CONSTANT_CONDITION> Conditions) {
  bool Changed = false;
  for (auto &F : M)
    for (auto &I : instructions(F)) {
      auto *Compare = dyn_cast<CmpInst>(&I);
      if (!Compare)
        continue;
      auto Condition = describe(Compare);
      if (!Condition)
        continue;
      for (auto &Known : Conditions) {
        if (!isSame(Known, *Condition))
          continue;
        Compare->replaceAllUsesWith(ConstantInt::getBool(Compare->getType(), Known.IsTrue));
        Changed = true;
        break;
      }
    }
  return Changed;
}

} // namespace dxmt
