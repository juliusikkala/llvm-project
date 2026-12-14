//===- LowerParallelAlloca.cpp ----------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Transforms/Utils/LowerParallelAlloca.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/IR/IRBuilder.h"

using namespace llvm;

Value* llvm::lowerParallelAlloca(IntrinsicInst *ParallelAlloca)
{
  assert(ParallelAlloca->getIntrinsicID() == Intrinsic::parallel_alloca);

  auto *AnchorToken = ParallelAlloca->getArgOperand(0);
  auto *Anchor = dyn_cast<IntrinsicInst>(AnchorToken);
  assert(Anchor && Anchor->getIntrinsicID() == Intrinsic::parallel_alloca_anchor);

  auto *SizeParam = Anchor->getArgOperand(0);
  auto Alignment = cast<ConstantInt>(Anchor->getArgOperand(1))->getAlignValue();
  auto *ReturnType = ParallelAlloca->getType();
  auto *VecReturnType = dyn_cast<VectorType>(ReturnType);
  unsigned AddrSpace = ReturnType->getPointerAddressSpace();

  auto AlignmentValue = Alignment.value();

  IRBuilder<> B(ParallelAlloca);
  B.SetInsertPoint(Anchor);

  Value* ReturnValue = nullptr;
  if (VecReturnType) {
    // Vectorized, lowers to a privatized alloca
    ElementCount VectorWidth = VecReturnType->getElementCount();

    Value *AllocWidth = B.CreateElementCount(SizeParam->getType(), VectorWidth);
    auto IntWidth = cast<IntegerType>(SizeParam->getType())->getBitWidth();
    auto AlignmentMask = B.getIntN(IntWidth, AlignmentValue-1);
    auto *LaneStride = B.CreateBinOp(
      Instruction::BinaryOps::And,
      B.CreateBinOp(
        Instruction::BinaryOps::Add,
        SizeParam,
        AlignmentMask),
      B.CreateNot(AlignmentMask));

    Value *TotalAllocationSize = B.CreateBinOp(Instruction::BinaryOps::Mul, AllocWidth, LaneStride);
    auto *NewAlloca = B.Insert(new AllocaInst(B.getInt8Ty(), AddrSpace, TotalAllocationSize, Alignment));

    // Dig out per-lane addresses.
    auto *BaseAddressVector = B.CreateVectorSplat(VectorWidth, NewAlloca);

    Value *LaneOffsets = B.CreateBinOp(
      Instruction::BinaryOps::Mul,
      B.CreateStepVector(VectorType::get(B.getIntNTy(IntWidth), VectorWidth)),
      B.CreateVectorSplat(VectorWidth, LaneStride));

    ReturnValue = B.CreateInBoundsGEP(B.getInt8Ty(), BaseAddressVector, LaneOffsets);
  }
  else {
    // Non-vectorized, lowers to a normal alloca
    ReturnValue = B.Insert(new AllocaInst(B.getInt8Ty(), AddrSpace, SizeParam, Alignment));
  }

  ParallelAlloca->replaceAllUsesWith(ReturnValue);
  ParallelAlloca->eraseFromParent();
  
  // If this was the last use of the anchor, remove it.
  if (Anchor->getNumUses() == 0)
    Anchor->eraseFromParent();

  return ReturnValue;
}
