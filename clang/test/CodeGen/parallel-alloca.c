// RUN: %clang_cc1 -triple=x86_64-unknown-linux-gnu -emit-llvm %s -o - | FileCheck %s

// Regression test for llvm/llvm-project#179272.
//
// When vectorizing a loop, an alloca backing a local variable must not be
// shared across lanes. Normally, this would be caught by checking for memory
// dependencies between iterations, but that is disable with
// `loop vectorize(assume_safety)`.
//
// Hence, a vectorizable `parallel_alloca` is generated instead, which produces
// a unique address for each vector lane.

void foo(int *A, long n) {
// CHECK-LABEL: define {{.*}}@foo(
// CHECK: entry:
// CHECK: [[ANCHOR:%[^ ]+]] = call token @llvm.parallel_alloca_anchor.i64.i64(i64 16, i64 {{[0-9]+}}), !llvm.access.group {{.*}}
// CHECK: [[PTR:%[^ ]+]] = call ptr @llvm.parallel_alloca.p0(token [[ANCHOR]]), !llvm.access.group {{.*}}
// CHECK: getelementptr inbounds [4 x i32], ptr [[PTR]], i64 0, i64 0
#pragma clang loop vectorize(assume_safety)
  for (long i = 0; i < n; i++) {
    int t[4];
    t[0] = (int)i;
    A[i] = t[0];
  }
}

// CHECK: declare token @llvm.parallel_alloca_anchor.i64.i64(i64 immarg, i64 immarg)
// CHECK: declare {{.*}}ptr @llvm.parallel_alloca.p0(token)
