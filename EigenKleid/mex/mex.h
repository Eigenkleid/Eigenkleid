/* EigenKleid: the C interface for MEX files. The command 'mex' of the interpreter compiles them. */
/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EigenKleid_mex_mex_H
#define EigenKleid_mex_mex_H

#include "matrix.h"
#include <stdio.h>

#if defined(__GNUC__)
#define EIGENKLEID_MEX_PRINTF(f, a) __attribute__((format(printf, f, a)))
#define EIGENKLEID_MEX_NORETURN __attribute__((noreturn))
#define EIGENKLEID_MEX_EXPORT __attribute__((visibility("default")))
#else
#define EIGENKLEID_MEX_PRINTF(f, a)
#define EIGENKLEID_MEX_NORETURN
#define EIGENKLEID_MEX_EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* The function that a MEX file defines. */
EIGENKLEID_MEX_EXPORT void mexFunction(int nlhs, mxArray* plhs[], int nrhs, const mxArray* prhs[]);

/* ---- errors and output ---- */
EIGENKLEID_MEX_NORETURN void mexErrMsgTxt(const char* msg);
EIGENKLEID_MEX_NORETURN void mexErrMsgIdAndTxt(const char* id, const char* fmt, ...) EIGENKLEID_MEX_PRINTF(2, 3);
void mexWarnMsgTxt(const char* msg);
void mexWarnMsgIdAndTxt(const char* id, const char* fmt, ...) EIGENKLEID_MEX_PRINTF(2, 3);
int mexPrintf(const char* fmt, ...) EIGENKLEID_MEX_PRINTF(1, 2);

/* ---- calls of the interpreter ---- */
int mexCallMATLAB(int nlhs, mxArray* plhs[], int nrhs, mxArray* prhs[], const char* name);
mxArray* mexCallMATLABWithTrap(int nlhs, mxArray* plhs[], int nrhs, mxArray* prhs[], const char* name);
void mexSetTrapFlag(int flag);
int mexEvalString(const char* code);
mxArray* mexEvalStringWithTrap(const char* code);
mxArray* mexGetVariable(const char* workspace, const char* name);
const mxArray* mexGetVariablePtr(const char* workspace, const char* name);
int mexPutVariable(const char* workspace, const char* name, const mxArray* v);
const char* mexFunctionName(void);

/* ---- lifetime ---- */
int mexAtExit(void (*f)(void));
void mexLock(void);
void mexUnlock(void);
bool mexIsLocked(void);
void mexMakeArrayPersistent(mxArray* a);
void mexMakeMemoryPersistent(void* p);

#ifdef __cplusplus
}
#endif

#endif
