# Design note: slots for variables, and a buffer for arguments

State on 2026-12-28, for main 3357c7e: decided, not started. No code is written.
- The work comes after the open work on the suites, because the gain is moderate and the change is in the center of the
  interpreter.
- Step 1 below is measured and merged alone, before step 2 starts. The rule to stop after step 2 stays.
- The buffer for arguments is dropped for now, for the reasons at the end.

## What it can save

Today a workspace is a hash map from names to values, and each use of a name computes a hash and compares the text.
The share of the time for finding, inserting and freeing variables, on x86-64 (perf, one core). The program had the
scalar expressions of #187, but not #189, #191 and #194; the one for zte was some hours older. Savings in other parts
since then make these shares a little larger.

| program | all | find | insert | free |
|---|---|---|---|---|
| Spinach, optimizer (step of 4 states) | 11.6% | 10.8 | 0.7 | 0.2 |
| Spinach, powder | 9.7% | 9.0 | 0.4 | 0.3 |
| Spinach, singlerot (matrix 144 x 144) | 3.2% | 3.1 | 0.1 | 0.1 |
| Pulseq, writeTSE | 10.7% | 9.4 | 0.9 | 0.5 |
| Pulseq, testDemoSeq (first 110 s) | 9.4% | 8.4 | 0.6 | 0.3 |
| MSS, SIMosv (first 110 s) | 13.4% | 10.5 | 2.0 | 0.8 |
| Spinach, zte | 3.2% | 3.0 | 0.1 | 0.1 |

This is the upper limit: a slot also has a cost. A program can become at most about 1.15 times as fast.

## The idea

The parser gives each name in a function a number. A workspace has a vector with one place for each number, and a map
for all other names. An identifier in the code of the function reads its place directly.

- The table of names belongs to FunctionDef and is complete after parsing: parameters, outputs, all names in the body.
  It does not change afterwards, because workers of a pool run the same tree at the same time.
- A place is empty, a value, or a pointer to a global or persistent variable (the present map `links`).
- The vector never changes its size while the function runs, so references to values stay valid as now.
- An access by name asks the table of names first and then the map. All code outside the evaluator keeps working by
  name, through the same few functions as now.

## Everything that makes, changes or removes a variable by name

"Name" means: works by name as now, finds the place through the table. No name can be in both the vector and the map.

| what | where | with slots |
|---|---|---|
| assignment, for, catch, [a, b] = | InterpreterExec.h | slot |
| ans | varRef("ans") | name; a place when the body has the name ans |
| parameters, outputs, varargin, varargout | callUser, collectOutputs | slot, from the table |
| default values of arguments blocks | applyArgumentDefaults | name |
| anonymous functions | callHandle, captured values | table of the anonymous function: parameters and captured names |
| eval, evalc, evalin, assignin | evalString, inWorkspace | name; the code of eval has a tree of its own without slots |
| scripts called in a function | Resolved::Script | name; the same script runs in different workspaces |
| code at the prompt, base workspace | no FunctionDef | map only, as now |
| load, sym/syms, input, MEX (mexPutVariable, mexEvalString) | setVar | name |
| nested functions | ownerOf, shared | the parser gives a pair: levels up, number. eval in a nested function: name, with ownerOf |
| the static workspace of nested functions | checkStaticWorkspace | the table of names is the allowed set |
| clear x, clear -regexp, clear all, clearvars | clearVar, clearVars | the place becomes empty |
| onCleanup objects | dropVar, runCleanups | the value moves out before its task runs, as with extract now |
| who, whos, exist, save, functions(h) | varNames, hasVar | places that are not empty, and the map; sorted as now |
| global, persistent | links | pointer in the place; the local value is dropped before |
| clear global | clearGlobal | goes through the places of all workspaces that run |
| last value of eval | LastValue, Interposed | name |
| parfor, spmd, parfeval | RemoteCode::vars | values by name to the worker. The body runs in a workspace without a table: name. Later: a table for the body |
| property defaults of classes | withFileScope | name |
| workspaces that own themselves, end of the interpreter | ownsItself, releaseWorkspace, unlink | go through the places and the map |
| command syntax (`name -x`), completion at the prompt | isVariable, LineEdit.h | hasVar |
| workspace view of a host | varNames, var, setVar | no change of the interface |
| debugger | there is none now | would work by name |

Not a variable but by the same lookup: a name that is a function. Its place stays empty, and the search goes on as now.

## Risks

1. *Two places for one name.* When code of eval makes x and the function has x in its table, both must use one place. One
   function for the access by name decides this. Test: each row of the table above, with the name used before and after.
2. *Large functions.* One place has about 64 bytes. A function with 200 names pays for 13 KB in each call, also when it
   returns early. Measure; if it matters, make places only when they are used.
3. *A for loop with eval inside* must not become slower: the access by name has the same one hash as now for names of
   the table, and two for others.
4. *Recursion.* The memory of a level grows. The test at the recursion limit must pass with the sanitizers.

## Steps, one pull request each

1. A class for the variables of a workspace in place of the two maps, with the present behavior. The direct uses of the
   maps (about 25) go through it. No change of speed expected. Tests for each row of the table.
2. Tables in the parser and slots for named functions.
3. Nested and anonymous functions.

Stop after step 2 when the measured gain on the seven programs is below half of the table.

## Buffer for arguments

31% of the small blocks of memory are argument lists: each call makes a std::vector<Array>. All builtin functions (about
465 definitions with def) take `std::vector<Array>&` and give one back, so another type in place of it changes them all.

Two ways that keep the type:
- *Lists that are used again.* The interpreter keeps a few empty vectors that have memory, and evalArgs takes one. A
  builtin function that moves the vector away takes its memory along; then the next call makes a new one. Recursion
  takes the next free vector. Small change, only in the evaluator.
- *The free lists of #194* already make such a block cheap (no lock, no search). What is left is the construction.

Neither is planned. First someone must measure what is left after #194, because the 31% is a share of blocks, not of
time. With slots, the arguments of a user function can go directly from the evaluation into the places, and most of
these lists for user functions are not needed any more. So the time to look at this again is after step 2.
