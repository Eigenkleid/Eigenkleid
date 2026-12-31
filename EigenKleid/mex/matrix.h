/* EigenKleid: the mx functions of the C interface for MEX files. */
/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EigenKleid_mex_matrix_H
#define EigenKleid_mex_matrix_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#if !defined(__cplusplus) && defined(__STDC_VERSION__) && __STDC_VERSION__ < 201112L
typedef uint16_t mxChar;
#elif defined(__cplusplus)
typedef char16_t mxChar;
#else
typedef __CHAR16_TYPE__ mxChar;
#endif

/* The interleaved layout of complex values is used with mex -R2018a, and the separate layout otherwise. */
#ifndef MX_HAS_INTERLEAVED_COMPLEX
#define EIGENKLEID_MEX_R2017b 0
#define EIGENKLEID_MEX_R2018a 1
#define EIGENKLEID_MEX_JOIN2(a, b) a##b
#define EIGENKLEID_MEX_JOIN(a, b) EIGENKLEID_MEX_JOIN2(a, b)
#if defined(MATLAB_MEXCMD_RELEASE)
#if EIGENKLEID_MEX_JOIN(EIGENKLEID_MEX_, MATLAB_MEXCMD_RELEASE)
#define MX_HAS_INTERLEAVED_COMPLEX 1
#endif
#endif
#ifndef MX_HAS_INTERLEAVED_COMPLEX
#define MX_HAS_INTERLEAVED_COMPLEX 0
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mxArray_tag mxArray;
typedef size_t mwSize;
typedef size_t mwIndex;
typedef ptrdiff_t mwSignedIndex;
typedef bool mxLogical;

typedef enum {
  mxUNKNOWN_CLASS = 0,
  mxCELL_CLASS,
  mxSTRUCT_CLASS,
  mxLOGICAL_CLASS,
  mxCHAR_CLASS,
  mxVOID_CLASS,
  mxDOUBLE_CLASS,
  mxSINGLE_CLASS,
  mxINT8_CLASS,
  mxUINT8_CLASS,
  mxINT16_CLASS,
  mxUINT16_CLASS,
  mxINT32_CLASS,
  mxUINT32_CLASS,
  mxINT64_CLASS,
  mxUINT64_CLASS,
  mxFUNCTION_CLASS,
  mxINDEX_CLASS = mxUINT64_CLASS
} mxClassID;
typedef enum { mxREAL = 0, mxCOMPLEX = 1 } mxComplexity;

typedef double mxDouble;
typedef float mxSingle;
typedef int8_t mxInt8;
typedef uint8_t mxUint8;
typedef int16_t mxInt16;
typedef uint16_t mxUint16;
typedef int32_t mxInt32;
typedef uint32_t mxUint32;
typedef int64_t mxInt64;
typedef uint64_t mxUint64;
typedef struct {
  mxDouble real, imag;
} mxComplexDouble;
typedef struct {
  mxSingle real, imag;
} mxComplexSingle;

/* ---- memory; it is freed when the MEX function returns, unless it is made persistent or given to an array ---- */
void* mxMalloc(size_t n);
void* mxCalloc(size_t n, size_t size);
void* mxRealloc(void* p, size_t n);
void mxFree(void* p);

/* ---- construction ---- */
mxArray* mxCreateDoubleMatrix(mwSize m, mwSize n, mxComplexity c);
mxArray* mxCreateDoubleScalar(double v);
mxArray* mxCreateNumericMatrix(mwSize m, mwSize n, mxClassID id, mxComplexity c);
mxArray* mxCreateNumericArray(mwSize ndim, const mwSize* dims, mxClassID id, mxComplexity c);
mxArray* mxCreateUninitNumericMatrix(mwSize m, mwSize n, mxClassID id, mxComplexity c);
mxArray* mxCreateUninitNumericArray(mwSize ndim, const mwSize* dims, mxClassID id, mxComplexity c);
mxArray* mxCreateLogicalScalar(mxLogical v);
mxArray* mxCreateLogicalMatrix(mwSize m, mwSize n);
mxArray* mxCreateLogicalArray(mwSize ndim, const mwSize* dims);
mxArray* mxCreateString(const char* s);
mxArray* mxCreateCharArray(mwSize ndim, const mwSize* dims);
mxArray* mxCreateCharMatrixFromStrings(mwSize m, const char** s);
mxArray* mxCreateCellMatrix(mwSize m, mwSize n);
mxArray* mxCreateCellArray(mwSize ndim, const mwSize* dims);
mxArray* mxCreateStructMatrix(mwSize m, mwSize n, int nfields, const char** names);
mxArray* mxCreateStructArray(mwSize ndim, const mwSize* dims, int nfields, const char** names);
mxArray* mxCreateSparse(mwSize m, mwSize n, mwSize nzmax, mxComplexity c);
mxArray* mxCreateSparseLogicalMatrix(mwSize m, mwSize n, mwSize nzmax);
mxArray* mxDuplicateArray(const mxArray* a);
void mxDestroyArray(mxArray* a);

/* ---- class and size ---- */
mxClassID mxGetClassID(const mxArray* a);
const char* mxGetClassName(const mxArray* a);
bool mxIsClass(const mxArray* a, const char* name);
bool mxIsNumeric(const mxArray* a);
bool mxIsDouble(const mxArray* a);
bool mxIsSingle(const mxArray* a);
bool mxIsInt8(const mxArray* a);
bool mxIsUint8(const mxArray* a);
bool mxIsInt16(const mxArray* a);
bool mxIsUint16(const mxArray* a);
bool mxIsInt32(const mxArray* a);
bool mxIsUint32(const mxArray* a);
bool mxIsInt64(const mxArray* a);
bool mxIsUint64(const mxArray* a);
bool mxIsChar(const mxArray* a);
bool mxIsLogical(const mxArray* a);
bool mxIsLogicalScalar(const mxArray* a);
bool mxIsLogicalScalarTrue(const mxArray* a);
bool mxIsCell(const mxArray* a);
bool mxIsStruct(const mxArray* a);
bool mxIsFunctionHandle(const mxArray* a);
bool mxIsSparse(const mxArray* a);
bool mxIsComplex(const mxArray* a);
bool mxIsEmpty(const mxArray* a);
bool mxIsScalar(const mxArray* a);
size_t mxGetM(const mxArray* a);
size_t mxGetN(const mxArray* a);
void mxSetM(mxArray* a, mwSize m);
void mxSetN(mxArray* a, mwSize n);
mwSize mxGetNumberOfDimensions(const mxArray* a);
const mwSize* mxGetDimensions(const mxArray* a);
int mxSetDimensions(mxArray* a, const mwSize* dims, mwSize ndim);
size_t mxGetNumberOfElements(const mxArray* a);
mwIndex mxCalcSingleSubscript(const mxArray* a, mwSize nsubs, const mwIndex* subs);

/* ---- data ---- */
double mxGetScalar(const mxArray* a);
double* mxGetPr(const mxArray* a);
void mxSetPr(mxArray* a, double* p);
mxLogical* mxGetLogicals(const mxArray* a);
mxChar* mxGetChars(const mxArray* a);
#if MX_HAS_INTERLEAVED_COMPLEX
#define mxGetData mxGetDataInterleaved
#define mxSetData mxSetDataInterleaved
#define mxGetElementSize mxGetElementSizeInterleaved
mxDouble* mxGetDoubles(const mxArray* a);
int mxSetDoubles(mxArray* a, mxDouble* p);
mxComplexDouble* mxGetComplexDoubles(const mxArray* a);
int mxSetComplexDoubles(mxArray* a, mxComplexDouble* p);
mxSingle* mxGetSingles(const mxArray* a);
int mxSetSingles(mxArray* a, mxSingle* p);
mxComplexSingle* mxGetComplexSingles(const mxArray* a);
int mxSetComplexSingles(mxArray* a, mxComplexSingle* p);
mxInt8* mxGetInt8s(const mxArray* a);
mxUint8* mxGetUint8s(const mxArray* a);
mxInt16* mxGetInt16s(const mxArray* a);
mxUint16* mxGetUint16s(const mxArray* a);
mxInt32* mxGetInt32s(const mxArray* a);
mxUint32* mxGetUint32s(const mxArray* a);
mxInt64* mxGetInt64s(const mxArray* a);
mxUint64* mxGetUint64s(const mxArray* a);
int mxMakeArrayReal(mxArray* a);
int mxMakeArrayComplex(mxArray* a);
#else
double* mxGetPi(const mxArray* a);
void mxSetPi(mxArray* a, double* p);
void* mxGetImagData(const mxArray* a);
void mxSetImagData(mxArray* a, void* p);
#endif
void* mxGetData(const mxArray* a);
void mxSetData(mxArray* a, void* p);
size_t mxGetElementSize(const mxArray* a);

/* ---- text; the encoding of char pointers is UTF-8 ---- */
int mxGetString(const mxArray* a, char* buf, mwSize n);
char* mxArrayToString(const mxArray* a);
char* mxArrayToUTF8String(const mxArray* a);

/* ---- cells and structures; an array belongs to its container after it is set ---- */
mxArray* mxGetCell(const mxArray* a, mwIndex k);
void mxSetCell(mxArray* a, mwIndex k, mxArray* v);
int mxGetNumberOfFields(const mxArray* a);
const char* mxGetFieldNameByNumber(const mxArray* a, int f);
int mxGetFieldNumber(const mxArray* a, const char* name);
mxArray* mxGetField(const mxArray* a, mwIndex k, const char* name);
mxArray* mxGetFieldByNumber(const mxArray* a, mwIndex k, int f);
void mxSetField(mxArray* a, mwIndex k, const char* name, mxArray* v);
void mxSetFieldByNumber(mxArray* a, mwIndex k, int f, mxArray* v);
int mxAddField(mxArray* a, const char* name);
void mxRemoveField(mxArray* a, int f);

/* ---- sparse matrices ---- */
mwIndex* mxGetIr(const mxArray* a);
mwIndex* mxGetJc(const mxArray* a);
void mxSetIr(mxArray* a, mwIndex* p);
void mxSetJc(mxArray* a, mwIndex* p);
mwSize mxGetNzmax(const mxArray* a);
void mxSetNzmax(mxArray* a, mwSize n);

/* ---- constants ---- */
double mxGetInf(void);
double mxGetNaN(void);
double mxGetEps(void);
bool mxIsInf(double v);
bool mxIsNaN(double v);
bool mxIsFinite(double v);

void mxAssertFailed(const char* expr, const char* file, int line, const char* msg);
#ifdef NDEBUG
#define mxAssert(e, msg) ((void)0)
#else
#define mxAssert(e, msg) ((e) ? (void)0 : mxAssertFailed(#e, __FILE__, __LINE__, msg))
#endif

#ifdef __cplusplus
}
#endif

#endif
