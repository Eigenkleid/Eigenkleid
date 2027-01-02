#!/usr/bin/env python3
"""Local-only harness: run the test suites of GNU Octave and RunMat through Eigenkleid.

Test cases are extracted from shallow clones (pinned in suites.txt) and run by the SuiteRunner tool in MATLAB mode.
The clones hold the source code of Octave and RunMat, which nobody reads. They are in a folder of their own beside the
package folder: .external-suites, or $EIGENKLEID_SUITES_DIR. The cases themselves can be read: each run writes those that it
does not exclude to octave-cases.txt and runmat-cases.txt in the package folder.
Cases that test behavior where Octave or RunMat differ from MATLAB are excluded and counted by reason.
A case that must raise an error fails when the error only says that a function of the suite is missing in Eigenkleid.
A case that passed in the baseline (baseline/<suite>-pass.txt) and does not pass now is a regression.
"""
import argparse
import collections
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import textwrap
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import limited  # noqa: E402
import package_tests  # noqa: E402
import run_external  # noqa: E402

REPO = HERE.parent.parent
BASELINE = HERE / "baseline"

# ---------------------------------------------------------------------------------------------------------------------
# MATLAB-compatibility filter

# Octave spellings with the same meaning in MATLAB are translated; other Octave-only syntax excludes the test.
OCTAVE_END_KEYWORDS = {"endif", "endwhile", "endfor", "endfunction", "endswitch", "end_try_catch", "endparfor"}
OCTAVE_KEYWORDS = {"end_unwind_protect", "unwind_protect", "unwind_protect_cleanup", "do", "until", "endspmd"}
OCTAVE_OPERATORS = ["++", "--", "+=", "-=", "*=", "/=", "^=", "|=", "&="]
OCTAVE_ELEMENT_OPERATORS = [".*=", "./=", ".\\=", ".^="]


def octave_only_names():
    names = set()
    for line in (HERE / "octave_only.txt").read_text().splitlines():
        if not line.startswith("#"):
            names.update(line.split())
    return names


def not_matlab_cases():
    """Case ids whose expected result differs in MATLAB, from not_matlab.txt ("<id>  # reason")."""
    ids = {}
    for line in (HERE / "not_matlab.txt").read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            m = re.match(r"(\S+)\s+#\s*(.*)$", line)
            if m:
                ids[m.group(1)] = m.group(2)
    return ids


def translate(code):
    """Return (MATLAB code, identifiers, set of reasons the code is not MATLAB) for Octave or MATLAB source text."""
    # A statement such as x *= -1; is x = x * (-1);
    code = re.sub(r"(?m)^(\s*)([A-Za-z_]\w*)\s*([-+*/^|&])=(?!=)\s*([^\n;#%]+);[ \t]*$", r"\1\2 = \2 \3 (\4);", code)
    out, idents, reasons = [], [], set()
    i, n = 0, len(code)
    prev = ""  # last significant character outside strings and comments
    stack = []  # open brackets; "@" marks the parameter list of an anonymous function
    assigns = 0
    while i < n:
        c = code[i]
        two = code[i:i + 2]
        if c == "\n" or (c in ";," and not stack):
            assigns = 0
            prev = c if c != "\n" else ""
            out.append(c)
            i += 1
            continue
        if c in " \t\r":
            out.append(c)
            i += 1
            continue
        if c in "#%":
            j = code.find("\n", i)
            j = n if j < 0 else j
            out.append("%" + code[i + 1:j])
            i = j
            continue
        if c == '"':
            j = i + 1
            while j < n and code[j] != '"' and code[j] != "\n":
                j += 2 if code[j] == "\\" and code[j + 1:j + 2] != '"' else 1
            text = code[i:j + 1]
            if "\\" in text:
                reasons.add("double-quoted string")
                out.append(text)
            else:  # an Octave double-quoted string without escapes is a char array
                out.append("'" + text[1:-1].replace("'", "''") + "'")
            i = j + 1
            prev = "s"
            continue
        if c == "'" and not (prev.isalnum() or prev in "_)]}.'s"):
            j = i + 1
            while j < n and code[j] != "\n":
                if code[j] == "'":
                    if code[j + 1:j + 2] == "'":
                        j += 2
                        continue
                    break
                j += 1
            out.append(code[i:j + 1])
            i = j + 1
            prev = "s"
            continue
        if c.isalpha() or c == "_":
            j = i
            while j < n and (code[j].isalnum() or code[j] == "_"):
                j += 1
            word = code[i:j]
            if prev != ".":
                idents.append(word)
                if word in OCTAVE_KEYWORDS:
                    reasons.add("keyword " + word)
                if word in OCTAVE_END_KEYWORDS:
                    word = "end"
            out.append(word)
            prev = "a"
            i = j
            continue
        if c.isdigit():
            j = i
            while j < n and (code[j].isalnum() or code[j] in "._"):
                if code[j] == "." and code[j + 1:j + 2] in ("*", "/", "\\", "^", "'"):
                    break
                j += 1
            if "_" in code[i:j]:
                reasons.add("digit separator")
            out.append(code[i:j])
            prev = "0"
            i = j
            continue
        if two in OCTAVE_OPERATORS:
            reasons.add("operator " + two)
        if code[i:i + 3] in OCTAVE_ELEMENT_OPERATORS and code[i + 3:i + 4] != "=":
            reasons.add("operator " + code[i:i + 3])
        if code[i:i + 3] == ".**":
            out.append(".^")
            prev = "^"
            i += 3
            continue
        if two in ("**", "!="):
            out.append("^" if two == "**" else "~=")
            prev = "="
            i += 2
            continue
        if c == "!":
            c = "~"
        if c in "([{":
            # "g" marks parentheses that group an expression
            stack.append("@" if c == "(" and prev == "@" else "g" if c == "(" and prev and prev in "=|&~<>+-*/" else c)
        elif c in ")]}":
            opened = stack.pop() if stack else ""
            if c == ")" and opened != "@" and code[i + 1:i + 2] in ("(", "{"):
                reasons.add("indexing a call result")
        elif c == "'" and code[i + 1:i + 2] == "(" and not (stack and stack[-1] in "[{"):
            reasons.add("indexing a call result")
        elif c == "=" and two != "==" and prev not in "=~<>!" and stack and stack[-1] in "@g":
            reasons.add("default parameter value" if stack[-1] == "@" else "assignment in an expression")
        elif c == "=" and two != "==" and prev == "]" and stack:
            reasons.add("assignment in an expression")
        elif c == "=" and two != "==" and prev not in "=~<>!" and not stack:
            assigns += 1
            if assigns > 1:
                reasons.add("chained assignment")
        if two in ("==", "~=", "<=", ">=", "&&", "||", ".*", "./", ".^", ".'", ".\\"):
            out.append(two)
            prev = two[1]
            i += 2
            continue
        out.append(c)
        prev = c
        i += 1
    return "".join(out), idents, reasons


def exclusion(code, banned):
    """Return (translated code, reason or None)."""
    code, idents, reasons = translate(code)
    if re.search(r"\bfunction\b[^\n]*\([^)\n]*=", code):
        reasons.add("default parameter value")
    if "Octave:" in code:
        reasons.add("Octave-specific identifier")
    defined = set(re.findall(r"\bfunction\s+(?:\[?[\w\s,~]*\]?\s*=\s*)?(\w+)", code))
    defined |= set(re.findall(r"(?:^|[;,\n]|\bfor)\s*(\w+)\s*(?:\([^)\"']*\))?\s*=(?!=)", code))
    # I is the imaginary unit unless the code gives it a value or uses it as an argument or in a text.
    if "I" in idents and "I" not in defined and not re.search(
            r"@\([^)]*\bI\b|\[[^\]\n]*\bI\b[^\]\n]*\]\s*=(?!=)|['\"][^'\"\n]*\bI\b[^'\"\n]*['\"]|\bI\s*[({.]|function[^\n]*\bI\b", code):
        code = re.sub(r"\bI\b", "1i", code)
        idents = [name for name in idents if name != "I"]
    for name in idents:
        if (name.startswith("__") or name in banned) and name not in defined:
            reasons.add("function " + name)
            break
    return code, (sorted(reasons)[0] if reasons else None)


# ---------------------------------------------------------------------------------------------------------------------
# Octave: %!test, %!assert, %!error, %!warning, %!shared and %!function blocks

OCTAVE_SKIP_DIRS = ("scripts/deprecated/", "scripts/legacy/", "scripts/pkg/", "scripts/testfun/", "scripts/help/",
                    "scripts/gui/", "scripts/prefs/", "scripts/java/", "scripts/web/", "scripts/startup/")


def octave_blocks(text):
    blocks = []
    for lineno, line in enumerate(text.splitlines(), 1):
        if not line.startswith("%!"):
            continue
        m = re.match(r"%!([a-z_]+)(.*)$", line)
        if m:
            blocks.append([lineno, m.group(1), m.group(2).strip(), []])
        elif blocks:
            blocks[-1][3].append(line[3:] if line.startswith("%! ") else line[2:])
    return blocks


def split_error_pattern(s):
    """Split the text of an %!error block into (expected message or identifier, code)."""
    s, pattern = s.strip(), ""
    if s.startswith("<"):
        end = s.find(">")
        pattern, s = (s[1:end], s[end + 1:]) if end >= 0 else (s[1:], "")
    s = s.strip()
    m = re.match(r"id=\S+\s*", s)
    return (pattern + " " + m.group().strip(), s[m.end():]) if m else (pattern, s)


def assigns(code, name):
    """Whether code has an assignment to a variable, its elements or fields, alone or in a list of outputs."""
    x = re.escape(name)
    return re.search(rf"(?m)(^|[;,])\s*{x}\b[^=\n;]*(?<![~!<>])=[^=]|\[[^\]\n]*\b{x}\b[^\]\n]*\]\s*=[^=]", code) is not None


def function_name(f):
    m = re.match(r"function\s+(?:\[?[\w\s,~]*\]?\s*=\s*)?(\w+)", f)
    return m.group(1) if m else None


def used_functions(code, functions):
    """The %!function blocks (name -> latest definition) that code calls, directly or through other functions."""
    named = dict(functions)
    used, todo = [], [code]
    while todo:
        words = set(re.findall(r"\w+", todo.pop()))
        for name in list(named):
            if name in words:
                used.append(named.pop(name))
                todo.append(used[-1])
    return "\n".join(used)


HELPERS = {}


def helper_path(folder, root, work):
    """An addpath command for a translated copy of the .m and .mat files beside a .tst file, or nothing without such files."""
    if folder in HELPERS:
        return HELPERS[folder]
    HELPERS[folder] = ""
    files = [f for f in folder.rglob("*.m") if f.is_file()]
    if files and folder != root / "test":
        copy = work / "helpers" / folder.name
        for f in files:
            code = translate(f.read_text(errors="replace"))[0]
            code = re.sub(r"(?m)^(\s*|.*[;,]\s*)end(function|if|for|while|switch|classdef|properties|methods|enumeration|"
                          r"events|arguments|parfor|spmd|_try_catch)\b", r"\1end", code)
            code = re.sub(r"!=", "~=", code)
            code = re.sub(r"!(?=[\w(\[ ])", "~", code)
            target = copy / f.relative_to(folder)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(code)
        for f in folder.rglob("*.mat"):
            target = copy / f.relative_to(folder)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(f, target)
        HELPERS[folder] = f"addpath('{copy}');\n"
    return HELPERS[folder]


def octave_cases(root, banned, work):
    """Return ([(id, "ok" or "error", code, expected message)], excluded cases by reason)."""
    cases, excluded = [], collections.Counter()
    files = sorted([*root.glob("scripts/**/*.m"), *root.glob("liboctinterp/**/*.cc"), *root.glob("test/**/*.tst"),
                    *root.glob("test/**/*.m")])
    for path in files:
        rel = path.relative_to(root).as_posix()
        try:
            text = path.read_text(errors="replace")
        except OSError:
            continue
        if "%!" not in text:
            continue
        blocks = octave_blocks(text)
        file_reason = None
        if rel.startswith(OCTAVE_SKIP_DIRS):
            file_reason = "Octave-only directory"
        elif path.suffix == ".m" and (path.stem in banned or path.stem.startswith("__")):
            file_reason = "Octave-only function " + path.stem
        functions, last = {}, None  # the definitions above the current block; a later one replaces an earlier one
        shared, names = "", []
        for lineno, kind, rest, body in blocks:
            if kind == "function":
                last = function_name("function " + rest)
                if last:
                    functions[last] = "function " + rest + "\n" + "\n".join(body)
                continue
            if kind == "endfunction":
                if last in functions:
                    functions[last] += "\nend\n"
                continue
            if kind == "shared":
                names = [x.strip() for x in rest.split(",") if x.strip()]
                shared = "".join(f"{x} = [];\n" for x in names) + "\n".join(body) + "\n"
                continue
            if kind in ("test", "assert", "error", "warning"):
                tag = re.match(r"<(\*?)\d+>\s*", rest) if kind in ("test", "assert") else None
                if tag and not tag.group(1):
                    excluded["known open Octave bug"] += 1
                    continue
                rest = rest[tag.end():] if tag else rest
                pattern = ""
                if kind == "test":
                    code, expect = rest + "\n" + "\n".join(body), "ok"
                elif kind == "assert":
                    code, expect = "assert " + rest + "\n" + "\n".join(body), "ok"
                else:
                    pattern, code = split_error_pattern(rest + "\n" + "\n".join(body))
                    expect = "error" if kind == "error" else "ok"
                block = code
                # A function in a test of Octave is nested in the function that runs the test and shares its variables.
                if kind == "test" and re.search(r"(?m)^\s*function\b", code):
                    code = "el_case ();\nfunction el_case ()\n" + code.rstrip() + "\nend\n"
                code, reason = exclusion(shared + code + "\n" + used_functions(shared + code, functions), banned)
                reason = file_reason or reason
                if reason:
                    excluded["Octave-only function" if re.match(r"(Octave-only )?function", reason) else reason] += 1
                else:
                    if rel.startswith("test/") and path.suffix == ".tst":
                        helpers = helper_path(path.parent, root, work)
                        if helpers and re.search(r"(?m)^\s*cd \w", code):  # into a folder beside the test
                            helpers += f"el_old = cd('{work / 'helpers' / path.parent.name}'); el_back = onCleanup(@() cd(el_old));\n"
                        code = helpers + code
                    cases.append((f"{rel}:{lineno}", expect, code, pattern))
                # A block that assigns to a shared variable changes it for the later blocks; its other variables end with it.
                if (kind in ("test", "assert") and any(assigns(block, x) for x in names) and
                        not exclusion(block, banned)[1] and not re.search(r"\.[*/^\\]=", block)):
                    shared += f"try\n{block}\nend\nclearvars -except {' '.join(names)}\n"
            else:
                excluded[f"%!{kind} block"] += 1
    return cases, excluded


def octave_functions(root):
    """Names that the Octave sources define: (functions and packages, functions in the files beside the tests)."""
    names = {p.stem for p in root.glob("scripts/**/*.m")}
    names |= {p.name[1:] for p in root.glob("scripts/+*")}
    for path in [*root.glob("liboctinterp/**/*.cc"), *root.glob("liboctinterp/**/*.yy")]:
        names.update(re.findall(r'\bDEF[A-Z_]+\s*\(\s*"?(\w+)', path.read_text(errors="replace")))
    beside = set()
    for path in root.glob("test/**/*.m"):
        beside.update(re.findall(r"(?m)^\s*function\s+(?:[^=\n(]*=\s*)?([\w.]+)", path.read_text(errors="replace")))
    return names, beside


# ---------------------------------------------------------------------------------------------------------------------
# RunMat: MATLAB source strings passed to its execution helpers in Rust tests

RUNMAT_SKIP = re.compile(r"gpu|wgpu|accelerate|fusion|browser|plot|graphic|/gc|jit|mex|python|java|wasm|lsp|fea|cad|"
                         r"circuit|mesh|native|aot|package|server|telemetry|spawn|suspended|cancellation|lifecycle")
RUNMAT_CALL = re.compile(r"\b(execute_source(?:_result)?|compile_source|run_source|execute_program)\s*\(")
RUST_STRING = re.compile(r'r(#*)"(.*?)"\1|"((?:[^"\\]|\\.)*)"', re.S)


def rust_unescape(s):
    s = re.sub(r"\\\n\s*", "", s)
    out, i = [], 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s):
            c = s[i + 1]
            if c == "u" and s[i + 2:i + 3] == "{":
                end = s.index("}", i)
                out.append(chr(int(s[i + 3:end], 16)))
                i = end + 1
                continue
            out.append({"n": "\n", "t": "\t", "r": "\r", "0": "\0"}.get(c, c))
            i += 2
        else:
            out.append(s[i])
            i += 1
    return "".join(out)


def rust_test_bodies(text):
    """Yield (name, body) for each #[test] function, matching braces outside strings and comments."""
    for m in re.finditer(r"#\[test\]\s*(?:#\[[^\]]*\]\s*)*(?:async\s+)?fn\s+(\w+)[^{]*\{", text):
        i, depth = m.end(), 1
        while i < len(text) and depth:
            c = text[i]
            if text.startswith("//", i):
                i = text.find("\n", i)
                i = len(text) if i < 0 else i
                continue
            s = RUST_STRING.match(text, i) if c in 'r"' and (c == '"' or text[i + 1:i + 2] in '#"') else None
            if s and (c == '"' or not (text[i - 1].isalnum() or text[i - 1] == "_")):
                i = s.end()
                continue
            if c == "'" and re.match(r"'(\\.|[^\\'])'", text[i:i + 4]):
                i = text.index("'", i + 2) + 1
                continue
            depth += {"{": 1, "}": -1}.get(c, 0)
            i += 1
        yield m.group(1), text[m.end():i - 1]


def literal_at(body, pos):
    m = RUST_STRING.match(body, pos)
    if not m:
        return None, pos
    raw = m.group(2) if m.group(2) is not None else rust_unescape(m.group(3))
    return raw, m.end()


def call_end(body, pos):
    depth = 1
    while pos < len(body) and depth:
        if body[pos] == '"' or (body[pos] == "r" and body[pos + 1:pos + 2] in '#"'):
            m = RUST_STRING.match(body, pos)
            if m:
                pos = m.end()
                continue
        depth += {"(": 1, ")": -1}.get(body[pos], 0)
        pos += 1
    return pos


# Functions and packages that RunMat has only for its own tests.
RUNMAT_FIXTURE = re.compile(r"\b(?:new_object|call_method|classref|make_anon)\s*\(|\bPkg[FG]\.")
RUST_ERROR = re.compile(r"\b(?:expect_err|unwrap_err|is_err)\b|\.err\(\)")


def fails_later(body, start, end):
    """Whether a test keeps the result of the call at start in a variable and then expects an error from it, as in
    let code = compile_source(text).expect("compiles"); interpret(&code).expect_err("fails");"""
    m = re.search(r"\blet\s+(?:mut\s+)?(\w+)\s*(?::[^=;]*)?=\s*&?\s*$", body[:start])
    if not m:
        return False
    name = re.escape(m.group(1))
    rest = body[end:]
    again = re.search(rf"\blet\s+(?:mut\s+)?{name}\b", rest)
    rest = rest[:again.start()] if again else rest
    if re.match(r"\s*;", rest) and re.search(rf"\b{name}\s*\.\s*(?:expect_err|unwrap_err|is_err|err)\b", rest):
        return True
    for call in re.finditer(rf"\binterpret\w*\s*\(\s*(?=[^;()]*\b{name}\b)", rest):
        after = call_end(rest, call.end())
        if RUST_ERROR.search(rest[after:rest.find(";", after)]):
            return True
    return False


def runmat_cases(root):
    cases, excluded = [], collections.Counter()
    for path in sorted(root.glob("crates/*/tests/**/*.rs")):
        rel = path.relative_to(root).as_posix()
        if RUNMAT_SKIP.search(rel):
            continue
        text = path.read_text(errors="replace")
        if not RUNMAT_CALL.search(text):
            continue
        for name, body in rust_test_bodies(text):
            lets = {}
            for m in re.finditer(r"\blet\s+(\w+)\s*(?::\s*&(?:'static\s+)?str\s*)?=\s*", body):
                lit, end = literal_at(body, m.end())
                if lit is not None and body[end:end + 1] == ";":
                    lets[m.group(1)] = lit
            k = 0
            for m in RUNMAT_CALL.finditer(body):
                arg = body[m.end():].lstrip()
                arg = arg[1:].lstrip() if arg.startswith("&") else arg
                lit = None
                if arg[:1] in 'r"':
                    lit, _ = literal_at(arg, 0)
                else:
                    a = re.match(r"(\w+)\s*[,)]", arg)
                    lit = lets.get(a.group(1)) if a else None
                if lit is None:
                    excluded["source built at run time"] += 1
                    continue
                k += 1
                end = call_end(body, m.end())
                tail = body[end:body.find(";", end) if ";" in body[end:] else len(body)]
                head = body[max(0, m.start() - 40):m.start()]
                if RUST_ERROR.search(tail) or fails_later(body, m.start(), end):
                    expect = "error"
                elif re.search(r"\.expect\(|\.unwrap\(\)|\?", tail) or not re.search(r"is_err|expect_err|unwrap_err|Err\(",
                                                                                     body):
                    expect = "ok"
                else:
                    excluded["expectation not clear"] += 1
                    continue
                if re.search(r"extensions_enabled\(\s*true", body):
                    excluded["RunMat extension enabled"] += 1
                    continue
                _, idents, reasons = translate(lit)
                if RUNMAT_FIXTURE.search(lit):
                    excluded["function or class of RunMat's test host"] += 1
                    continue
                if any(x.lower().startswith("runmat") or x.startswith("__") for x in idents):
                    excluded["RunMat-only function"] += 1
                    continue
                if reasons - {"double-quoted string"}:
                    excluded["non-MATLAB syntax"] += 1
                    continue
                cases.append((f"{rel}::{name}#{k}", expect, lit, ""))
    return cases, excluded


def runmat_functions(root):
    """Names of the built-in functions of RunMat, and its import statement."""
    names = {"import"}
    for path in root.glob("crates/**/*.rs"):
        names.update(re.findall(r'\bruntime_builtin\(\s*name\s*=\s*"([^"]+)"', path.read_text(errors="replace")))
    return names, set()


# ---------------------------------------------------------------------------------------------------------------------
# Running

UNDEFINED = re.compile(r"Undefined function or variable '([^']*)'")


def missing_function(message, pattern, functions):
    """The function of the suite that the error message reports as undefined, if the case does not test just that."""
    m = UNDEFINED.search(message)
    if not m:
        return None
    name, (known, beside) = m.group(1), functions
    if pattern.strip() == "undefined" or "undefined-function" in pattern or f"{name}' undefined" in pattern:
        return None
    if name in known or name.split(".")[0] in known or (pattern and name in beside):
        return name
    return None


def run_shard(tool, cases, folder, octave_assert, timeout, memory):
    """Run cases in one process after the other in the folder; a crash, a timeout or the memory limit ends a process."""
    folder.mkdir(parents=True)
    case_file = folder / "cases.txt"
    with open(case_file, "w") as f:
        for cid, expect, code, _ in cases:
            f.write(f"@@case {cid} {expect}\n{code.rstrip()}\n@@end\n")
    results, start = {}, 0
    ids = [c[0] for c in cases]
    while start < len(cases):
        cmd = [str(tool), "--from", str(start), "--timeout", str(timeout), str(case_file)]
        if octave_assert:
            cmd.append("--octave-assert")
        else:  # tests of RunMat compare identifiers of errors, which start with its name
            cmd[1:1] = ["--error-prefix", "RunMat"]
        p = limited.run(cmd, memory, cwd=folder)
        last = start - 1
        for line in p.stdout.splitlines():
            kind, _, rest = line.partition(" ")
            if kind == "BEGIN":
                last = int(rest.split(" ", 1)[0])
            elif kind in ("PASS", "FAIL", "TIMEOUT"):
                cid, _, msg = rest.partition(" ")
                results[cid] = ("PASS", msg) if kind == "PASS" else ("FAIL", "timeout" if kind == "TIMEOUT" else msg)
        if p.returncode == 0:
            break
        if last >= start and ids[last] not in results:
            results[ids[last]] = ("FAIL", "memory limit" if p.over_memory else f"crash (exit {p.returncode})")
        start = max(last + 1, start + 1)
    return results


def run_cases(tool, cases, work, octave_assert, timeout, memory, jobs, functions):
    """Return (case id -> (PASS or FAIL, message), missing function -> count)."""
    results = {}
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        for part in pool.map(lambda k: run_shard(tool, cases[k::jobs], work / str(k), octave_assert, timeout, memory),
                             range(jobs)):
            results.update(part)
    missing = collections.Counter()
    for cid, expect, _, pattern in cases:
        result, message = results.get(cid, ("FAIL", "no result"))
        name = missing_function(message, pattern, functions) if result == "FAIL" or expect == "error" else None
        if name:
            missing[name] += 1
            if result == "PASS":
                result, message = "FAIL", f"function missing: {message}"
        results[cid] = (result, message)
    return results, missing


def group(cid, by_file):
    """The row of a case in the table: its file, or the first two folders of its path (test/bug-* is one row)."""
    path = cid.split(":", 1)[0]
    return path if by_file else re.sub(r"^test/bug-.*", "test/bug-*", "/".join(path.split("/")[:-1][:2]))


def print_table(cases, passed, by_file):
    total = collections.Counter(group(c[0], by_file) for c in cases)
    good = collections.Counter(group(cid, by_file) for cid in passed)
    width = max(map(len, total), default=0)
    for row, n in sorted(total.items()):
        print(f"  {row:{width}}  {good[row]:5d}/{n:<5d} {100 * good[row] / n:5.1f}%")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", help="octave or runmat")
    ap.add_argument("--pattern", default="", help="only cases whose id (path:line) matches this regular expression, "
                    "such as scripts/statistics; the table then shows files instead of folders")
    ap.add_argument("--dir", default=os.environ.get("EIGENKLEID_EXTERNAL_DIR", str(REPO / ".external")))
    ap.add_argument("--runner", help="use this SuiteRunner binary instead of building one")
    ap.add_argument("--accept", action="store_true", help="record the current passes as the new baseline")
    ap.add_argument("--timeout", type=int, default=10, help="seconds per case")
    ap.add_argument("--jobs", type=int, default=6, help="number of cases that run at the same time")
    limited.add_options(ap)
    ap.add_argument("--failures", type=int, default=15, help="show the most common failure messages")
    ap.add_argument("--missing", type=int, default=30, help="show the most frequent missing functions")
    ap.add_argument("-v", "--verbose", action="store_true", help="list each failure, regression and new pass")
    args = ap.parse_args()
    if args.accept and args.pattern:
        ap.error("--accept needs a run of all cases, without --pattern")
    if args.jobs < 1:
        ap.error("--jobs must be 1 or more")

    work = Path(args.dir)
    suites = [f for f in run_external.read_suites() if not args.only or f[0] == args.only]
    if args.runner:
        tool = Path(args.runner).resolve()
    else:
        build = work.resolve() / "build"
        run_external.run(["cmake", "-S", str(REPO), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release",
                          "-DEIGENKLEID_BUILD_CLI=OFF", "-DEIGENKLEID_BUILD_BENCH=OFF"], stdout=subprocess.DEVNULL)
        run_external.run(["cmake", "--build", str(build), "--target", "SuiteRunner", "-j"], stdout=subprocess.DEVNULL)
        tool = build / "tests" / "SuiteRunner"

    regressions = 0
    with run_external.workspace() as tmp:
        for name, url, commit in suites:
            root = run_external.checkout_suite(name, url, commit, work)
            regressions += run_suite(name, commit, root, Path(tmp).resolve() / name, tool, args)
    return 1 if regressions else 0


def write_cases(path, name, commit, cases):
    """Write the cases to a file that people can read and search, in place of the sources."""
    text = [f"The cases of {name} @ {commit[:10]} that run_suites.py runs, in the form in which it runs them.\n"]
    for cid, expect, code, pattern in cases:
        code = re.sub(r"(?m)^(el_old = cd|addpath)\('[^'\n]*/helpers/.*\n", "", code).strip("\n")
        wanted = expect + (f" {pattern}" if pattern else "")
        text.append(f"\n==== {cid}  [{wanted}]\n{code}\n")
    path.parent.mkdir(parents=True, exist_ok=True)
    new = path.with_name(f"{path.name}.{os.getpid()}")  # runs at the same time write the same file
    new.write_text("".join(text))
    os.replace(new, path)


def run_suite(name, commit, root, work, tool, args):
    """Run one suite and print its report; return whether a case of the baseline fails now."""
    octave = name == "octave"
    cases, excluded = octave_cases(root, octave_only_names(), work) if octave else runmat_cases(root)
    write_cases(Path(args.dir) / f"{name}-cases.txt", name, commit, cases)
    differs = not_matlab_cases()
    excluded["MATLAB result differs (not_matlab.txt)"] += sum(1 for c in cases if c[0] in differs)
    cases = [c for c in cases if c[0] not in differs and re.search(args.pattern, c[0])]
    if args.pattern and not cases:
        print(f"\n{name} @ {commit[:10]}: no case matches")
        return False
    functions = octave_functions(root) if octave else runmat_functions(root)
    results, missing = run_cases(tool, cases, work, octave, args.timeout, args.memory, args.jobs, functions)
    passed = {cid for cid, (r, _) in results.items() if r == "PASS"}
    errors = {cid for cid, expect, _, _ in cases if expect == "error"}
    print("\n" + package_tests.summary(f"{name} @ {commit[:10]}", len(passed), len(cases),
                                       f"{len(passed & errors)} of {len(errors)} error cases pass",
                                       *([] if args.pattern else [f"{sum(excluded.values())} excluded"])))
    print_table(cases, passed, bool(args.pattern))
    if missing:
        print(f"  missing functions: {len(missing)}, in {sum(missing.values())} cases")
        text = ", ".join(f"{f} {n}" for f, n in missing.most_common(args.missing))
        print(textwrap.fill(text, 118, initial_indent="    ", subsequent_indent="    "))
    for reason, count in [] if args.pattern else excluded.most_common():
        print(f"  excluded {count:6d}  {reason}")
    messages = collections.Counter(re.sub(r"\(line \d+, column \d+\)|'[^']*'|\d+", "#", msg)
                                   for r, msg in results.values() if r == "FAIL")
    for msg, count in messages.most_common(args.failures):
        print(f"  failure  {count:6d}  {msg[:110]}")
    if args.verbose:
        for cid, _, _, _ in cases:
            if cid not in passed:
                print(f"  FAIL {cid}: {results[cid][1]}")
    base_file = BASELINE / f"{name}-pass.txt"
    base = set(base_file.read_text().split()) if base_file.exists() else set()
    if args.accept:
        base_file.write_text("".join(f"{cid}\n" for cid in sorted(passed)))
        print(f"  baseline accepted: {len(passed)} passing cases, {len(base)} before")
        return False
    base = {cid for cid in base if re.search(args.pattern, cid)}
    lost, gained = sorted(base - passed - set(differs)), sorted(passed - base)
    print(f"  baseline {len(base)}: {len(lost)} regressions, {len(gained)} new passes"
          + ("; record them with --accept" if gained and not args.pattern else ""))
    for cid in lost if args.verbose or len(lost) <= 20 else lost[:20]:
        print(f"  REGRESSION {cid}: {results.get(cid, ('', 'case no longer extracted'))[1]}")
    if args.verbose:
        for cid in gained:
            print(f"  new pass {cid}")
    return bool(lost)


if __name__ == "__main__":
    sys.exit(main())
