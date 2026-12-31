/* EigenKleid: the functions of BLAS for MEX files. */
/* SPDX-License-Identifier: MPL-2.0 */
/* The counts are ptrdiff_t, as MEX files expect, and are given to a BLAS library with counts of int, which each system
 * has. Link with -lmwblas. The functions of complex numbers take the interleaved layout; those that return a complex
 * number are left out, because compilers differ in how they do it. */
#ifndef EigenKleid_mex_blas_H
#define EigenKleid_mex_blas_H

#include <limits.h>
#include <math.h>
#include <stddef.h>

#include "mex.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline int eigenkleid_blas_int(const ptrdiff_t* n) {
  if (*n > INT_MAX || *n < -INT_MAX)
    mexErrMsgIdAndTxt("EigenKleid:mex:blasSize", "The BLAS library cannot take a count of more than 2147483647");
  return (int)*n;
}

void saxpy_(const int* n, const float* a, const float* x, const int* incx, float* y, const int* incy);
static inline void eigenkleid_saxpy(const ptrdiff_t* n, const float* a, const float* x, const ptrdiff_t* incx, float* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  saxpy_(&n_, a, x, &incx_, y, &incy_);
}
#define saxpy eigenkleid_saxpy

void scopy_(const int* n, const float* x, const int* incx, float* y, const int* incy);
static inline void eigenkleid_scopy(const ptrdiff_t* n, const float* x, const ptrdiff_t* incx, float* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  scopy_(&n_, x, &incx_, y, &incy_);
}
#define scopy eigenkleid_scopy

void sswap_(const int* n, float* x, const int* incx, float* y, const int* incy);
static inline void eigenkleid_sswap(const ptrdiff_t* n, float* x, const ptrdiff_t* incx, float* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  sswap_(&n_, x, &incx_, y, &incy_);
}
#define sswap eigenkleid_sswap

void sscal_(const int* n, const float* a, float* x, const int* incx);
static inline void eigenkleid_sscal(const ptrdiff_t* n, const float* a, float* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  sscal_(&n_, a, x, &incx_);
}
#define sscal eigenkleid_sscal

void sgemv_(const char* trans, const int* m, const int* n, const float* alpha, const float* a, const int* lda,
            const float* x, const int* incx, const float* beta, float* y, const int* incy);
static inline void eigenkleid_sgemv(const char* trans, const ptrdiff_t* m, const ptrdiff_t* n, const float* alpha,
                                    const float* a, const ptrdiff_t* lda, const float* x, const ptrdiff_t* incx,
                                    const float* beta, float* y, const ptrdiff_t* incy) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  sgemv_(trans, &m_, &n_, alpha, a, &lda_, x, &incx_, beta, y, &incy_);
}
#define sgemv eigenkleid_sgemv

void sger_(const int* m, const int* n, const float* alpha, const float* x, const int* incx, const float* y,
           const int* incy, float* a, const int* lda);
static inline void eigenkleid_sger(const ptrdiff_t* m, const ptrdiff_t* n, const float* alpha, const float* x,
                                   const ptrdiff_t* incx, const float* y, const ptrdiff_t* incy, float* a,
                                   const ptrdiff_t* lda) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx),
            incy_ = eigenkleid_blas_int(incy), lda_ = eigenkleid_blas_int(lda);
  sger_(&m_, &n_, alpha, x, &incx_, y, &incy_, a, &lda_);
}
#define sger eigenkleid_sger

void ssymv_(const char* uplo, const int* n, const float* alpha, const float* a, const int* lda, const float* x,
            const int* incx, const float* beta, float* y, const int* incy);
static inline void eigenkleid_ssymv(const char* uplo, const ptrdiff_t* n, const float* alpha, const float* a,
                                    const ptrdiff_t* lda, const float* x, const ptrdiff_t* incx, const float* beta,
                                    float* y, const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx),
            incy_ = eigenkleid_blas_int(incy);
  ssymv_(uplo, &n_, alpha, a, &lda_, x, &incx_, beta, y, &incy_);
}
#define ssymv eigenkleid_ssymv

void strmv_(const char* uplo, const char* trans, const char* diag, const int* n, const float* a, const int* lda,
            float* x, const int* incx);
static inline void eigenkleid_strmv(const char* uplo, const char* trans, const char* diag, const ptrdiff_t* n,
                                    const float* a, const ptrdiff_t* lda, float* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx);
  strmv_(uplo, trans, diag, &n_, a, &lda_, x, &incx_);
}
#define strmv eigenkleid_strmv

void strsv_(const char* uplo, const char* trans, const char* diag, const int* n, const float* a, const int* lda,
            float* x, const int* incx);
static inline void eigenkleid_strsv(const char* uplo, const char* trans, const char* diag, const ptrdiff_t* n,
                                    const float* a, const ptrdiff_t* lda, float* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx);
  strsv_(uplo, trans, diag, &n_, a, &lda_, x, &incx_);
}
#define strsv eigenkleid_strsv

void sgemm_(const char* transa, const char* transb, const int* m, const int* n, const int* k, const float* alpha,
            const float* a, const int* lda, const float* b, const int* ldb, const float* beta, float* c,
            const int* ldc);
static inline void eigenkleid_sgemm(const char* transa, const char* transb, const ptrdiff_t* m, const ptrdiff_t* n,
                                    const ptrdiff_t* k, const float* alpha, const float* a, const ptrdiff_t* lda,
                                    const float* b, const ptrdiff_t* ldb, const float* beta, float* c,
                                    const ptrdiff_t* ldc) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k),
            lda_ = eigenkleid_blas_int(lda), ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  sgemm_(transa, transb, &m_, &n_, &k_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define sgemm eigenkleid_sgemm

void ssymm_(const char* side, const char* uplo, const int* m, const int* n, const float* alpha, const float* a,
            const int* lda, const float* b, const int* ldb, const float* beta, float* c, const int* ldc);
static inline void eigenkleid_ssymm(const char* side, const char* uplo, const ptrdiff_t* m, const ptrdiff_t* n,
                                    const float* alpha, const float* a, const ptrdiff_t* lda, const float* b,
                                    const ptrdiff_t* ldb, const float* beta, float* c, const ptrdiff_t* ldc) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  ssymm_(side, uplo, &m_, &n_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define ssymm eigenkleid_ssymm

void ssyrk_(const char* uplo, const char* trans, const int* n, const int* k, const float* alpha, const float* a,
            const int* lda, const float* beta, float* c, const int* ldc);
static inline void eigenkleid_ssyrk(const char* uplo, const char* trans, const ptrdiff_t* n, const ptrdiff_t* k,
                                    const float* alpha, const float* a, const ptrdiff_t* lda, const float* beta,
                                    float* c, const ptrdiff_t* ldc) {
  const int n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k), lda_ = eigenkleid_blas_int(lda),
            ldc_ = eigenkleid_blas_int(ldc);
  ssyrk_(uplo, trans, &n_, &k_, alpha, a, &lda_, beta, c, &ldc_);
}
#define ssyrk eigenkleid_ssyrk

void ssyr2k_(const char* uplo, const char* trans, const int* n, const int* k, const float* alpha, const float* a,
             const int* lda, const float* b, const int* ldb, const float* beta, float* c, const int* ldc);
static inline void eigenkleid_ssyr2k(const char* uplo, const char* trans, const ptrdiff_t* n, const ptrdiff_t* k,
                                     const float* alpha, const float* a, const ptrdiff_t* lda, const float* b,
                                     const ptrdiff_t* ldb, const float* beta, float* c, const ptrdiff_t* ldc) {
  const int n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  ssyr2k_(uplo, trans, &n_, &k_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define ssyr2k eigenkleid_ssyr2k

void strmm_(const char* side, const char* uplo, const char* transa, const char* diag, const int* m, const int* n,
            const float* alpha, const float* a, const int* lda, float* b, const int* ldb);
static inline void eigenkleid_strmm(const char* side, const char* uplo, const char* transa, const char* diag,
                                    const ptrdiff_t* m, const ptrdiff_t* n, const float* alpha, const float* a,
                                    const ptrdiff_t* lda, float* b, const ptrdiff_t* ldb) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb);
  strmm_(side, uplo, transa, diag, &m_, &n_, alpha, a, &lda_, b, &ldb_);
}
#define strmm eigenkleid_strmm

void strsm_(const char* side, const char* uplo, const char* transa, const char* diag, const int* m, const int* n,
            const float* alpha, const float* a, const int* lda, float* b, const int* ldb);
static inline void eigenkleid_strsm(const char* side, const char* uplo, const char* transa, const char* diag,
                                    const ptrdiff_t* m, const ptrdiff_t* n, const float* alpha, const float* a,
                                    const ptrdiff_t* lda, float* b, const ptrdiff_t* ldb) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb);
  strsm_(side, uplo, transa, diag, &m_, &n_, alpha, a, &lda_, b, &ldb_);
}
#define strsm eigenkleid_strsm

void daxpy_(const int* n, const double* a, const double* x, const int* incx, double* y, const int* incy);
static inline void eigenkleid_daxpy(const ptrdiff_t* n, const double* a, const double* x, const ptrdiff_t* incx,
                                    double* y, const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  daxpy_(&n_, a, x, &incx_, y, &incy_);
}
#define daxpy eigenkleid_daxpy

void dcopy_(const int* n, const double* x, const int* incx, double* y, const int* incy);
static inline void eigenkleid_dcopy(const ptrdiff_t* n, const double* x, const ptrdiff_t* incx, double* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  dcopy_(&n_, x, &incx_, y, &incy_);
}
#define dcopy eigenkleid_dcopy

void dswap_(const int* n, double* x, const int* incx, double* y, const int* incy);
static inline void eigenkleid_dswap(const ptrdiff_t* n, double* x, const ptrdiff_t* incx, double* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  dswap_(&n_, x, &incx_, y, &incy_);
}
#define dswap eigenkleid_dswap

void dscal_(const int* n, const double* a, double* x, const int* incx);
static inline void eigenkleid_dscal(const ptrdiff_t* n, const double* a, double* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  dscal_(&n_, a, x, &incx_);
}
#define dscal eigenkleid_dscal

void dgemv_(const char* trans, const int* m, const int* n, const double* alpha, const double* a, const int* lda,
            const double* x, const int* incx, const double* beta, double* y, const int* incy);
static inline void eigenkleid_dgemv(const char* trans, const ptrdiff_t* m, const ptrdiff_t* n, const double* alpha,
                                    const double* a, const ptrdiff_t* lda, const double* x, const ptrdiff_t* incx,
                                    const double* beta, double* y, const ptrdiff_t* incy) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  dgemv_(trans, &m_, &n_, alpha, a, &lda_, x, &incx_, beta, y, &incy_);
}
#define dgemv eigenkleid_dgemv

void dger_(const int* m, const int* n, const double* alpha, const double* x, const int* incx, const double* y,
           const int* incy, double* a, const int* lda);
static inline void eigenkleid_dger(const ptrdiff_t* m, const ptrdiff_t* n, const double* alpha, const double* x,
                                   const ptrdiff_t* incx, const double* y, const ptrdiff_t* incy, double* a,
                                   const ptrdiff_t* lda) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx),
            incy_ = eigenkleid_blas_int(incy), lda_ = eigenkleid_blas_int(lda);
  dger_(&m_, &n_, alpha, x, &incx_, y, &incy_, a, &lda_);
}
#define dger eigenkleid_dger

void dsymv_(const char* uplo, const int* n, const double* alpha, const double* a, const int* lda, const double* x,
            const int* incx, const double* beta, double* y, const int* incy);
static inline void eigenkleid_dsymv(const char* uplo, const ptrdiff_t* n, const double* alpha, const double* a,
                                    const ptrdiff_t* lda, const double* x, const ptrdiff_t* incx, const double* beta,
                                    double* y, const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx),
            incy_ = eigenkleid_blas_int(incy);
  dsymv_(uplo, &n_, alpha, a, &lda_, x, &incx_, beta, y, &incy_);
}
#define dsymv eigenkleid_dsymv

void dtrmv_(const char* uplo, const char* trans, const char* diag, const int* n, const double* a, const int* lda,
            double* x, const int* incx);
static inline void eigenkleid_dtrmv(const char* uplo, const char* trans, const char* diag, const ptrdiff_t* n,
                                    const double* a, const ptrdiff_t* lda, double* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx);
  dtrmv_(uplo, trans, diag, &n_, a, &lda_, x, &incx_);
}
#define dtrmv eigenkleid_dtrmv

void dtrsv_(const char* uplo, const char* trans, const char* diag, const int* n, const double* a, const int* lda,
            double* x, const int* incx);
static inline void eigenkleid_dtrsv(const char* uplo, const char* trans, const char* diag, const ptrdiff_t* n,
                                    const double* a, const ptrdiff_t* lda, double* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx);
  dtrsv_(uplo, trans, diag, &n_, a, &lda_, x, &incx_);
}
#define dtrsv eigenkleid_dtrsv

void dgemm_(const char* transa, const char* transb, const int* m, const int* n, const int* k, const double* alpha,
            const double* a, const int* lda, const double* b, const int* ldb, const double* beta, double* c,
            const int* ldc);
static inline void eigenkleid_dgemm(const char* transa, const char* transb, const ptrdiff_t* m, const ptrdiff_t* n,
                                    const ptrdiff_t* k, const double* alpha, const double* a, const ptrdiff_t* lda,
                                    const double* b, const ptrdiff_t* ldb, const double* beta, double* c,
                                    const ptrdiff_t* ldc) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k),
            lda_ = eigenkleid_blas_int(lda), ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  dgemm_(transa, transb, &m_, &n_, &k_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define dgemm eigenkleid_dgemm

void dsymm_(const char* side, const char* uplo, const int* m, const int* n, const double* alpha, const double* a,
            const int* lda, const double* b, const int* ldb, const double* beta, double* c, const int* ldc);
static inline void eigenkleid_dsymm(const char* side, const char* uplo, const ptrdiff_t* m, const ptrdiff_t* n,
                                    const double* alpha, const double* a, const ptrdiff_t* lda, const double* b,
                                    const ptrdiff_t* ldb, const double* beta, double* c, const ptrdiff_t* ldc) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  dsymm_(side, uplo, &m_, &n_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define dsymm eigenkleid_dsymm

void dsyrk_(const char* uplo, const char* trans, const int* n, const int* k, const double* alpha, const double* a,
            const int* lda, const double* beta, double* c, const int* ldc);
static inline void eigenkleid_dsyrk(const char* uplo, const char* trans, const ptrdiff_t* n, const ptrdiff_t* k,
                                    const double* alpha, const double* a, const ptrdiff_t* lda, const double* beta,
                                    double* c, const ptrdiff_t* ldc) {
  const int n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k), lda_ = eigenkleid_blas_int(lda),
            ldc_ = eigenkleid_blas_int(ldc);
  dsyrk_(uplo, trans, &n_, &k_, alpha, a, &lda_, beta, c, &ldc_);
}
#define dsyrk eigenkleid_dsyrk

void dsyr2k_(const char* uplo, const char* trans, const int* n, const int* k, const double* alpha, const double* a,
             const int* lda, const double* b, const int* ldb, const double* beta, double* c, const int* ldc);
static inline void eigenkleid_dsyr2k(const char* uplo, const char* trans, const ptrdiff_t* n, const ptrdiff_t* k,
                                     const double* alpha, const double* a, const ptrdiff_t* lda, const double* b,
                                     const ptrdiff_t* ldb, const double* beta, double* c, const ptrdiff_t* ldc) {
  const int n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  dsyr2k_(uplo, trans, &n_, &k_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define dsyr2k eigenkleid_dsyr2k

void dtrmm_(const char* side, const char* uplo, const char* transa, const char* diag, const int* m, const int* n,
            const double* alpha, const double* a, const int* lda, double* b, const int* ldb);
static inline void eigenkleid_dtrmm(const char* side, const char* uplo, const char* transa, const char* diag,
                                    const ptrdiff_t* m, const ptrdiff_t* n, const double* alpha, const double* a,
                                    const ptrdiff_t* lda, double* b, const ptrdiff_t* ldb) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb);
  dtrmm_(side, uplo, transa, diag, &m_, &n_, alpha, a, &lda_, b, &ldb_);
}
#define dtrmm eigenkleid_dtrmm

void dtrsm_(const char* side, const char* uplo, const char* transa, const char* diag, const int* m, const int* n,
            const double* alpha, const double* a, const int* lda, double* b, const int* ldb);
static inline void eigenkleid_dtrsm(const char* side, const char* uplo, const char* transa, const char* diag,
                                    const ptrdiff_t* m, const ptrdiff_t* n, const double* alpha, const double* a,
                                    const ptrdiff_t* lda, double* b, const ptrdiff_t* ldb) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb);
  dtrsm_(side, uplo, transa, diag, &m_, &n_, alpha, a, &lda_, b, &ldb_);
}
#define dtrsm eigenkleid_dtrsm

void caxpy_(const int* n, const void* a, const void* x, const int* incx, void* y, const int* incy);
static inline void eigenkleid_caxpy(const ptrdiff_t* n, const void* a, const void* x, const ptrdiff_t* incx, void* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  caxpy_(&n_, a, x, &incx_, y, &incy_);
}
#define caxpy eigenkleid_caxpy

void ccopy_(const int* n, const void* x, const int* incx, void* y, const int* incy);
static inline void eigenkleid_ccopy(const ptrdiff_t* n, const void* x, const ptrdiff_t* incx, void* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  ccopy_(&n_, x, &incx_, y, &incy_);
}
#define ccopy eigenkleid_ccopy

void cswap_(const int* n, void* x, const int* incx, void* y, const int* incy);
static inline void eigenkleid_cswap(const ptrdiff_t* n, void* x, const ptrdiff_t* incx, void* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  cswap_(&n_, x, &incx_, y, &incy_);
}
#define cswap eigenkleid_cswap

void cscal_(const int* n, const void* a, void* x, const int* incx);
static inline void eigenkleid_cscal(const ptrdiff_t* n, const void* a, void* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  cscal_(&n_, a, x, &incx_);
}
#define cscal eigenkleid_cscal

void cgemv_(const char* trans, const int* m, const int* n, const void* alpha, const void* a, const int* lda,
            const void* x, const int* incx, const void* beta, void* y, const int* incy);
static inline void eigenkleid_cgemv(const char* trans, const ptrdiff_t* m, const ptrdiff_t* n, const void* alpha,
                                    const void* a, const ptrdiff_t* lda, const void* x, const ptrdiff_t* incx,
                                    const void* beta, void* y, const ptrdiff_t* incy) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  cgemv_(trans, &m_, &n_, alpha, a, &lda_, x, &incx_, beta, y, &incy_);
}
#define cgemv eigenkleid_cgemv

void ctrmv_(const char* uplo, const char* trans, const char* diag, const int* n, const void* a, const int* lda, void* x,
            const int* incx);
static inline void eigenkleid_ctrmv(const char* uplo, const char* trans, const char* diag, const ptrdiff_t* n,
                                    const void* a, const ptrdiff_t* lda, void* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx);
  ctrmv_(uplo, trans, diag, &n_, a, &lda_, x, &incx_);
}
#define ctrmv eigenkleid_ctrmv

void ctrsv_(const char* uplo, const char* trans, const char* diag, const int* n, const void* a, const int* lda, void* x,
            const int* incx);
static inline void eigenkleid_ctrsv(const char* uplo, const char* trans, const char* diag, const ptrdiff_t* n,
                                    const void* a, const ptrdiff_t* lda, void* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx);
  ctrsv_(uplo, trans, diag, &n_, a, &lda_, x, &incx_);
}
#define ctrsv eigenkleid_ctrsv

void cgemm_(const char* transa, const char* transb, const int* m, const int* n, const int* k, const void* alpha,
            const void* a, const int* lda, const void* b, const int* ldb, const void* beta, void* c, const int* ldc);
static inline void eigenkleid_cgemm(const char* transa, const char* transb, const ptrdiff_t* m, const ptrdiff_t* n,
                                    const ptrdiff_t* k, const void* alpha, const void* a, const ptrdiff_t* lda,
                                    const void* b, const ptrdiff_t* ldb, const void* beta, void* c,
                                    const ptrdiff_t* ldc) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k),
            lda_ = eigenkleid_blas_int(lda), ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  cgemm_(transa, transb, &m_, &n_, &k_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define cgemm eigenkleid_cgemm

void csymm_(const char* side, const char* uplo, const int* m, const int* n, const void* alpha, const void* a,
            const int* lda, const void* b, const int* ldb, const void* beta, void* c, const int* ldc);
static inline void eigenkleid_csymm(const char* side, const char* uplo, const ptrdiff_t* m, const ptrdiff_t* n,
                                    const void* alpha, const void* a, const ptrdiff_t* lda, const void* b,
                                    const ptrdiff_t* ldb, const void* beta, void* c, const ptrdiff_t* ldc) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  csymm_(side, uplo, &m_, &n_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define csymm eigenkleid_csymm

void csyrk_(const char* uplo, const char* trans, const int* n, const int* k, const void* alpha, const void* a,
            const int* lda, const void* beta, void* c, const int* ldc);
static inline void eigenkleid_csyrk(const char* uplo, const char* trans, const ptrdiff_t* n, const ptrdiff_t* k,
                                    const void* alpha, const void* a, const ptrdiff_t* lda, const void* beta, void* c,
                                    const ptrdiff_t* ldc) {
  const int n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k), lda_ = eigenkleid_blas_int(lda),
            ldc_ = eigenkleid_blas_int(ldc);
  csyrk_(uplo, trans, &n_, &k_, alpha, a, &lda_, beta, c, &ldc_);
}
#define csyrk eigenkleid_csyrk

void csyr2k_(const char* uplo, const char* trans, const int* n, const int* k, const void* alpha, const void* a,
             const int* lda, const void* b, const int* ldb, const void* beta, void* c, const int* ldc);
static inline void eigenkleid_csyr2k(const char* uplo, const char* trans, const ptrdiff_t* n, const ptrdiff_t* k,
                                     const void* alpha, const void* a, const ptrdiff_t* lda, const void* b,
                                     const ptrdiff_t* ldb, const void* beta, void* c, const ptrdiff_t* ldc) {
  const int n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  csyr2k_(uplo, trans, &n_, &k_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define csyr2k eigenkleid_csyr2k

void ctrmm_(const char* side, const char* uplo, const char* transa, const char* diag, const int* m, const int* n,
            const void* alpha, const void* a, const int* lda, void* b, const int* ldb);
static inline void eigenkleid_ctrmm(const char* side, const char* uplo, const char* transa, const char* diag,
                                    const ptrdiff_t* m, const ptrdiff_t* n, const void* alpha, const void* a,
                                    const ptrdiff_t* lda, void* b, const ptrdiff_t* ldb) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb);
  ctrmm_(side, uplo, transa, diag, &m_, &n_, alpha, a, &lda_, b, &ldb_);
}
#define ctrmm eigenkleid_ctrmm

void ctrsm_(const char* side, const char* uplo, const char* transa, const char* diag, const int* m, const int* n,
            const void* alpha, const void* a, const int* lda, void* b, const int* ldb);
static inline void eigenkleid_ctrsm(const char* side, const char* uplo, const char* transa, const char* diag,
                                    const ptrdiff_t* m, const ptrdiff_t* n, const void* alpha, const void* a,
                                    const ptrdiff_t* lda, void* b, const ptrdiff_t* ldb) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb);
  ctrsm_(side, uplo, transa, diag, &m_, &n_, alpha, a, &lda_, b, &ldb_);
}
#define ctrsm eigenkleid_ctrsm

void zaxpy_(const int* n, const void* a, const void* x, const int* incx, void* y, const int* incy);
static inline void eigenkleid_zaxpy(const ptrdiff_t* n, const void* a, const void* x, const ptrdiff_t* incx, void* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  zaxpy_(&n_, a, x, &incx_, y, &incy_);
}
#define zaxpy eigenkleid_zaxpy

void zcopy_(const int* n, const void* x, const int* incx, void* y, const int* incy);
static inline void eigenkleid_zcopy(const ptrdiff_t* n, const void* x, const ptrdiff_t* incx, void* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  zcopy_(&n_, x, &incx_, y, &incy_);
}
#define zcopy eigenkleid_zcopy

void zswap_(const int* n, void* x, const int* incx, void* y, const int* incy);
static inline void eigenkleid_zswap(const ptrdiff_t* n, void* x, const ptrdiff_t* incx, void* y,
                                    const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  zswap_(&n_, x, &incx_, y, &incy_);
}
#define zswap eigenkleid_zswap

void zscal_(const int* n, const void* a, void* x, const int* incx);
static inline void eigenkleid_zscal(const ptrdiff_t* n, const void* a, void* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  zscal_(&n_, a, x, &incx_);
}
#define zscal eigenkleid_zscal

void zgemv_(const char* trans, const int* m, const int* n, const void* alpha, const void* a, const int* lda,
            const void* x, const int* incx, const void* beta, void* y, const int* incy);
static inline void eigenkleid_zgemv(const char* trans, const ptrdiff_t* m, const ptrdiff_t* n, const void* alpha,
                                    const void* a, const ptrdiff_t* lda, const void* x, const ptrdiff_t* incx,
                                    const void* beta, void* y, const ptrdiff_t* incy) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  zgemv_(trans, &m_, &n_, alpha, a, &lda_, x, &incx_, beta, y, &incy_);
}
#define zgemv eigenkleid_zgemv

void ztrmv_(const char* uplo, const char* trans, const char* diag, const int* n, const void* a, const int* lda, void* x,
            const int* incx);
static inline void eigenkleid_ztrmv(const char* uplo, const char* trans, const char* diag, const ptrdiff_t* n,
                                    const void* a, const ptrdiff_t* lda, void* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx);
  ztrmv_(uplo, trans, diag, &n_, a, &lda_, x, &incx_);
}
#define ztrmv eigenkleid_ztrmv

void ztrsv_(const char* uplo, const char* trans, const char* diag, const int* n, const void* a, const int* lda, void* x,
            const int* incx);
static inline void eigenkleid_ztrsv(const char* uplo, const char* trans, const char* diag, const ptrdiff_t* n,
                                    const void* a, const ptrdiff_t* lda, void* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda), incx_ = eigenkleid_blas_int(incx);
  ztrsv_(uplo, trans, diag, &n_, a, &lda_, x, &incx_);
}
#define ztrsv eigenkleid_ztrsv

void zgemm_(const char* transa, const char* transb, const int* m, const int* n, const int* k, const void* alpha,
            const void* a, const int* lda, const void* b, const int* ldb, const void* beta, void* c, const int* ldc);
static inline void eigenkleid_zgemm(const char* transa, const char* transb, const ptrdiff_t* m, const ptrdiff_t* n,
                                    const ptrdiff_t* k, const void* alpha, const void* a, const ptrdiff_t* lda,
                                    const void* b, const ptrdiff_t* ldb, const void* beta, void* c,
                                    const ptrdiff_t* ldc) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k),
            lda_ = eigenkleid_blas_int(lda), ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  zgemm_(transa, transb, &m_, &n_, &k_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define zgemm eigenkleid_zgemm

void zsymm_(const char* side, const char* uplo, const int* m, const int* n, const void* alpha, const void* a,
            const int* lda, const void* b, const int* ldb, const void* beta, void* c, const int* ldc);
static inline void eigenkleid_zsymm(const char* side, const char* uplo, const ptrdiff_t* m, const ptrdiff_t* n,
                                    const void* alpha, const void* a, const ptrdiff_t* lda, const void* b,
                                    const ptrdiff_t* ldb, const void* beta, void* c, const ptrdiff_t* ldc) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  zsymm_(side, uplo, &m_, &n_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define zsymm eigenkleid_zsymm

void zsyrk_(const char* uplo, const char* trans, const int* n, const int* k, const void* alpha, const void* a,
            const int* lda, const void* beta, void* c, const int* ldc);
static inline void eigenkleid_zsyrk(const char* uplo, const char* trans, const ptrdiff_t* n, const ptrdiff_t* k,
                                    const void* alpha, const void* a, const ptrdiff_t* lda, const void* beta, void* c,
                                    const ptrdiff_t* ldc) {
  const int n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k), lda_ = eigenkleid_blas_int(lda),
            ldc_ = eigenkleid_blas_int(ldc);
  zsyrk_(uplo, trans, &n_, &k_, alpha, a, &lda_, beta, c, &ldc_);
}
#define zsyrk eigenkleid_zsyrk

void zsyr2k_(const char* uplo, const char* trans, const int* n, const int* k, const void* alpha, const void* a,
             const int* lda, const void* b, const int* ldb, const void* beta, void* c, const int* ldc);
static inline void eigenkleid_zsyr2k(const char* uplo, const char* trans, const ptrdiff_t* n, const ptrdiff_t* k,
                                     const void* alpha, const void* a, const ptrdiff_t* lda, const void* b,
                                     const ptrdiff_t* ldb, const void* beta, void* c, const ptrdiff_t* ldc) {
  const int n_ = eigenkleid_blas_int(n), k_ = eigenkleid_blas_int(k), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb), ldc_ = eigenkleid_blas_int(ldc);
  zsyr2k_(uplo, trans, &n_, &k_, alpha, a, &lda_, b, &ldb_, beta, c, &ldc_);
}
#define zsyr2k eigenkleid_zsyr2k

void ztrmm_(const char* side, const char* uplo, const char* transa, const char* diag, const int* m, const int* n,
            const void* alpha, const void* a, const int* lda, void* b, const int* ldb);
static inline void eigenkleid_ztrmm(const char* side, const char* uplo, const char* transa, const char* diag,
                                    const ptrdiff_t* m, const ptrdiff_t* n, const void* alpha, const void* a,
                                    const ptrdiff_t* lda, void* b, const ptrdiff_t* ldb) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb);
  ztrmm_(side, uplo, transa, diag, &m_, &n_, alpha, a, &lda_, b, &ldb_);
}
#define ztrmm eigenkleid_ztrmm

void ztrsm_(const char* side, const char* uplo, const char* transa, const char* diag, const int* m, const int* n,
            const void* alpha, const void* a, const int* lda, void* b, const int* ldb);
static inline void eigenkleid_ztrsm(const char* side, const char* uplo, const char* transa, const char* diag,
                                    const ptrdiff_t* m, const ptrdiff_t* n, const void* alpha, const void* a,
                                    const ptrdiff_t* lda, void* b, const ptrdiff_t* ldb) {
  const int m_ = eigenkleid_blas_int(m), n_ = eigenkleid_blas_int(n), lda_ = eigenkleid_blas_int(lda),
            ldb_ = eigenkleid_blas_int(ldb);
  ztrsm_(side, uplo, transa, diag, &m_, &n_, alpha, a, &lda_, b, &ldb_);
}
#define ztrsm eigenkleid_ztrsm

double ddot_(const int* n, const double* x, const int* incx, const double* y, const int* incy);
static inline double eigenkleid_ddot(const ptrdiff_t* n, const double* x, const ptrdiff_t* incx, const double* y,
                                     const ptrdiff_t* incy) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx), incy_ = eigenkleid_blas_int(incy);
  return ddot_(&n_, x, &incx_, y, &incy_);
}
#define ddot eigenkleid_ddot

double dnrm2_(const int* n, const double* x, const int* incx);
static inline double eigenkleid_dnrm2(const ptrdiff_t* n, const double* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  return dnrm2_(&n_, x, &incx_);
}
#define dnrm2 eigenkleid_dnrm2

double dasum_(const int* n, const double* x, const int* incx);
static inline double eigenkleid_dasum(const ptrdiff_t* n, const double* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  return dasum_(&n_, x, &incx_);
}
#define dasum eigenkleid_dasum

double dznrm2_(const int* n, const void* x, const int* incx);
static inline double eigenkleid_dznrm2(const ptrdiff_t* n, const void* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  return dznrm2_(&n_, x, &incx_);
}
#define dznrm2 eigenkleid_dznrm2

int isamax_(const int* n, const float* x, const int* incx);
static inline ptrdiff_t eigenkleid_isamax(const ptrdiff_t* n, const float* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  return isamax_(&n_, x, &incx_);
}
#define isamax eigenkleid_isamax

int idamax_(const int* n, const double* x, const int* incx);
static inline ptrdiff_t eigenkleid_idamax(const ptrdiff_t* n, const double* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  return idamax_(&n_, x, &incx_);
}
#define idamax eigenkleid_idamax

int icamax_(const int* n, const void* x, const int* incx);
static inline ptrdiff_t eigenkleid_icamax(const ptrdiff_t* n, const void* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  return icamax_(&n_, x, &incx_);
}
#define icamax eigenkleid_icamax

int izamax_(const int* n, const void* x, const int* incx);
static inline ptrdiff_t eigenkleid_izamax(const ptrdiff_t* n, const void* x, const ptrdiff_t* incx) {
  const int n_ = eigenkleid_blas_int(n), incx_ = eigenkleid_blas_int(incx);
  return izamax_(&n_, x, &incx_);
}
#define izamax eigenkleid_izamax

/* The libraries of some systems return double here, so these do not use the library. */
static inline float eigenkleid_sdot(const ptrdiff_t* n, const float* x, const ptrdiff_t* incx, const float* y,
                                    const ptrdiff_t* incy) {
  const ptrdiff_t fx = *incx < 0 ? (1 - *n) * *incx : 0, fy = *incy < 0 ? (1 - *n) * *incy : 0;
  float s = 0;
  for (ptrdiff_t k = 0; k < *n; ++k) s += x[fx + k * *incx] * y[fy + k * *incy];
  return s;
}
#define sdot eigenkleid_sdot
static inline float eigenkleid_snrm2(const ptrdiff_t* n, const float* x, const ptrdiff_t* incx) {
  double s = 0;
  for (ptrdiff_t k = 0; k < *n; ++k) s += (double)x[k * *incx] * (double)x[k * *incx];
  return (float)sqrt(s);
}
#define snrm2 eigenkleid_snrm2
static inline float eigenkleid_sasum(const ptrdiff_t* n, const float* x, const ptrdiff_t* incx) {
  float s = 0;
  for (ptrdiff_t k = 0; k < *n; ++k) s += fabsf(x[k * *incx]);
  return s;
}
#define sasum eigenkleid_sasum

#ifdef __cplusplus
}
#endif

/* Code that adds the underscore of Fortran itself must get the functions above too. */
#ifndef FORTRAN_WRAPPER
#define FORTRAN_WRAPPER(x) x
#endif

#endif /* EigenKleid_mex_blas_H */
