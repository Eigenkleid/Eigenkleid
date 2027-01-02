// Interpreter<Config>: files, text and the search path, where the corpus cannot check them.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"
#include <fstream>
#include <limits>
#ifdef EIGENKLEID_WITH_HDF5
#include <hdf5.h>
#endif

namespace {

// A MAT-file of version 7.3 is an HDF5 file after a header of 512 bytes; its dimensions have the reverse order.
TEST(Interp, MatFileOfVersion73) {
  const std::string file = freshPath("el_version73", ".mat").string();
#ifdef EIGENKLEID_WITH_HDF5
  const hid_t create = H5Pcreate(H5P_FILE_CREATE);
  H5Pset_userblock(create, 512);
  const hid_t h = H5Fcreate(file.c_str(), H5F_ACC_TRUNC, create, H5P_DEFAULT);
  const hsize_t dims[] = {3, 2};
  const double values[] = {1, 2, 3, 4, 5, 6.5};
  const hid_t space = H5Screate_simple(2, dims, nullptr), one = H5Screate(H5S_SCALAR), text = H5Tcopy(H5T_C_S1);
  H5Tset_size(text, 6);
  const hid_t set = H5Dcreate2(h, "x", H5T_NATIVE_DOUBLE, space, H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT);
  const hid_t name = H5Acreate2(set, "MATLAB_class", text, one, H5P_DEFAULT, H5P_DEFAULT);
  EXPECT_GE(H5Dwrite(set, H5T_NATIVE_DOUBLE, H5S_ALL, H5S_ALL, H5P_DEFAULT, values), 0);
  EXPECT_GE(H5Awrite(name, text, "double"), 0);
  // A function handle: its form in this version is not known, so it is left out, and x is read.
  const hid_t other = H5Gcreate2(h, "f", H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT), kind = H5Tcopy(H5T_C_S1);
  H5Tset_size(kind, 15);
  const hid_t cls = H5Acreate2(other, "MATLAB_class", kind, one, H5P_DEFAULT, H5P_DEFAULT);
  EXPECT_GE(H5Awrite(cls, kind, "function_handle"), 0);
  H5Aclose(cls), H5Gclose(other), H5Tclose(kind);
  H5Aclose(name), H5Dclose(set), H5Tclose(text), H5Sclose(one), H5Sclose(space), H5Fclose(h), H5Pclose(create);
  const std::string expected = "double 2x3 1 2 3 4 5 6.5";
#else
  std::ofstream(file, std::ios::binary) << std::string(512, ' ');
  const std::string expected = "logical 1x1 1";
#endif
  std::string header = "MATLAB 7.3 MAT-file";
  header.resize(124, ' ');
  std::fstream(file, std::ios::in | std::ios::out | std::ios::binary) << header << std::string("\0\2IM", 4);
  EXPECT_EQ(run("try, s = load('" + file +
                "'); r = s.x; catch e, r = strcmp(e.identifier, 'Eigenkleid:load:notSupported') && contains(e.message, "
                "'libhdf5-dev'); end; r"),
            expected);
#ifdef EIGENKLEID_WITH_HDF5
  EXPECT_EQ(run("w = warning('off', 'Eigenkleid:load:notSupported'); s = load('" + file +
                "'); m = lastwarn; warning(w); isequal(fieldnames(s), {'x'}) && contains(m, 'f (function_handle)')"),
            "logical 1x1 1");
#endif
  std::filesystem::remove(file);
}

#ifdef EIGENKLEID_WITH_HDF5
// The dimensions of an empty array and the rows of a sparse one are numbers in the file, which can be damaged.
TEST(Interp, MatFileOfVersion73WithImpossibleSizes) {
  for (const double size : {1e300, -1.0, 2.5, std::numeric_limits<double>::quiet_NaN()})
    for (const bool sparse : {false, true}) {
      const std::string file = freshPath("el_sizes73", ".mat").string();
      const hid_t create = H5Pcreate(H5P_FILE_CREATE);
      H5Pset_userblock(create, 512);
      const hid_t h = H5Fcreate(file.c_str(), H5F_ACC_TRUNC, create, H5P_DEFAULT), one = H5Screate(H5S_SCALAR);
      const auto put = [&](hid_t at, const char* name, double v) {
        const hid_t x = H5Acreate2(at, name, H5T_NATIVE_DOUBLE, one, H5P_DEFAULT, H5P_DEFAULT);
        EXPECT_GE(H5Awrite(x, H5T_NATIVE_DOUBLE, &v), 0);
        H5Aclose(x);
      };
      const auto array = [&](hid_t at, const char* name, const std::vector<double>& v) {
        const hsize_t n = v.size();
        const hid_t space = H5Screate_simple(1, &n, nullptr);
        const hid_t x = H5Dcreate2(at, name, H5T_NATIVE_DOUBLE, space, H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT);
        EXPECT_GE(H5Dwrite(x, H5T_NATIVE_DOUBLE, H5S_ALL, H5S_ALL, H5P_DEFAULT, v.data()), 0);
        H5Sclose(space);
        return x;
      };
      if (sparse) {
        const hid_t g = H5Gcreate2(h, "s", H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT);
        put(g, "MATLAB_sparse", size);
        H5Dclose(array(g, "jc", {0, 0}));
        H5Gclose(g);
      } else {
        const hid_t x = array(h, "x", {size, 0});
        put(x, "MATLAB_empty", 1);
        H5Dclose(x);
      }
      H5Sclose(one), H5Fclose(h), H5Pclose(create);
      std::string header = "MATLAB 7.3 MAT-file";
      header.resize(124, ' ');
      std::fstream(file, std::ios::in | std::ios::out | std::ios::binary) << header << std::string("\0\2IM", 4);
      // A group whose number of rows is negative or no number is read as a structure.
      if (!sparse || size > 0) {
        EXPECT_EQ(run("try, load('" + file +
                      "'); r = ''; catch e, r = e.identifier; end; strcmp(r, "
                      "'Eigenkleid:load:corruptFile')"),
                  "logical 1x1 1")
            << size << sparse;
      }
      std::filesystem::remove(file);
    }
}
#endif

// Files, formatted reading and regular expressions: results that differ from GNU Octave 11.3 on purpose.
TEST(Interp, TextFilesNotAsOctave) {
  const std::string file = "f = tempname(); h = fopen(f, 'w'); fprintf(h, ", open = "); fclose(h); h = fopen(f); ",
                    close = " fclose(h); delete(f); ";
  EXPECT_EQ(run("c = textscan('9007199254740993 5', '%d64'); c{1} == [int64(9007199254740992) + 1; 5]"),
            "logical 2x1 1 1");
  EXPECT_EQ(run("blanks(-2)"), "char 0x0");
  EXPECT_EQ(run("c = textscan('abcdef', '%2c'); c{1}"), "char 3x2 97 99 101 98 100 102");
  EXPECT_EQ(run("c = textscan('1+2i 3-i i', '%f'); c{1}"), "doublec 3x1 1,2 3,-1 0,1");
  EXPECT_EQ(run("c = textscan(sprintf('\\n\\n1\\n\\n2\\n'), '%f'); c{1}"), "double 2x1 1 2");
  EXPECT_EQ(run("c = textscan('1 2 3', '%f', Inf); c{1}"), "double 3x1 1 2 3");
  EXPECT_EQ(run("c = textscan('1.25 1.75', '%4.1f'); c{1}"), "double 4x1 1.2 5 1.7 5");
  EXPECT_EQ(run("try, textscan(sprintf('1 2\\n3 x'), '%f %f', 'ReturnOnError', 0); catch e, r = strcmp(e.message, "
                "'textscan: Read error in field 2 of row 2'); end; r"),
            "logical 1x1 1");
  EXPECT_EQ(run(file + "'1 2 3\\n4 5 6\\n'" + open + "a = fscanf(h, '%d'); b = feof(h);" + close + "b"),
            "logical 1x1 1");
  EXPECT_EQ(
      run(file + "'%d\\n', 1:5000" + open +
          "s = 0; for k = 1:5000, s = s + fscanf(h, '%d', 1); end, e = isempty(fscanf(h, '%d', 1));" + close + "[s e]"),
      "double 1x2 12502500 1");
  EXPECT_EQ(run(file + "'%d %d\\n', 1:5000" + open +
                "s = 0; for k = 1:2500, c = textscan(h, '%f %f', 1); s = s + c{2}; end," + close + "s"),
            "double 1x1 6252500");
  EXPECT_EQ(run(file + "'abc'" + open + "try, fgetl(h, 4); r = 0; catch, r = 1; end," + close + "r"), "double 1x1 1");
  EXPECT_EQ(run("f = tempname(); dlmwrite(f, [pi 1e10 123456 NaN Inf]); t = fileread(f); delete(f); "
                "strcmp(t, sprintf('3.1416,1e+10,1.2346e+05,NaN,Inf\\n'))"),
            "logical 1x1 1");
  EXPECT_EQ(run(file + "'1,2,3\\n4,5,6\\n'" + open + "fclose(h); t = csvread(f, 0, 1, [0 1 1 2]); delete(f); t"),
            "double 2x2 2 5 3 6");
  EXPECT_EQ(run(file + "'a,b\\n1,2\\n'" + open +
                "fclose(h); try, dlmread(f); r = 0; catch e, r = "
                "strcmp(e.identifier, 'Eigenkleid:dlmread:badNumber'); end, delete(f); r"),
            "logical 1x1 1");
  EXPECT_EQ(run(file + "'hello'" + open + "fclose(h); t = evalc('type(f)'); delete(f); contains(t, 'hello')"),
            "logical 1x1 1");
  EXPECT_EQ(run("contains(evalc('type sin'), 'built-in')"), "logical 1x1 1");
  EXPECT_EQ(run("c = regexp('ab', 'b', 'tokenExtents'); c{1}"), "double 1x2 2 2");
  EXPECT_EQ(run("c = regexp('ab', '(x)?(b)', 'tokenExtents'); size(c{1})"), "double 1x2 2 2");
}

// Octave shows the messages of the shell commands that it uses, and takes one name only.
TEST(Interp, CopyMoveAndEnvironment) {
  Classes c;
  c("d = tempname(); mkdir(d); old = cd(d); mk = @(n) fclose(fopen(n, 'w')); mk('a1.t'); mk('a2.t'); mk('.a3.t'); "
    "mkdir('e'); mkdir('g')");
  expectTrue(
      c, {
             "copyfile('*.t', 'e'); isfile('e/a1.t') && isfile('e/a2.t') && ~isfile('e/.a3.t')",
             "copyfile('e', 'g'); copyfile('e/', 'h'); isfile('g/e/a1.t') && isfile('h/a1.t')",
             "[s, m] = copyfile('a*.t', 'nofolder'); ~s && ~isempty(m)",
             "[s, m] = copyfile('a1.t', 'a1.t'); ~s && isfile('a1.t')",
             "[s, m] = copyfile('e', 'e/f'); ~s && ~isfolder('e/f')",
             "cd('g'); movefile('../a1.t'); cd('..'); isfile('g/a1.t') && ~isfile('a1.t')",
             "movefile('g/e/*', '.', 'f'); isfile('a1.t') && isempty(dir('g/e/*.t'))",
             "movefile('h', 'k'); isfile('k/a1.t') && ~isfolder('h')",
             "setenv({'EL_A', 'EL_B'; 'EL_C', 'EL_D'}, [\"1\" \"2\"; \"3\" \"4\"]); isequal(getenv({'EL_A'; 'EL_D'}), "
             "{'1'; '4'}) && isequal(isenv({'EL_B', 'EL_NO'}), [true false])",
             "isequal(fullfile({'a', 'c'; 'b', 'd'}, [\"x\" \"y\"; \"z\" \"w\"]), [\"a/x\" \"c/y\"; \"b/z\" \"d/w\"])",
             "isequal(fullfile(\"a\", 'b'), \"a/b\") && isstring(fullfile(\"a\", 'b')) && ischar(fullfile('a', 'b'))",
             "unsetenv({'EL_A', 'EL_B', 'EL_C', 'EL_D'}); ~any(isenv([\"EL_A\" \"EL_D\"]))",
         });
  EXPECT_EQ(c("copyfile('a1.t', 'b.t', 'x')"), "error Eigenkleid:copyfile:badOption");
  EXPECT_EQ(c("setenv({'EL_A', 'EL_B', 'EL_C'}, {'1', '2'})"), "error Eigenkleid:setenv:badSize");
  c("cd(old); rmdir(d, 's')");
}

// The results agree with GNU Octave 11.3, which keeps its preferences in a file with another name.
TEST(Interp, Preferences) {
  Classes c;
  c("before = getenv('EIGENKLEID_PREFDIR'); d = fullfile(tempname(), 'p'); setenv('EIGENKLEID_PREFDIR', d)");
  expectTrue(c,
             {
                 "isequal(getpref(), []) && isequal(getpref('g'), []) && ~ispref('g') && ~isfolder(d)",
                 "strcmp(prefdir, d) && isfolder(d)",
                 "setpref('g', 'p', 1:3); isequal(getpref('g', 'p'), 1:3)",
                 "isequal(getpref('g', {'p'; 'q'}, {0; {'x'}}), {1:3; {'x'}}) && isequal(getpref('g', 'q'), {'x'})",
                 "setpref('a b', {'c d', 'e'}, {1, []}); isequal(getpref('a b', {'e', 'c d'}), {[], 1})",
                 "isequal(ispref('g', {'p'; 'z'}), [true; false]) && isequal(ispref('n', {'p', 'z'}), [false false])",
                 "isequal(fieldnames(getpref()), {'g'; 'a b'})",
                 "addpref('g', 'r', \"s\"); in = getpref('g'); isequal(in.r, \"s\")",
                 "rmpref('g', {'p', 'q', 'r'}); ispref('g') && isempty(fieldnames(getpref('g')))",
                 "rmpref('g'); ~ispref('g') && ispref('a b')",
                 "isequal({dir(d).name}, {'.', '..', 'preferences.mat'})",
             });
  EXPECT_EQ(c("getpref('a b', 'no')"), "error Eigenkleid:getpref:notFound");
  EXPECT_EQ(c("addpref('a b', {'n', 'e'}, {1, 2})"), "error Eigenkleid:addpref:exists");
  EXPECT_EQ(c("ispref('a b', 'n')"), "logical 1x1 0");
  EXPECT_EQ(c("rmpref('no')"), "error Eigenkleid:rmpref:notFound");
  EXPECT_EQ(c("rmpref('a b', {'e', 'no'})"), "error Eigenkleid:rmpref:notFound");
  EXPECT_EQ(c("ispref('a b', 'e')"), "logical 1x1 1");
  EXPECT_EQ(c("setpref('g', {'a', 'b'}, 1)"), "error Eigenkleid:setpref:badInput");
  EXPECT_EQ(c("setpref('a b', 'e', inline('x'))"), "error Eigenkleid:save:notSupported");
  EXPECT_EQ(c("getpref('a b', 'e')"), "double 0x0");
  c("rmdir(fileparts(d), 's'); setenv('EIGENKLEID_PREFDIR', before)");
}

// Octave has no memmapfile; the calls are those of JSONLab, EEGLAB and FieldTrip.
TEST(Interp, MemoryMappedFile) {
  Classes c;
  c("f = tempname(); id = fopen(f, 'w'); fwrite(id, uint8(1:40)); fclose(id)");
  expectTrue(
      c,
      {
          "m = memmapfile(f); isequal(m.Data, uint8(1:40)') && ~m.Writable && m.Offset == 0",
          "m = memmapfile(f, 'offset', 4, 'format', 'int16'); isequal(size(m.Data), [18 1]) && isequal(m.Data(2:3), "
          "typecast(uint8(7:10)', 'int16'))",
          "r = {'uint8', [1 5], 'x'}; m = memmapfile(f, 'writable', false, 'offset', 9, 'format', r); "
          "isequal(m.Data(1).x, uint8(10:14)) && isequal(size(m.Data), [6 1]) && isequal(m.Data(6).x(end), uint8(39))",
          "m = memmapfile(f, 'writable', true, 'offset', 9, 'format', r, 'repeat', 1); m.Data.x = uint8('hello'); id = "
          "fopen(f); b = fread(id, Inf, '*uint8')'; fclose(id); isequal(b, uint8([1:9 'hello' 15:40]))",
          "r = {'int32', [1 1], 'a'; 'uint8', [1 4], 'b'; 'single', [1 2], 'c'}; m = memmapfile(f, 'Format', r, "
          "'Offset', 0, 'Writable', true); s = m.Data; isequal(size(s), [2 1]) && isequal(fieldnames(s), {'a'; 'b'; "
          "'c'}) && isequal(m.Data(2).b, uint8(21:24))",
          "s(2).a = int32(-7); m.Data = s; m.Data(2).c(2) = 1.5; m.Data(1).a == s(1).a && m.Data(2).a == -7 && "
          "m.Data(2).c(2) == 1.5 && isequal(m.Data(2).b, uint8(21:24))",
          "m = memmapfile(f, 'writable', true, 'format', {'single', [2 5], 'x'}); x = single(reshape(1:10, 2, 5)); "
          "m.Data.x = x; isequal(m.Data.x, x) && isequal(m.Data.x(:, 3:4), x(:, 3:4)) && isequal(m.Data.x(2, [5 1]), "
          "x(2, [5 1])) && isequal(m.Data.x([4 9]), x([4 9])) && isequal(m.Data.x(:), x(:)) && "
          "isequal(m.Data.x(x > 8), x(x > 8)) && isequal(m.Data.x(end, end), x(end, end))",
          "m.Data.x(:, [2 4]) = 0; m.Data.x(1, :) = -1; x(:, [2 4]) = 0; x(1, :) = -1; isequal(m.Data.x, x)",
          "m = memmapfile(f, 'writable', true, 'format', {'single', [1 2 5], 'x'}); y = reshape(x, 1, 2, 5); "
          "m.Data.x(1, :, 3) = [8 9]; y(1, :, 3) = [8 9]; isequal(m.Data.x, y) && isequal(m.Data.x(1, 2, 2:3), y(1, 2, "
          "2:3)) && isequal(m.Data.x(1, 4:7), y(1, 4:7))",
          "m = memmapfile(f, 'writable', true, 'format', 'uint16', 'repeat', 6); m.Data([5 2]) = [1 2]; "
          "isequal(size(m.Data), [6 1]) && isequal(m.Data([2 5]), uint16([2; 1]))",
      });
  EXPECT_EQ(c("m.Data(7)"), "error Eigenkleid:badsubscript");
  EXPECT_EQ(c("m.Data(7) = 1"), "error Eigenkleid:memmapfile:badInput");
  EXPECT_EQ(c("m.Data = 1"), "error Eigenkleid:memmapfile:badInput");
  EXPECT_EQ(c("m = memmapfile(f); m.Data(1) = 1"), "error Eigenkleid:memmapfile:notWritable");
  EXPECT_EQ(c("m = memmapfile(f, 'Offset', 50); m.Data"), "error Eigenkleid:memmapfile:tooSmall");
  EXPECT_EQ(c("memmapfile([f 'no'])"), "error Eigenkleid:memmapfile:cannotOpen");
  EXPECT_EQ(c("memmapfile(f, 'Format', 'int7')"), "error Eigenkleid:memmapfile:badInput");
  EXPECT_EQ(c("memmapfile(f, 'No', 1)"), "error Eigenkleid:memmapfile:badOption");
  c("delete(f)");
}

// The texts are those of GNU Octave 11.3 for the same files, except for a name such as f>g, a folder and a library
// function.
TEST(Interp, HelpOfFiles) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_help_" + std::to_string(std::random_device{}()));
  const auto file = [&](const char* name, const char* text) {
    fs::create_directories((dir / name).parent_path());
    std::ofstream(dir / name) << text;
  };
  file(
      "f1.m",
      "function y = f1(x)\n% F1 first\n%   second\n%\n% last\n\n% not this\ny = x;\nend\nfunction g\n% G local\nend\n");
  file("f2.m", "% Copyright 2020 Someone\n\n% before\nfunction y = f2(x)\n% inside\ny = x;\n");
  file("f3.m", "function f3(a, ...\n   b)\n%{\nblock\n  two\n%}\nx = 1;\n");
  file("f4.m", "function f4\nx = 1;\n% late\n");
  file("s1.m", "%% S1\n%% two\nx = 1;\n% other\n");
  file("s2.m", "x = 1;\n% late\n");
  file("c1.m",
       "% C1 class\nclassdef c1\nproperties\n p1 % trailing\n % above\n p2\nend\nmethods\n function m(o)\n % M help\n "
       "end\nend\nend\n");
  file("+pk/q.m", "function q\n% PKQ\nend\n");
  file("@c2/c2.m", "function o = c2\n% C2\no = class(struct(), 'c2');\n");
  file("@c2/om.m", "function om(o)\n% OM\n");
  file("sub/Contents.m", "% Contents of sub\n%  a - thing\n");
  Classes c;
  c.q.in.addPath(dir.string());
  c("t = @(s) sprintf(s); d = '" + dir.string() + "'");
  expectTrue(
      c,
      {
          "strcmp(help('f1'), t(' F1 first\\n   second\\n\\n last\\n')) && strcmp(help('f1.m'), help('f1')) && "
          "strcmp(help(\"f1\"), help('f1')) && strcmp(doc('f1'), help('f1'))",
          "strcmp(help('f1>g'), t(' G local\\n')) && strcmp(help(fullfile(d, 'f1.m')), help('f1'))",
          "strcmp(help('f2'), t(' before\\n')) && strcmp(help('f3'), t('block\\n  two\\n'))",
          "strcmp(help('f4'), t('undocumented function: f4\\n')) && strcmp(help('s1'), t(' S1\\n two\\n'))",
          "strcmp(help('c1'), t(' C1 class\\n')) && strcmp(help('c1.m'), t(' M help\\n')) && strcmp(help('c1/m'), "
          "help('c1.m')) && strcmp(help('c1.p1'), t(' trailing\\n')) && strcmp(help('c1>p2'), t(' above\\n'))",
          "strcmp(help('pk.q'), t(' PKQ\\n')) && strcmp(help('c2'), t(' C2\\n')) && strcmp(help('@c2/om'), t(' "
          "OM\\n')) && strcmp(help('c2.om'), help('@c2/om'))",
          "strcmp(help('sub'), t(' Contents of sub\\n  a - thing\\n')) && contains(help('sin'), 'library function')",
          "s = evalc('help f1'); strcmp(s, [t('''f1'' is a function from the file ') fullfile(d, 'f1.m') t('\\n\\n') "
          "help('f1') t('\\n')])",
          "strcmp(which('c1.m'), fullfile(d, 'c1.m')) && strcmp(which('c2/om'), fullfile(d, '@c2', 'om.m')) && "
          "strcmp(which('f1>g'), fullfile(d, 'f1.m')) && isempty(which('f1>no')) && isempty(which('f1/g'))",
          "contains(evalc('help'), 'class.method')",
      });
  EXPECT_EQ(c("help('s2')"), "error Eigenkleid:help:notDocumented");
  for (const char* name : {"nosuch", "f1.g", "f1/g", "f1>no", "@c1/m", "", "c1.no"})
    EXPECT_EQ(c("help('" + std::string(name) + "')"), "error Eigenkleid:help:notFound") << name;
  EXPECT_EQ(c("help(5)"), "error Eigenkleid:help:badInput");
  fs::remove_all(dir);
}

TEST(Interp, OlderNames) {
  Classes c;
  expectTrue(
      c, {"isequal(str2mat('a', '', 'bcd'), ['a  '; '   '; 'bcd']) && isequal(str2mat('PET', 'FMRI'), char('PET', "
          "'FMRI'))",
          "s = nargchk(1, 2, 3, 'struct'); strcmp(s.identifier, 'Eigenkleid:nargchk:tooManyInputs')",
          "[a, b] = strread('10:x', '%d%s', 'delimiter', ':'); a == 10 && isequal(b, {'x'})",
          "a = strread(sprintf('ab c\\nd'), '%s', 'delimiter', '\\n', 'whitespace', ''); isequal(a, {'ab c'; 'd'})"});
}

// Octave 11.3 writes numbers from 2^63 on as -2^63 and tiny ones as 0, and leaves out the imaginary part.
TEST(Interp, JsonEncodeNotAsOctave) {
  Classes c;
  EXPECT_EQ(run("strcmp(jsonencode([1e20 1e21 -1.5e300 5e-324]), '[100000000000000000000,1e21,-1.5e300,5e-324]')"),
            "logical 1x1 1");
  EXPECT_EQ(run("strcmp(jsonencode(containers.Map([3 0.5], {1, 'x'})), '{\"0.5\":\"x\",\"3\":1}')"), "logical 1x1 1");
  EXPECT_EQ(run("strcmp(jsonencode([\"a\" \"b\"]), '[\"a\",\"b\"]') && strcmp(jsonencode(\"a\"), '\"a\"')"),
            "logical 1x1 1");
  EXPECT_EQ(run("t = char([228 8364 55357 56832]); strcmp(jsondecode(jsonencode(t)), t)"), "logical 1x1 1");
  // Dates as in ISO 8601, with parts of a second only when there are any.
  EXPECT_EQ(run("strcmp(jsonencode(struct('t', datetime(2024, 3, 5, 6, 7, 8), 'u', seconds(90))), "
                "'{\"t\":\"2024-03-05T06:07:08\",\"u\":\"00:01:30\"}')"),
            "logical 1x1 1");
  EXPECT_EQ(run("d = datetime(2024, [1 2], 3, 4, 5, [6.25 7]); d(2) = NaT; strcmp(jsonencode(d), "
                "'[\"2024-01-03T04:05:06.250\",null]')"),
            "logical 1x1 1");
  EXPECT_EQ(run("strcmp(jsonencode(datetime(2024, 3, 5, 'TimeZone', 'UTC')), '\"2024-03-05T00:00:00Z\"') && "
                "strcmp(jsonencode([hours(1.5) seconds(0.25)]), '[\"01:30:00.000\",\"00:00:00.250\"]') && "
                "strcmp(jsonencode(categorical({'a', ''})), '[\"a\",null]')"),
            "logical 1x1 1");
  EXPECT_EQ(c("rand('twister', 4); n = 0; for k = 1:2000, x = typecast(uint32(floor(rand(1, 2) * 2^32)), 'double'); "
              "n = n + (isfinite(x) && jsondecode(jsonencode(x)) ~= x); end, n"),
            "double 1x1 0");
  EXPECT_EQ(
      run("s = struct('a', {{1; 'b'}}, 'c', magic(3), 'd', struct('e', {1; 2})); isequal(jsondecode(jsonencode(s)), "
          "s) && isequal(jsondecode(jsonencode(s, 'PrettyPrint', true)), s)"),
      "logical 1x1 1");
  EXPECT_EQ(c("jsonencode(1 + 2i)"), "error Eigenkleid:jsonencode:unsupported");
  EXPECT_EQ(c("jsonencode(table(1))"), "error Eigenkleid:jsonencode:unsupported");
  EXPECT_EQ(c("jsonencode(1, 'No', true)"), "error Eigenkleid:jsonencode:badOption");
}

TEST(Interp, PrintfNotAsOctave) {
  // %s takes codes up to 65535 as characters, and shows other numbers.
  EXPECT_EQ(run("isequal(sprintf('|%s|', [102 300 111]), ['|' char([102 300 111]) '|'])"), "logical 1x1 1");
  EXPECT_EQ(run("strcmp(sprintf('|%s|', [102 1.5 111]), '|f||1.5||o|')"), "logical 1x1 1");
  EXPECT_EQ(run("strcmp(sprintf('|%s|', [72 105], pi), '|Hi||3.141592653589793|')"), "logical 1x1 1");
  EXPECT_EQ(run("sprintf('%c|', char([228 98]))"), "char 1x4 228 124 98 124");
  EXPECT_EQ(run("sprintf('%c|', \"ab\")"), "char 1x4 97 124 98 124");
  EXPECT_EQ(run("sprintf('%4s|%-3s|%.1s|', char([228 246]), char(228), char([228 246]))"),
            "char 1x11 32 32 228 246 124 228 32 32 124 228 124");
}

// A char is a UTF-16 unit, and '.' matches one Unicode character.
TEST(Interp, RegexpOutsideAscii) {
  const std::string s = "s = char([226 233 55357 56898 239]); ";  // two units for the third character
  EXPECT_EQ(run(s + "regexp(s, '.')"), "double 1x4 1 2 3 5");
  EXPECT_EQ(run(s + "regexp(s, '.', 'end')"), "double 1x4 1 2 4 5");
  EXPECT_EQ(run("regexp(char([195 162 195 169 240 159 153 130 195 175]), '.')"), "double 1x10 1 2 3 4 5 6 7 8 9 10");
  EXPECT_EQ(run(s + "c = regexp(['x' s], '(..)(?<n>.)$', 'tokenExtents'); c{1}"), "double 2x2 3 6 5 6");
  EXPECT_EQ(run(s + "n = regexp(s, '(?<a>.)(?<b>.)$', 'names'); [double(n.a) double(n.b)]"),
            "double 1x3 55357 56898 239");
  EXPECT_EQ(run(s + "c = regexp(s, s(3:4), 'split'); [double(c{1}) 0 double(c{2})]"), "double 1x4 226 233 0 239");
  EXPECT_EQ(run(s + "c = regexp(s, '[^a-z]', 'match', 'once'); double(c)"), "double 1x1 226");
  EXPECT_EQ(run(s + "regexprep(s, '.', '-')"), "char 1x4 45 45 45 45");
  EXPECT_EQ(run(s + "double(regexprep(s, '(.)$', '$1$1'))"), "double 1x6 226 233 55357 56898 239 239");
  EXPECT_EQ(run(s + "regexp(s, ['(?<=' s(2) ')' s(3:4)])"), "double 1x1 3");
  EXPECT_EQ(run("[regexpi(char(201), char(233)) isempty(regexp(char(201), char(233)))]"), "double 1x2 1 1");
}

// The second output of fgets has the characters that end the line.
TEST(Interp, FgetsLineEnd) {
  EXPECT_EQ(run("f = tempname(); h = fopen(f, 'w'); fprintf(h, 'ab\\ncd\\r\\nef'); fclose(h); h = fopen(f); "
                "[a, p] = fgets(h); [b, q] = fgets(h); [c, r] = fgets(h); [d, t] = fgets(h); fclose(h); delete(f); "
                "{double(p), double(b), double(q), c, r, d, t}"),
            "cell 1x7 {double 1x1 10 ; double 1x4 99 100 13 10 ; double 1x2 13 10 ; char 1x2 101 102 ; char 0x0 ; "
            "double 1x1 -1 ; char 0x0}");
}

// Scripts in a private folder are visible to the functions and scripts next to that folder and in it.
TEST(Interp, PrivateScripts) {
  namespace fs = std::filesystem;
  const fs::path dir = freshPath("el_private_scripts");
  fs::create_directories(dir / "private");
  const auto write = [&](const char* name, const char* text) { std::ofstream(dir / name) << text; };
  write("elStart.m", "function x = elStart()\nelFirst\nend\n");
  write("elStartScript.m", "elFirst\n");
  write("private/elFirst.m", "x = 5;\nelSecond\n");
  write("private/elSecond.m", "x = elAdd(x);\n");
  write("private/elAdd.m", "function x = elAdd(x), x = x + 1; end\n");
  Interp in;
  in.addPath(dir.string());
  EXPECT_EQ(interp::repr(in.eval("elStart()")), "double 1x1 6");
  EXPECT_EQ(interp::repr(in.eval("elStartScript; x")), "double 1x1 6");
  EXPECT_THROW(in.eval("elSecond"), Eigenkleid::Error);
  fs::remove_all(dir);
}

// Local, nested and private functions come before the methods of a class, also before private methods. obj.method() is
// the method. GNU Octave 11.3 gives the same.
TEST(Interp, OwnFunctionsComeBeforeMethods) {
  namespace fs = std::filesystem;
  const fs::path dir = freshPath("el_own_functions");
  fs::create_directories(dir / "private");
  fs::create_directories(dir / "@elOldC" / "private");
  const auto write = [&](const char* name, const std::string& text) { std::ofstream(dir / name) << text; };
  const auto gives = [](const std::string& head, const std::string& r) {
    return "function r = " + head + ", r = '" + r + "'; end\n";
  };
  write("elKind.m", "classdef elKind\n  methods\n" + gives("elA(x, y)", "method") + gives("elB(x)", "method") +
                        gives("elC(x)", "method") + "function r = both(x), r = [elC(x) ' ' x.elC()]; end\n  end\n" +
                        "  methods (Access = private)\n" + gives("elD(x)", "method") + "  end\nend\n" +
                        gives("elC(x)", "local"));
  write("private/elB.m", gives("elB(x)", "private"));
  write("elUse.m",
        "function r = elUse(x)\nf = @(q) elA(q, q); g = @elD;\n"
        "r = {elA(x, x), x.elA(x), elB(x), feval(@elA, x, x), feval('elA', x, x), elD(x), feval('elD', x), g(x), f(x), "
        "nest(x), x.elB(), elC(x), cellfun(@elD, {x}, 'UniformOutput', false)};\nr{end} = r{end}{1};\n"
        "r = strjoin(r, ' ');\nend\n" +
            gives("elA(x, y)", "local") + gives("elD(x)", "local") + "function r = nest(x), r = elD(x); end\n");
  write("elPlain.m", "function r = elPlain(x), r = elA(x, x); end\n");
  write("@elOldC/elOldC.m", "function o = elOldC(), o = class(struct('a', 1), 'elOldC'); end\n");
  write("@elOldC/go.m", "function r = go(o), r = [elP(o) ' ' elL(o) ' ' elM(o)]; end\n" + gives("elL(o)", "local"));
  for (const char* f : {"elP", "elL", "elM"})
    write((std::string("@elOldC/") + f + ".m").c_str(), gives(f + std::string("(o)"), "method"));
  write("@elOldC/private/elP.m", gives("elP(o)", "private"));
  Interp in;
  in.addPath(dir.string());
  const auto text = [&](const char* code) { return in.eval(code).text(); };
  EXPECT_EQ(text("x = elKind(); elUse(x)"),
            "local method private local local local local local local local method method local");
  EXPECT_EQ(text("elPlain(x)"), "method");
  EXPECT_EQ(text("elA(x, x)"), "method");
  EXPECT_EQ(text("both(x)"), "local method");
  EXPECT_EQ(text("go(elOldC())"), "private local method");
  EXPECT_THROW(in.eval("elD(x)"), Eigenkleid::Error);
  fs::remove_all(dir);
}

// One name for a local function, a private function, a method, a file on the search path and a function of the library
// for symbolic values: the first two come first, then the class of the argument decides.
TEST(Interp, OneNameInAllPlaces) {
  namespace fs = std::filesystem;
  const fs::path dir = freshPath("el_one_name");
  fs::create_directories(dir / "inner" / "private");
  const auto write = [&](const char* name, const std::string& text) { std::ofstream(dir / name) << text; };
  const auto gives = [](const std::string& r) { return "function r = hessian(varargin), r = '" + r + "'; end\n"; };
  const std::string all =
      "k = elHess(); x = sym('x');\nr = {hessian(k), hessian(x^2, x), hessian(5), feval('hessian', x^2, x), "
      "k.hessian()};\nr(cellfun(@(q) isa(q, 'sym'), r)) = {'library'};\nr = strjoin(r, ' ');\nend\n";
  write("elHess.m", "classdef elHess\n  methods\n" + gives("method") + "  end\nend\n");
  write("hessian.m", gives("path"));
  write("elNone.m", "function r = elNone()\n" + all);
  write("elLocal.m", "function r = elLocal()\n" + all + gives("local"));
  write("inner/elPrivate.m", "function r = elPrivate()\n" + all);
  write("inner/private/hessian.m", gives("private"));
  Quiet q;
  q.in.addPath((dir / "inner").string());
  q.in.addPath(dir.string());
  EXPECT_EQ(q.in.eval("elNone()").text(), "method library path library method");
  EXPECT_EQ(q.in.eval("elLocal()").text(), "local local local local method");
  EXPECT_EQ(q.in.eval("elPrivate()").text(), "private private private private method");
  fs::remove_all(dir);
}

// A handle means the function that its maker sees, and not a local function of the file that calls it. A private method
// of a class of the program comes first inside the class. GNU Octave 11.3 gives the same.
TEST(Interp, HandlesKeepTheirFunction) {
  namespace fs = std::filesystem;
  const fs::path dir = freshPath("el_handle_scope");
  fs::create_directories(dir);
  const auto write = [&](const char* name, const char* text) { std::ofstream(dir / name) << text; };
  write("elCalls.m", "function y = elCalls(f), y = f(1); end\nfunction y = elThing(varargin), y = 'local'; end\n");
  write("elThing.m", "function y = elThing(varargin), y = 'file'; end\n");
  write("elPriv.m", "function y = elPriv(varargin), y = 'file'; end\n");
  write(
      "elOwner.m",
      "classdef elOwner\n  methods\n    function y = run(o, f), y = f(o); end\n    function y = plain(o, f), y = f(1); "
      "end\n  end\n  methods (Access = private)\n    function y = elPriv(o), y = 'method'; end\n  end\nend\n"
      "function y = elThing(varargin), y = 'local'; end\n");
  Interp in;
  in.addPath(dir.string());
  const auto text = [&](const char* code) { return in.eval(code).text(); };
  EXPECT_EQ(text("elCalls(@elThing)"), "file");
  EXPECT_EQ(text("elCalls(str2func('elThing'))"), "file");
  EXPECT_EQ(text("o = elOwner(); run(o, @elThing)"), "file");
  EXPECT_EQ(text("plain(o, @elThing)"), "file");
  EXPECT_EQ(text("run(o, @elPriv)"), "method");
  EXPECT_EQ(text("plain(o, @elPriv)"), "file");
  EXPECT_THROW(in.eval("f = @elPriv; f(o)"), Eigenkleid::Error);
  fs::remove_all(dir);
}

// save with '-skipunsupported' leaves out the variables that have no form in the file.
TEST(Interp, SaveSkipsUnsupportedValues) {
  const std::string f = "f = [tempname() '.mat']; a = 1; b = inline('x'); c = {1, b}; d.x = 1; d.h = b; s = \"t\"; ";
  EXPECT_EQ(run(f + "n = save(f, 'a', 'b', 'c', 'd', 's', '-skipunsupported'); w = load(f); delete(f); "
                    "strjoin([n {'|'} fieldnames(w)'], ' ')"),
            run("'b c d | a s'"));
  EXPECT_EQ(run(f + "n = save(f, 'a', '-skipunsupported'); delete(f); n"), "cell 1x0 {}");
  EXPECT_EQ(run(f + "n = save(f, '-struct', 'd', '-skipunsupported'); w = load(f); delete(f); {n{1}, w.x}"),
            "cell 1x2 {char 1x1 104 ; double 1x1 1}");
  EXPECT_EQ(run(f + "try, save(f, 'b'); r = ''; catch e, r = e.identifier; end; strcmp(r, "
                    "'Eigenkleid:save:notSupported')"),
            "logical 1x1 1");
  EXPECT_EQ(run(f + "x = save(f, 'a'); x"), "error");
}

// Objects in MAT files. The values come from the cases of GNU Octave's next version and from the definitions here.
TEST(Interp, SaveObjects) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_save_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir);
  const std::string classes =
      "classdef Node < handle\n  properties, name = ''; next; end\n  properties (Transient), cache = 1; end\n"
      "  properties (Dependent), twice; end\n  methods, function v = get.twice(o), v = [o.name o.name]; end, end\nend\n"
      "classdef Val\n  properties, x = 1; y; end\n  properties (Access = private), z = 5; end\n"
      "  methods, function o = Val(x), if nargin, o.x = x; o.z = 2 * x; end, end\n"
      "  function r = getz(o), r = o.z; end, end\nend\n"
      "classdef Num < double\n  methods, function o = Num(x), if ~nargin, x = 0; end, o@double(x); end, end\nend\n"
      "classdef Col < int32\n  enumeration, Red(1), Blue(7), end\nend\nclassdef Hue\n  enumeration, Up, Down, "
      "end\nend\n"
      "classdef Conv\n  properties, a = 0; end\n  methods, function s = saveobj(o), s = [o.a, 99]; end, end\n"
      "  methods (Static), function o = loadobj(v), o = Conv(); o.a = v(1) + v(2); end, end\nend\n"
      "classdef Setter\n  properties, c = 0; b = 0; end\n  properties (Transient), trace = ''; end\n"
      "  methods\n    function o = set.b(o, v), o.trace = [o.trace 'b']; o.b = v + 100; end\n"
      "    function o = set.c(o, v), o.trace = [o.trace 'c']; o.c = v; end\n  end\nend\n"
      "classdef (ConstructOnLoad) Built\n  properties, a = 0; end\n  properties (Transient), t; end\n"
      "  methods, function o = Built(), o.a = 1; o.t = 6; end, end\nend\n"
      "classdef Fails\n  properties, a = 1; end\n  methods, function s = saveobj(o), error('no saving'); end, "
      "end\nend\n";
  Quiet q;
  q.in.eval(classes + "f = '" + (dir / "a.mat").string() + "';");
  const auto yes = [&](const std::string& code) {
    EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code << "\n" << q.err;
  };
  q.in.eval(
      "a = Node(); a.name = 'a'; b = Node(); b.name = 'b'; a.next = b; b.next = a; a.cache = 9; "
      "v = [Val(3), Val(4); Val(), Val(6)]; n = Num([1 2; 3 4]); c = [Col.Blue, Col.Red, Col.Blue]; h = Hue.Down; "
      "k = {Val(8), \"str\", struct('q', a), {c}}; m = containers.Map({'x', 'y'}, {1, a}); s = Conv(); s.a = 1; "
      "e = Val.empty(0, 2); g = Setter(); g.b = 1; u = Built(); u.a = 10; u.t = 7; "
      "save(f, 'a', 'b', 'v', 'n', 'c', 'h', 'k', 'm', 's', 'e', 'g', 'u'); w = load(f);");
  yes("w.a.next == w.b && w.b.next == w.a && w.a ~= a");
  yes("w.a.cache == 1 && strcmp(w.a.twice, 'aa')");
  yes("isequal(size(w.v), [2 2]) && isequal([w.v.x], [3 1 4 6]) && isequal([getz(w.v(1, 2)), getz(w.v(2, 1))], [8 5])");
  yes("isa(w.n, 'Num') && isequal(double(w.n), [1 2; 3 4])");
  yes("isequal(w.c, c) && w.h == Hue.Down && w.k{4}{1}(1) == Col.Blue");
  yes("w.k{1}.x == 8 && isequal(w.k{2}, \"str\") && w.k{3}.q == w.a && w.m('y') == w.a && w.m('x') == 1");
  yes("w.s.a == 100 && isa(w.e, 'Val') && isequal(size(w.e), [0 2])");
  yes("strcmp(w.g.trace, 'cb') && w.g.b == 201 && w.u.a == 10 && w.u.t == 6");
  EXPECT_EQ(q.err, "");
  // Other variables in the file stay, with their objects.
  yes("z = 1; save(f, 'z', '-append'); w = load(f); w.a.next == w.b && w.z == 1");
  // An error in saveobj leaves the file as it was.
  yes("x = Fails(); try, save(f, 'x'); catch err, end; w = load(f); strcmp(err.message, 'no saving') && w.z == 1");
  yes("r = save(f, 'v', 'n', '-skipunsupported'); isempty(r)");
  // A long chain of objects.
  yes("p = Node(); for j = 1:500, t = Node(); t.next = p; p = t; end, save(f, 'p'); w = load(f); t = w.p; j = 0; "
      "while ~isempty(t), t = t.next; j = j + 1; end, j == 501");
  // Without the classes the values are in structures; a class with other properties gets what it has.
  q.in.eval("v = Val(3); c = [Col.Blue, Col.Red, Col.Blue]; save(f, 'v', 'c');");
  Quiet other;
  other.in.eval("w = load('" + (dir / "a.mat").string() + "');");
  EXPECT_EQ(interp::repr(other.in.eval("isstruct(w.v) && w.v.x == 3 && w.v.z == 6 && isequal(w.c.ValueNames, "
                                       "{'Blue'; 'Red'}) && isequal(w.c.Values, int32([7; 1])) && "
                                       "isequal(w.c.ValueIndices, uint32([1 2 1]))")),
            "logical 1x1 1");
  EXPECT_NE(other.err.find("class 'Val' is not found"), std::string::npos) << other.err;
  Quiet changed;
  changed.in.eval(
      "classdef Val\n  properties, x = 0; w = 2; end\nend\nclassdef Col < int32\n  enumeration, Red(1), Blue(8), end\n"
      "end\nw = load('" +
      (dir / "a.mat").string() + "');");
  EXPECT_EQ(changed.in.eval("w.v.x + w.v.w + double(w.c(1))").scalarDouble(), 13);
  EXPECT_NE(changed.err.find("'z' does not exist"), std::string::npos) << changed.err;
  EXPECT_NE(changed.err.find("member 'Blue'"), std::string::npos) << changed.err;
  fs::remove_all(dir);
}

// Files on the search path: subfunctions, nested functions, private folders and @class methods.
TEST(Interp, FunctionFiles) {
  namespace fs = std::filesystem;
  fs::path dir = fs::temp_directory_path() / ("eigenkleid_test_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir / "private");
  fs::create_directories(dir / "@cell");
  auto write = [&](const char* name, const char* text) { std::ofstream(dir / name) << text; };
  write("outer1.m",
        "function [r, h, g] = outer1(n)\n total = 0; for k = 1:n, add(k); end, r = [total, hidden(2)];\n"
        " h = @count; g = @(x) local(x) + total;\n"
        " function add(v), total = total + v; inner(); function inner(), total = total + 0.5; end, end\n"
        " function c = count(), total = total + 1; c = total; end\nend\nfunction y = local(x), y = 10 * x; end\n");
  write("private/hidden.m", "function y = hidden(x), y = -x; end\n");
  write("@cell/plus.m", "function c = plus(a, b), c = cellfun(@plus, a, b, 'UniformOutput', false); end\n");
  write("where.m", "function [a, b] = where(), a = mfilename(); s = dbstack; b = s(1).name; end\n");
  Interp in;
  in.setOutput([](const std::string&, bool) {});
  in.addPath(dir.string());
  EXPECT_EQ(interp::repr(in.eval("[r, h, g] = outer1(3); [r, h(), h(), g(1)]")), "double 1x5 7.5 -2 8.5 9.5 17.5");
  EXPECT_EQ(interp::repr(in.eval("c = {1, 2} + {3, 4}; [c{:}]")), "double 1x2 4 6");
  EXPECT_EQ(interp::repr(in.eval("[a, b] = where(); [a b]")), "char 1x10 119 104 101 114 101 119 104 101 114 101");
  // Inside the method its name means the builtin function for the elements; equal nested names stay apart.
  EXPECT_EQ(interp::repr(in.eval("c = {{1}, 2} + {{3}, 4}; [c{1}{1}, c{2}]")), "double 1x2 4 6");
  write("twins.m",
        "function r = twins(), r = [one() two()]; end\nfunction r = one()\n function set(), r = 1; end\n set();\nend\n"
        "function r = two()\n function set(), r = 2; end\n set();\nend\n");
  EXPECT_EQ(interp::repr(in.eval("twins()")), "double 1x2 1 2");
  EXPECT_THROW(in.eval("hidden(1)"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("local(1)"), Eigenkleid::Error);
  EXPECT_EQ(interp::repr(in.eval("try, outer1({}, 1, 2); catch e, end; n = 0; "
                                 "try, outer1('a', 2); catch e, n = 1; end; n")),
            "double 1x1 1");
  fs::remove_all(dir);
}

// Local functions of a class file, declarations on one line, and varargin in nested functions.
TEST(Interp, LanguageFiles) {
  namespace fs = std::filesystem;
  fs::path dir = fs::temp_directory_path() / ("eigenkleid_test_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir);
  auto write = [&](const char* name, const char* text) { std::ofstream(dir / name) << text; };
  write("ElLocal.m",
        "classdef ElLocal\n properties v double = 4; end\n properties\n w {elCheck(w)} = elStart()\n end\nend\n"
        "function elCheck(x), if x < 0, error('Eigenkleid:test:negative', 'negative'); end, end\n"
        "function r = elStart(), r = 7; end\n");
  write("ElColon.m", "classdef ElColon\n methods\n function r = colon(varargin), r = 10 * nargin; end\n end\nend\n");
  write("oneline.m", "function r = oneline(a)\n arguments, a double = 3; end\n r = 2 * a;\nend\n");
  write("oneline2.m", "function r = oneline2(a)\n arguments a double; end\n r = class(a);\nend\n");
  write("nestargs.m",
        "function r = nestargs(varargin)\n r = own(5) + outer();\n"
        " function r = own(varargin), r = varargin{1}; end\n function r = outer(), r = varargin{1}; end\nend\n");
  write("passout.m", "function varargout = passout(), [varargout{1:nargout}] = max([4 9]); end\n");
  Interp in;
  in.setOutput([](const std::string&, bool) {});
  in.addPath(dir.string());
  EXPECT_EQ(interp::repr(in.eval("o = ElLocal(); [o.v, o.w]")), "double 1x2 4 7");
  EXPECT_THROW(in.eval("o.w = -1;"), Eigenkleid::Error);
  EXPECT_EQ(interp::repr(in.eval("[1:ElColon(), ElColon():2:3]")), "double 1x2 20 30");
  EXPECT_THROW(in.eval("1:ElLocal();"), Eigenkleid::Error);
  EXPECT_EQ(interp::repr(in.eval("[oneline(), oneline(1)]")), "double 1x2 6 2");
  EXPECT_EQ(interp::repr(in.eval("strcmp(oneline2(int8(1)), 'double')")), "logical 1x1 1");
  EXPECT_EQ(interp::repr(in.eval("nestargs(20)")), "double 1x1 25");
  EXPECT_EQ(interp::repr(in.eval("passout(); a = ans; [b, c] = passout(); [a, b, c]")), "double 1x3 9 9 2");
  EXPECT_EQ(interp::repr(in.eval("n = 2^20; b = (1:n)' .* speye(n); c = speye(n) ./ [0, ones(1, n - 1)]; "
                                 "[nnz(b), full(b(9, 9)), nnz(c), full(c(1, 1))]")),
            "double 1x4 1048576 9 2097151 Inf");
  fs::remove_all(dir);
}

TEST(Interp, ScriptWithLocalFunctions) {
  Classes c;
  EXPECT_EQ(c("localscript; [lq, lh(5)]"), "double 1x2 6 11");
  EXPECT_EQ(c("helper(1)"), "error Eigenkleid:UndefinedFunction");
}

TEST(Interp, TableFilesAndText) {
  Classes c;
  c("T = table([1; 2], [\"a\"; \"bc\"], 'VariableNames', {'x', 's'}, 'RowNames', {'r1', 'r2'}); "
    "T.Properties.VariableUnits = {'m', ''}; f = [tempname '.mat']; q = {\"in a cell\", T}; k.s = [\"\" \"λ\"]; "
    "save(f, 'T', 'q', 'k')");
  expectTrue(
      c,
      {
          "L = load(f); isequal(L.T, T) && isequal(L.T.Properties.RowNames, {'r1'; 'r2'})",
          "isequal(L.T.Properties.VariableUnits, {'m', ''}) && isequal(L.q, q) && isequal(L.k, k)",
          "r = T('r2', :); r.x == 2 && T{'r1', 'x'} == 1 && isequal(size(T({'r2', 'r1'}, 1)), [2 1])",
          "N = table([1; NaN]); isequaln(N, N) && ~isequal(N, N) && isequaln(N, table([1; -(0 / 0)]))",
          "isequal(unique([\"b\" \"a\" \"b\"]), [\"a\" \"b\"])",
          "isequal(strcat([\"13\"; \"1\"], {'C'; 'H'}), [\"13C\"; \"1H\"])",
          "isequal(strrep([\"aa\" \"ba\"], 'a', 'c'), [\"cc\" \"bc\"])",
          "g = [tempname '.txt']; writelines(\"one\", g); writelines(\"two\", g, 'WriteMode', 'append'); "
          "strcmp(fileread(g), sprintf('one\\ntwo\\n'))",
          "isequal(round([1.2345 -2.675 1250], 2), [1.23 -2.68 1250]) && round(1250, -2) == 1300 && round(0.012345, 2, "
          "'significant') == 0.012",
          "d = dir(g); abs(now - d.datenum) < 1e-3",
          "h = fopen(g, 'w'); fprintf(h, '<a><b k=\"1\">x &amp; y</b></a>'); fclose(h); e = "
          "xmlread(g).getElementsByTagName('b').item(0); strcmp(char(e.getTextContent()), 'x & y')",
          "d = xmlread(g); d.getLength() == 1 && strcmp(d.item(0).getNodeName(), 'a') && e.getLength() == 1 && "
          "e.item(0).getLength() == 0 && ~hasAttributes(e.item(0)) && strcmp(toString(item(getAttributes(e), 0)), "
          "'k=\"1\"')",
          "strcmp(e.getParentNode.getNodeName, 'a') && strcmp(d.item(0).getParentNode.getNodeName, '#document') && "
          "strcmp(d.getDocumentElement.getChildNodes.item(0).getParentNode.getNodeName, 'a') && "
          "isempty(getParentNode(d))",
          "l = d.getElementsByTagName('b'); isempty(l.item(1)) && isempty(l.item(-1)) && "
          "isempty(d.getElementsByTagName('c').item(0))",
          "fclose(fopen(g, 'w')) == 0",
          "[s, t] = system('echo hi'); s == 0 && strcmp(strtrim(t), 'hi')",
          "fu(1:2) = parallel.Future; numel(fu) == 2",
      });
  EXPECT_EQ(c("T('r3', :)"), "error Eigenkleid:table:UnrecognizedRowName");
  EXPECT_EQ(c("T.Properties.RowNames = {'a', 'a'}"), "error Eigenkleid:table:DuplicateRowNames");
  EXPECT_EQ(c("strcat([\"a\" \"b\"], {'a', 'b', 'c'})"), "error Eigenkleid:strcat:InvalidInputSize");
}

// String arrays where programs expect cell arrays, as JSONLab uses them.
TEST(Interp, StringArraysAsCells) {
  Classes c;
  expectTrue(
      c,
      {
          "isobject(\"a\") && isobject([\"a\" \"b\"]) && ~isobject('a') && ~isobject({\"a\"})",
          "isequal(cellfun('isclass', [\"a\" \"b\"], 'struct'), [false false])",
          "isequal(cellfun('isclass', [\"a\"; \"b\"], 'string'), [true; true]) && ~any(cellfun('isclass', [\"a\" "
          "\"b\"], "
          "'char'))",
          "isequal(cellfun('prodofsize', [\"ab\" \"c\"]), [1 1]) && isequal(cellfun('isempty', [\"ab\" \"c\"]), [false "
          "false])",
          "m = containers.Map([\"a\" \"b\"], {1, 'x'}); m.Count == 2 && strcmp(m('b'), 'x') && isequal(keys(m), {'a', "
          "'b'})",
          "m = containers.Map([\"a\" \"b\"], [3 4]); m.Count == 2 && m(\"b\") == 4",
          "strcmp(num2str(\"ab\"), 'ab')",
          "k = categorical({'lo', 'hi'}, {'lo', 'hi'}, 'Ordinal', true); isequal(k, {'lo', 'hi'}) && isequal({'lo', "
          "'hi'}, k) && isequal(k, [\"lo\" \"hi\"]) && isequal(k(1), 'lo')",
          "~isequal(k, {'lo', 'lo'}) && ~isequal(k, {'lo'; 'hi'}) && ~isequal(k, [1 2]) && ~isequal(k, {'lo', 2})",
          "x = {'a', categorical({'u', ''})}; ~isequal(x{2}, {'u', ''}) && isequal(x, x) == isequal(x{2}, x{2})",
      });
  EXPECT_EQ(c("cellfun(@(s) s, [\"a\" \"b\"], 'UniformOutput', false)"), "error Eigenkleid:cellfun:NotACell");
}

// The keys of a dictionary keep the class that they came in.
TEST(Interp, DictionaryWithCellKeys) {
  Classes c;
  expectTrue(c, {
                    "d = dictionary({'a', 'b'}, {true, 'x'}); isequal(keys(d), {'a'; 'b'}) && types(d) == \"cell\"",
                    "d = dictionary({'a', 'b'}, [1 2]); d({'b'}) == 2 && numEntries(d) == 2",
                    "d = dictionary({1.5, 2}, [1 2]); isequal(keys(d), {1.5; 2})",
                    "d = dictionary([\"a\" \"b\"], [1 2]); isequal(keys(d), [\"a\"; \"b\"]) && types(d) == \"string\"",
                    "d = dictionary(); d({'a'}) = 1; iscell(keys(d)) && ~isequal(d, dictionary(\"a\", 1))",
                });
}

// A column of doubles and integers of one class gets that class.
TEST(Interp, CellToTableWithMixedNumbers) {
  Classes c;
  expectTrue(c, {
                    "T = cell2table({1; uint8(2)}); isa(T.Var1, 'uint8') && isequal(T.Var1, [1; 2])",
                    "T = cell2table({1i; uint8(2)}); isnumeric(T.Var1) && isequal(T.Var1, [1i; 2])",
                    "iscell(cell2table({1; true}).Var1) && iscell(cell2table({int8(1); uint8(2)}).Var1)",
                    "iscell(cell2table({1; [1 2]}).Var1) && iscell(cell2table({single(1); 2}).Var1)",
                });
}

// The examples of RFC 1321 and FIPS 180-4, and lengths around the end of a block.
TEST(Interp, MessageDigest) {
  Classes c;
  c("h = @(n, d) sprintf('%2.2x', typecast(java.security.MessageDigest.getInstance(n).digest(uint8(d)), 'uint8')')");
  expectTrue(
      c,
      {
          "strcmp(h('md5', 'abc'), '900150983cd24fb0d6963f7d28e17f72')",
          "strcmp(h('SHA-1', 'abc'), 'a9993e364706816aba3e25717850c26c9cd0d89d')",
          "strcmp(h('sha-256', 'abc'), 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad')",
          "strcmp(h('SHA-1', ''), 'da39a3ee5e6b4b0d3255bfef95601890afd80709')",
          "strcmp(h('SHA-256', repmat('ab', 1, 28)), "
          "'ee7eebb48cfd2e30381bff1c9280da8f964a48776fe5023d935c1bdf8e4d5d1f')",
          "strcmp(h('SHA-256', repmat('a', 1, 1000)), "
          "'41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3')",
          "m = java.security.MessageDigest.getInstance('SHA-256'); update(m, uint8('a')); update(m, uint8('bc')); x = "
          "digest(m); isa(x, 'int8') && isequal(size(x), [32 1]) && isequal(x, m.digest(uint8('abc')))",
      });
  EXPECT_EQ(c("java.security.MessageDigest.getInstance('SHA-512')"), "error Eigenkleid:MessageDigest:badInput");
  EXPECT_EQ(c("m.update('abc')"), "error Eigenkleid:MessageDigest:badInput");
}

// Texts from formats and from values, in the forms of the packages that use them.
TEST(Interp, TextsFromFormats) {
  Classes c;
  expectTrue(
      c,
      {
          "isequal(compose('%d', [1 2; 3 4]), {'1' '2'; '3' '4'}) && isequal(compose(\"%d\", [1 2]), [\"1\" \"2\"])",
          "isequal(compose(\"%s=%d\", [\"a\"; \"b\"], [1; 2]), [\"a=1\"; \"b=2\"])",
          "isequal(compose(\"%d,%d\", 1, [2 3]), [\"1,2\" \"1,3\"])",
          "isequal(compose([\"%d\"; \"%.1f\"], [1; 2]), [\"1\"; \"2.0\"]) && isequal(compose('%s', 'abc'), {'abc'})",
          "isequal(compose('a\\n'), {['a' newline]}) && isequal(compose(\"50% of\\t%d\"), \"50% of\" + char(9) + "
          "\"%d\")",
          "isequal(compose(\"%s\", \"a\\nb\"), string('a\\nb')) && isequal(size(compose('%d', zeros(0, 2))), [0 2])",
          "isequal(formattedDisplayText('abc'), string(['abc' newline])) && isstring(formattedDisplayText(pi))",
          "isequal(strtrim(formattedDisplayText(pi, 'NumericFormat', 'long')), \"3.141592653589793\")",
          "isequal(strtrim(formattedDisplayText(pi)), \"3.1416\")",
          "strcmp(sprintf('%s|', datetime(2024, 1, 2:3)), '02-Jan-2024|03-Jan-2024|')",
          "strcmp(sprintf('%s %d', categorical({'b'}), 4), 'b 4')",
          "isequal(string(['ab'; 'c ']), [\"ab\"; \"c \"])",
          "isequal(strsplit(\"a b\", \" \"), [\"a\" \"b\"]) && isequal(strsplit('a b', ' '), {'a', 'b'})",
          "isequal(strsplit(\"a:=b\", '(=|:)?=', 'DelimiterType', 'RegularExpression'), [\"a\" \"b\"])",
          "isequal(splitlines([\"a\"; \"b\"]), [\"a\"; \"b\"]) && isequal(toCharArray('ab'), ['a'; 'b'])",
          "isequal(sort([\"b\" \"a\" \"C\"]), [\"C\" \"a\" \"b\"])",
          "[x, i] = sort([\"b\"; \"a\"; \"b\"], 'descend'); isequal(x, [\"b\"; \"b\"; \"a\"]) && isequal(i, [1; 3; 2])",
          "isequal(unique([\"b\" \"a\"; \"b\" \"a\"; \"a\" \"z\"], 'rows'), [\"a\" \"z\"; \"b\" \"a\"])",
          "isequal(sortrows([\"b\" \"a\"; \"a\" \"c\"]), [\"a\" \"c\"; \"b\" \"a\"])",
      });
  EXPECT_EQ(c("compose('%d-%d', 1)"), "error Eigenkleid:compose:badInput");
  EXPECT_EQ(c("compose('%d', {1})"), "error Eigenkleid:compose:badInput");
  EXPECT_EQ(c("compose(\"%d %d\", [1 2], [1 2 3])"), "error Eigenkleid:compose:badInput");
  EXPECT_EQ(c("formattedDisplayText(1, 'x', 2)"), "error Eigenkleid:formattedDisplayText:badOption");
  EXPECT_EQ(c("func2str('abc')"), "error Eigenkleid:UndefinedFunction");
}

// Arrays without elements in assignments, joins, sets and containers.
TEST(Interp, EmptyArraysInForms) {
  Classes c;
  expectTrue(c, {
                    "a = []; a(:, 1:2) = [1 2]; isequal(a, [1 2])",
                    "a = []; a(1:2, :) = [1; 2]; isequal(a, [1; 2])",
                    "a = []; a(:, 1) = [1 2 3]; isequal(a, [1; 2; 3])",
                    "a = []; a(:, :, 1:2) = ones(1, 3, 2); isequal(size(a), [1 3 2])",
                    "a = sparse([]); a(:, 1:2) = [1 2]; isequal(full(a), [1 2])",
                    "a = []; a(:, 1:0) = zeros(1, 0); a(:, 1:2) = [1 2]; isequal(a, [1 2])",
                    "isequal([[]; {}], cell(0, 0)) && isequal([[]; {'a'}], {'a'})",
                    "isequal(size(unique([], 'stable')), [0 1]) && isequal(size(unique([])), [0 0])",
                    "isequal(blkdiag(), []) && rank([2 0 4; 6 0 0; 4 0 8], 0) == 2 && rank(zeros(2), 0) == 0",
                    "m = containers.Map('a', {1 2}); isequal(m('a'), {1 2}) && m.Count == 1",
                    "T = table([1; 2], {'a'; 'b'}); isequal(T.Properties.VariableTypes, [\"double\" \"cell\"])",
                    "T.Properties.VariableNames = {'p', 'q'}; isequal(T.p, [1; 2])",
                });
  EXPECT_EQ(c("T.Properties.VariableTypes = [\"single\" \"cell\"]"), "error Eigenkleid:table:VariableTypes");
  EXPECT_EQ(c("a = zeros(2, 0); a(:, 1:2) = [1 2]"), "error Eigenkleid:subsassigndimmismatch");
  EXPECT_EQ(c("a = []; a.b"), "error Eigenkleid:structRefFromNonStruct");
}

// repmat of an object with its own subsref and size, the constructor as a method, and the text of an object.
TEST(Interp, ObjectsWithOwnIndexing) {
  const std::filesystem::path dir = freshPath("el_ownindex");
  std::filesystem::create_directories(dir);
  std::ofstream(dir / "OwnPair.m")
      << "classdef OwnPair\n  properties\n    v\n  end\n  methods\n    function p = OwnPair(v), p.v = v; end\n"
         "    function r = subsref(p, s), if strcmp(s(1).type, '()'), r = OwnPair(builtin('subsref', p.v, s(1))); "
         "else, r = builtin('subsref', p, s); end, end\n"
         "    function varargout = size(p, varargin), [varargout{1:max(nargout, 1)}] = size(p.v, varargin{:}); end\n"
         "    function disp(p), fprintf('pair %d\\n', p.v(1)); end\n  end\nend\n";
  Classes c;
  c.q.in.addPath(dir.string());
  expectTrue(c, {
                    "p = OwnPair([1; 2]); r = repmat(p, 2, 3); isequal(r.v, repmat([1; 2], 2, 3))",
                    "r = repmat(p, [1 2]); isequal(r.v, [1 1; 2 2]) && isequal(repmat(p, 2).v, repmat([1; 2], 2))",
                    "ismethod(p, 'OwnPair') && ismethod(p, 'subsref') && ~ismethod(p, 'other') && ~ismethod(1, 'x')",
                    "isequal(formattedDisplayText(p), \"pair 1\")",
                    "~isgpuarray(1)",
                });
  std::filesystem::remove_all(dir);
}

// A handle with deal gives only all of its outputs together.
TEST(Interp, MinimizersCallDeal) {
  Classes c;
  expectTrue(
      c,
      {"o = optimoptions('fmincon', 'Display', 'off', 'SpecifyObjectiveGradient', true, "
       "'SpecifyConstraintGradient', true); x = fmincon(@(x) deal(sum((x - 2).^2), 2 * (x - 2)), [0; 0], [], [], [], "
       "[], [], [], @(x) deal(sum(x.^2) - 1, [], 2 * x, []), o); norm(x - sqrt(0.5)) < 1e-4",
       "o = optimoptions('linprog', 'Display', 'off'); strcmp(o.Algorithm, 'dual-simplex')",
       // The gradient falls from 1e6 to 0.1 long before the minimum 0 of the objective, as in the fits of CORA.
       "w = 94 - 1e-4 * (0:40); d = 8e-8 * (-0.7 - 7 * w); r = @(p) p(1) * (-0.7 - p(2) * w) - d; g = @(p) 2 * [r(p) * "
       "(-0.7 - p(2) * w)'; -p(1) * (r(p) * w')]; x = fmincon(@(p) deal(sum(r(p).^2), g(p)), [1; 1], [], [], [], [], "
       "[], "
       "[], [], optimoptions('fmincon', 'Display', 'off', 'SpecifyObjectiveGradient', true)); norm(r(x)) < 1e-6"});
  EXPECT_EQ(c("fmincon(@(x) error('a:b', 'c'), 1, 1, 1)"), "error a:b");
}

// The smallest configuration: only real double and logical values.
TEST(Interp, FilesOnTheSearchPath) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_files_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir / "sub");
  const std::string d = fs::canonical(dir).string();
  std::ofstream(dir / "el_data.txt") << "one\ntwo\n";
  std::ofstream(dir / "sub" / "el_x.txt") << "x";
  std::ofstream(dir / "el_case.m") << "function r = el_case, r = 7; end\n";
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  in.eval("x = 5; save('" + d + "/el_vals.mat', 'x'); clear x");
  EXPECT_TRUE(isTrue("exist('el_data.txt', 'file') == 0 && fopen('el_data.txt') == -1"));
  in.addPath(d);
  EXPECT_TRUE(
      isTrue("isequal([exist('el_data.txt', 'file'), exist('el_data.txt'), exist('el_case.m', 'file'), "
             "exist('el_case', 'file'), exist('el_vals.mat', 'file'), exist('sub/el_x.txt', 'file')], "
             "[2 2 2 2 2 2])"));
  EXPECT_TRUE(
      isTrue("isequal([exist('el_vals', 'file'), exist('sub', 'dir'), exist('sub', 'file'), "
             "exist('./el_data.txt', 'file'), exist('el_data.txt', 'var')], [0 0 0 0 0])"));
  EXPECT_TRUE(isTrue("s = load('el_vals.mat'); t = load('el_vals'); s.x == 5 && t.x == 5"));
  EXPECT_TRUE(isTrue("strcmp(fileread('el_data.txt'), sprintf('one\\ntwo\\n'))"));
  EXPECT_TRUE(
      isTrue("f = fopen('el_data.txt'); n = fopen(f); l = fgetl(f); fclose(f); strcmp(l, 'one') && strcmp(n, '" + d +
             "/el_data.txt')"));
  EXPECT_TRUE(isTrue("fopen('el_data.txt', 'r+') == -1"));
  EXPECT_TRUE(isTrue("strcmp(which('el_data.txt'), '" + d + "/el_data.txt') && isempty(which('el_none.txt'))"));
  EXPECT_THROW(in.eval("load('el_none')"), Eigenkleid::Error);
  // Text files with rows of numbers.
  std::ofstream(dir / "el_num.txt") << "% head\n# x\n1, 2,3 % tail\n\n4\t-2.5E-1 Inf\r\n";
  std::ofstream(dir / "3-x.y.txt") << "  7\n";
  std::ofstream(dir / "el_ragged.txt") << "1 2\n3\n";
  EXPECT_TRUE(isTrue("isequal(load('el_num.txt'), [1 2 3; 4 -0.25 Inf])"));
  EXPECT_TRUE(isTrue("isequal(load('-ascii', 'el_num.txt'), load('el_num.txt', '-ASCII'))"));
  EXPECT_TRUE(isTrue("load el_num.txt; load('3-x.y.txt'); isequal(size(el_num), [2 3]) && X3_x_y == 7"));
  for (const char* bad : {"load('el_ragged.txt')", "load('el_data.txt')", "load('-ascii', 'el_vals.mat')"})
    EXPECT_THROW(in.eval(bad), Eigenkleid::Error) << bad;
  EXPECT_THROW(in.eval("fileread('el_none.txt')"), Eigenkleid::Error);
  fs::remove_all(dir);
}

// Results that Octave does not have: more forms of dates, string arrays, prefixes of numbers and encodings.
TEST(Interp, DatesAndTexts) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  for (const char* code : {
           "isequal(datevec('2013-08-15T09:00:35.25Z'), [2013 8 15 9 0 35.25])",
           "isequal(datevec('08/15/2013 3:04 PM'), [2013 8 15 15 4 0]) && isequal(datevec('20130815'), [2013 8 15 0 0 "
           "0])",
           "isequal(datevec('Aug2013'), [2013 8 1 0 0 0])",
           "isequal(datenum('01/05/40', 'mm/dd/yy', 1900), datenum(1940, 1, 5))",
           "isequal(datenum('01/05/40', [], 2000), datenum(2040, 1, 5)) && isempty(datenum([]))",
           "isequal(datenum([\"2001-05-19\"; \"1944-06-06\"]), [730990; 710189])",
           "c = calendar(); isequal(size(c), [6 7]) && any(c(:) == 28)",
           "[t, r] = strtok([\"a b\" \"c\"]); isequal(t, [\"a\" \"c\"]) && isequal(r, [\" b\" \"\"])",
           "isequal(erase([\"abc\"; \"b\"], 'b'), [\"ac\"; \"\"]) && isequal(strjoin([\"a\" \"b\"], '-'), \"a-b\")",
           "isequal(strcat(\"a \", 'b '), \"a b\") && isequal(strcat(\"\", ' '), \"\") && isequal(strtrim([\" a \" "
           "\"b\"]), [\"a\" \"b\"])",
           "hex2dec('0xFF') == 255 && bin2dec('0b11') == 3 && strcmp(dec2base(2^60, 10), '1152921504606846976')",
           "strcmp(dec2bin('a'), '1100001') && isempty(dec2bin([]))",
           "isequal(double(native2unicode(164:166, 'ISO-8859-5')), 1028:1030)",
           "isequal(unicode2native(char(1028:1030), 'ISO-8859-5'), uint8(164:166))",
           "isequal(unicode2native(char(8364), 'windows-1252'), uint8(128)) && "
           "isequal(unicode2native(char(1028), 'windows-1252'), uint8(63))",
           "isequal(unicode2native(char(8364)), uint8([226 130 172])) && "
           "isequal(double(native2unicode(uint8([226 130 172]))), 8364)",
           "s = char([55357 56832 97]); isequal(native2unicode(unicode2native(s, 'utf-32le'), 'utf-32le'), s)",
           "isequal(double(lower(char([196 1040 913]))), [228 1072 945])",
           "strcmp(mat2str(['ab'; 'cd']), '[''ab'';''cd'']') && strcmp(rat(5), '5') && strcmp(rats(pi), '      "
           "355/113')",
           "isequal(sscanf('2 x', '%d%*s'), 2) && isempty(sscanf('x', '%d'))",
       })
    EXPECT_TRUE(isTrue(code)) << code;
  for (const char* code : {"datevec('2013-08-15 09:00:35/abc')", "datevec('13/45/2001')", "datevec('')",
                           "datenum(int32(2000), 1, 1)", "datenum(2000, 1)", "datevec({'1/2/2003', 4})",
                           "weekday(1, 'foo')", "sscanf('1', '%q')", "native2unicode(97, 'foo')", "strsplit('a', {})"})
    EXPECT_THROW(in.eval(code), Eigenkleid::Error) << code;
}

TEST(Interp, ClockShellAndCorrelation) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  EXPECT_TRUE(isTrue("[c, dst] = clock(); isequal(size(c), [1 6]) && islogical(dst) && all(c(1:5) == fix(c(1:5)))"));
  EXPECT_TRUE(isTrue("c = clock(); s = etime(clock(), c); s >= 0 && s < 60"));
  EXPECT_TRUE(isTrue("abs(now() - 719529 - etime(clock(), [1970 1 1 0 0 0]) / 86400) < 1e-3"));
  EXPECT_THROW(in.eval("etime([2020 1 1], [2020 1 1])"), Eigenkleid::Error);
  EXPECT_TRUE(
      isTrue("d = datestr(clock()); strcmp(d(1:11), datestr(now(), 1)) || strcmp(d(1:11), datestr(now() - 1, 1))"));
  EXPECT_TRUE(isTrue(
      "strcmp(datestr('03/04/70', 29, 1950), '1970-03-04') && strcmp(datestr('03/04/70', 29, 2000), '2070-03-04')"));
  EXPECT_TRUE(isTrue("strcmp(datestr('20200304T050607', 31), '2020-03-04 05:06:07')"));
  EXPECT_TRUE(isTrue("abs(corr([1 5 2 2]', [3 1 4 4]', 'type', 'Spearman') + 1 / 3) < 1e-14"));
  EXPECT_TRUE(isTrue("isequal(corr([1 2; 3 5; 4 1], 'type', 'Pearson'), corr([1 2; 3 5; 4 1]))"));
  EXPECT_TRUE(isTrue("abs(corr(logical([1; 0; 1]), [1; 3; 2]) + sqrt(3) / 2) < 1e-14"));
  EXPECT_THROW(in.eval("corr([1; 2], [1; 2], 'type', 'Kendall')"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("corr([1; 2], [1; 2], 'rows', 'complete')"), Eigenkleid::Error);
#ifndef _WIN32
  EXPECT_TRUE(isTrue("s = unix('exit 3'); s == 3"));
  EXPECT_THROW(in.eval("unix()"), Eigenkleid::Error);
#endif
}

// The expected values come from GNU Octave.
TEST(Interp, BinaryFiles) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  const std::filesystem::path file = freshPath("el_binary", ".bin");
  in.setVar("name", Array::chars(file.string()));
  in.eval(
      "f = fopen(name, 'w'); fwrite(f, [1 2 3 4 253 254 255 0 128 63 0 0 0 65 66]); fclose(f); "
      "f = fopen(name);");
  const auto reads = [&](const std::string& args, const std::string& want, int position) {
    return isTrue("frewind(f); v = fread(f" + args + "); w = " + want +
                  "; isequal(v, w) && isequal(size(v), size(w)) && strcmp(class(v), class(w)) && ftell(f) == " +
                  std::to_string(position));
  };
  EXPECT_TRUE(reads(", 3", "[1; 2; 3]", 3));
  EXPECT_TRUE(reads(", [2 3]", "[1 3 253; 2 4 254]", 6));
  EXPECT_TRUE(reads(", [2 Inf]", "[1 3 253 255 128 0 0 66; 2 4 254 0 63 0 65 0]", 15));
  EXPECT_TRUE(reads(", [2 9]", "[1 3 253 255 128 0 0 66; 2 4 254 0 63 0 65 0]", 15));
  EXPECT_TRUE(reads(", [4 5], 'int32'", "[67305985; 16776957; 16256]", 15));
  EXPECT_TRUE(reads(", Inf, 'int16'", "[513; 1027; -259; 255; 16256; 0; 16640]", 15));
  EXPECT_TRUE(reads(", 'int16'", "[513; 1027; -259; 255; 16256; 0; 16640]", 15));
  EXPECT_TRUE(reads(", 2, '*int16'", "int16([513; 1027])", 4));
  EXPECT_TRUE(reads(", 2, 'int16 => int32'", "int32([513; 1027])", 4));
  EXPECT_TRUE(reads(", 1, 'long'", "67305985", 4));
  EXPECT_TRUE(reads(", 1, 'uint64=>uint64'", "uint64(72056481708704257)", 8));
  EXPECT_TRUE(reads(", 3, 'uchar=>uchar'", "uint8([1; 2; 3])", 3));
  EXPECT_TRUE(reads(", 3, 'uint8=>char'", "char([1; 2; 3])", 3));
  EXPECT_TRUE(reads(", 3, 'char'", "[1; 2; 3]", 3));
  EXPECT_TRUE(reads(", Inf, 'uint8', 1", "[1; 3; 253; 255; 128; 0; 0; 66]", 15));
  EXPECT_TRUE(reads(", Inf, '2*uint8', 3", "[1; 2; 254; 255; 0; 0]", 15));
  EXPECT_TRUE(reads(", 4, '3*uint8=>uint8', 2", "uint8([1; 2; 3; 254])", 6));
  EXPECT_TRUE(reads(", 2, 'int16', 2", "[513; -259]", 8));
  EXPECT_TRUE(reads(", 2, 'int16', 0, 'ieee-be'", "[258; 772]", 4));
  EXPECT_TRUE(reads(", 2, 'int16', 'b'", "[258; 772]", 4));
  EXPECT_TRUE(reads(", [2 0]", "zeros(0, 0)", 0));
  EXPECT_TRUE(isTrue("frewind(f); [v, n] = fread(f, [2 4], 'int16'); n == 7 && v(2, 4) == 0"));
  for (const char* bad : {"-1", "[Inf 2]", "1, 'foo'", "1, 'bit4'", "1, 'int16=>foo'", "1, 'int16', 0, 'foo'"})
    EXPECT_THROW(in.eval("fread(f, " + std::string(bad) + ")"), Eigenkleid::Error) << bad;
  in.eval("fclose(f); f = fopen(name, 'r', 'ieee-be'); [~, ~, order] = fopen(f);");
  EXPECT_TRUE(reads(", 2, 'int16'", "[258; 772]", 4));
  EXPECT_TRUE(isTrue("fclose(f); strcmp(order, 'ieee-be')"));

  const auto writes = [&](const std::string& args, const std::string& want) {
    return isTrue("f = fopen(name, 'w'); n = fwrite(f, " + args +
                  "); fclose(f); f = fopen(name); v = fread(f)'; "
                  "fclose(f); isequal([n v], " +
                  want + ")");
  };
  EXPECT_TRUE(writes("[300 -5 2.5 NaN]", "[4 255 0 3 0]"));
  EXPECT_TRUE(writes("[1 -2 70000], 'int16'", "[3 1 0 254 255 255 127]"));
  EXPECT_TRUE(writes("1.5, 'double'", "[1 0 0 0 0 0 0 248 63]"));
  EXPECT_TRUE(writes("'ab', 'uint16'", "[2 97 0 98 0]"));
  EXPECT_TRUE(writes("[1 2], 'int16', 0, 'ieee-be'", "[2 0 1 0 2]"));
  EXPECT_TRUE(writes("[1 2 3], '2*uint8', 1", "[3 0 1 2 0 3]"));
  std::filesystem::remove(file);
}

// Names of files, functions and scripts, as test frameworks use them.
TEST(Interp, ScriptsAndHandlesOfFiles) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_names_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir / "@double");
  const auto write = [&](const char* name, const char* text) { std::ofstream(dir / name) << text; };
  write("el_outer.m",
        "function [r, s] = el_outer()\n  s = localfunctions();\n  el_script;\n  r = {@() mfilename(), t, k, here};\n"
        "function b2()\nfunction a1()\n");
  write("el_script.m", "[t, k] = dbstack('-completenames');\nhere = mfilename();\n");
  write("el_fail.m", "x = 1;\nerror('el:fail', 'stop');\n");
  write("el_calls.m", "function el_calls()\n\n  el_fail\n");
  write("@double/el_kind.m", "function r = el_kind(varargin), r = 'double';\n");
  write("el_kind.m", "function r = el_kind(varargin), r = 'other';\n");
  const std::string path = dir.string();
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  q.in.eval("d = '" + path + "'; addpath(d); [r, s] = el_outer();");
  yes("strcmp(r{1}(), 'el_outer') && strcmp(r{4}, 'el_script')");
  yes("isequal(cellfun(@func2str, s, 'UniformOutput', false), {'b2'; 'a1'})");
  yes("isequal({r{2}.name}, {'el_script', 'el_outer'}) && isequal([r{2}.line], [1 3]) && r{3} == 1");
  yes("isequal({r{2}.file}, {fullfile(d, 'el_script.m'), fullfile(d, 'el_outer.m')})");
  yes("try, el_calls, catch e, end, isequal({e.stack.name}, {'el_fail', 'el_calls'}) && isequal([e.stack.line], [2 "
      "3])");
  yes("isempty(dbstack())");
  // Of a number and a text the first one selects a method.
  yes("strcmp(el_kind(1, 'a'), 'double') && strcmp(el_kind('a', 1), 'other')");
  // A handle keeps its function when the folder leaves the search path.
  yes("h = @el_kind; rmpath(d); strcmp(h('a'), 'other')");
  // whos and importdata of a MAT file.
  yes("f = fullfile(d, 'v.mat'); b = {1}; a = single([1 2 3]); save(f, 'b', 'a'); w = whos('-file', f); "
      "isequal({w.name}, {'a', 'b'}) && isequal(w(1).size, [1 3]) && strcmp(w(1).class, 'single')");
  yes("isequal(importdata(f), struct('a', a, 'b', {b})) && numel(whos('-file', f, 'b')) == 1");
  yes("save(f, 'a'); isequal(importdata(f), a)");
  // The present folder can be removed; cd still leaves it.
  q.in.eval("p = pwd; mkdir(d, 'sub'); cd(fullfile(d, 'sub')); rmdir(fullfile(d, 'sub'));");
#ifdef __linux__
  EXPECT_THROW(q.in.eval("pwd"), Eigenkleid::Error);
#endif
  yes("cd(p); strcmp(pwd, p) && ischar(userpath())");
  fs::remove_all(dir);
}

// Which class folder of a builtin type a call uses. The table of the function el_kind is that of GNU Octave 11.3;
// Octave does not use such folders for the operators, but Spinach needs 2 + {1} to call @cell/plus.m.
TEST(Interp, ClassFoldersOfBuiltinTypes) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_folders_" + std::to_string(std::random_device{}()));
  const auto write = [&](const std::string& name, const std::string& text) {
    fs::create_directories((dir / name).parent_path());
    std::ofstream(dir / name) << text;
  };
  const std::vector<std::string> classes = {"double", "single", "char", "logical", "int8", "cell", "struct"};
  const std::vector<std::string> values = {"1", "single(1)", "'a'", "true", "int8(1)", "{1}", "struct('q', 1)"};
  for (const std::string& c : classes)
    write("all/@" + c + "/el_kind.m", "function r = el_kind(varargin), r = '" + c + "'; end\n");
  write("all/@function_handle/el_kind.m", "function r = el_kind(varargin), r = 'function_handle'; end\n");
  write("all/el_kind.m", "function r = el_kind(varargin), r = 'none'; end\n");
  write("all/@ElOld/ElOld.m", "function o = ElOld(), o = class(struct('a', 1), 'ElOld'); end\n");
  write("one/@double/el_only.m", "function r = el_only(varargin), r = 'double'; end\n");
  write("one/@cell/plus.m", "function r = plus(a, b), r = {'plus', class(a), class(b)}; end\n");
  write("one/@cell/times.m", "function r = times(a, b), r = {'times', class(a), class(b)}; end\n");
  write("one/el_only.m", "function r = el_only(varargin), r = 'other'; end\n");
  Quiet q;
  q.in.addPath((dir / "all").string());
  q.in.addPath((dir / "one").string());
  const auto text = [&](const std::string& code) { return q.in.eval(code).text(); };
  // The row is the first argument, the column the second one.
  const char* expected[7][7] = {{"double", "single", "double", "double", "int8", "cell", "struct"},
                                {"single", "single", "single", "single", "int8", "cell", "struct"},
                                {"char", "single", "char", "char", "int8", "cell", "struct"},
                                {"double", "single", "char", "logical", "int8", "cell", "struct"},
                                {"int8", "int8", "int8", "int8", "int8", "cell", "struct"},
                                {"cell", "cell", "cell", "cell", "cell", "cell", "cell"},
                                {"struct", "struct", "struct", "struct", "struct", "struct", "struct"}};
  for (size_t j = 0; j < 7; ++j)
    for (size_t k = 0; k < 7; ++k)
      EXPECT_EQ(text("el_kind(" + values[j] + ", " + values[k] + ")"), expected[j][k]) << values[j] << ' ' << values[k];
  EXPECT_EQ(text("el_kind({1}, @sin)"), "function_handle");
  EXPECT_EQ(text("el_kind(1, 2, {})"), "cell");
  EXPECT_EQ(text("el_kind()"), "none");
  // The folder of a weaker class does not count, and none counts beside an object.
  EXPECT_EQ(text("el_only(1, 'a')"), "double");
  EXPECT_EQ(text("el_only('a', 1)"), "other");
  EXPECT_EQ(text("el_only(1, {})"), "other");
  EXPECT_EQ(text("el_kind(ElOld(), 1)"), "none");
  EXPECT_EQ(text("el_kind({}, ElOld())"), "none");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("isequal({1} + 2, {'plus', 'cell', 'double'}) && isequal(2 + {1}, {'plus', 'double', 'cell'})");
  yes("isequal(plus({1}, 2), {'plus', 'cell', 'double'}) && isequal(plus(2, {1}), {'plus', 'double', 'cell'})");
  yes("isequal({1} .* 0.5, {'times', 'cell', 'double'}) && isequal(0.5 .* {1}, {'times', 'double', 'cell'})");
  yes("isequal(times(0.5, {1}), {'times', 'double', 'cell'}) && 2 + 3 == 5");
  fs::remove_all(dir);
}

// The names of the library functions that are read from the source without parsing are complete.
TEST(Interp, NamesOfScriptFunctions) {
  Interp in;
  const auto names = in.scriptFunctionNames(), parsed = in.parsedScriptFunctions();
  EXPECT_GT(parsed.size(), 500u);
  for (const std::string& n : parsed) EXPECT_TRUE(names.count(n)) << n;
  for (const std::string& n : names) EXPECT_TRUE(parsed.count(n)) << n;
}

// A library source is parsed when one of its names is used. The last source that defines a name counts, in whatever
// order they are parsed, and a source can come later.
TEST(Interp, LibrarySourcesInAnyOrder) {
  Interp in;
  const auto value = [&](const std::string& code) { return in.eval(code).scalarDouble(); };
  in.addScriptFunctions("function r = el_one()\n  r = 1;\nend\nfunction r = el_both()\n  r = 1;\nend\n");
  in.addScriptFunctions(
      "function r = el_both()\n  r = 2 + el_helper();\nend\nfunction r = el_helper()\n  r = 0;\nend\n");
  EXPECT_EQ(value("el_both()"), 2);
  EXPECT_EQ(value("el_one()"), 1);
  EXPECT_EQ(value("el_both()"), 2);
  EXPECT_EQ(in.repeatedScriptFunctions(), std::vector<std::string>{"el_both"});
  in.addScriptFunctions("function r = el_one()\n  r = 3;\nend\n");
  EXPECT_EQ(value("el_one()"), 3);
  in.addScriptFunctions("classdef (Sealed) el_class < handle\n  properties\n    x = 5;\n  end\nend\n", "el.pack.");
  EXPECT_EQ(value("c = el.pack.el_class(); c.x"), 5);
  EXPECT_TRUE(in.isLibrary("el.pack.el_class"));
  // A source with an error does not disturb the other functions.
  in.addScriptFunctions("function r = el_bad()\n  r = (;\nend\n");
  EXPECT_EQ(value("quantile(1:3, 0.5)"), 2);
  EXPECT_THROW(value("el_bad()"), Eigenkleid::Error);
  EXPECT_THROW(value("el_bad()"), Eigenkleid::Error);
}

// Files on the search path and in the current folder come before the functions of the library. The order is that of GNU
// Octave 11.3, except that there a file also changes the functions of the library that call the same name.
TEST(Interp, FilesBeforeBuiltinFunctions) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_hidden_" + std::to_string(std::random_device{}()));
  const auto write = [&](const std::string& name, const std::string& text) {
    fs::create_directories((dir / name).parent_path());
    std::ofstream(dir / name) << text;
  };
  const auto own = [&](const std::string& folder, const std::string& name) {
    write(folder + "/" + name + ".m", "function r = " + name + "(varargin), r = '" + folder + ":" + name + "'; end\n");
  };
  for (const char* name : {"cosh", "numel", "size", "strtrim", "fliplr", "ismember", "plus", "isempty"}) own("a", name);
  own("b", "cosh");
  own("now", "cosh");
  write("c/@double/cosh.m", "function r = cosh(x), r = 'class'; end\n");
  write("p/private/cosh.m", "function r = cosh(x), r = 'private'; end\n");
  write("p/el_private.m", "function r = el_private(), r = cosh(1); end\n");
  write("p/el_local.m", "function r = el_local(), r = cosh(1); end\nfunction r = cosh(x), r = 'local'; end\n");
  write("s/sinh.m", "el_ran = 1;\n");
  Quiet q;
  q.in.eval("d = '" + dir.string() + "'; old = pwd;");
  const auto text = [&](const std::string& code) { return q.in.eval(code).text(); };
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("h0 = @cosh; g = @(x) cosh(x); cosh(0) == 1 && exist('cosh') == 5");

  // One warning for each file, which can be switched off.
  q.in.eval("addpath([d '/a']);");
  EXPECT_NE(q.err.find("cosh.m hides the library function of the same name"), std::string::npos) << q.err;
  yes("[~, id] = lastwarn(); strcmp(id, 'Eigenkleid:hiddenFunction')");
  q.err.clear();
  q.in.eval(
      "rmpath([d '/a']); addpath([d '/a']); warning('off', 'Eigenkleid:hiddenFunction'); addpath([d '/b'], '-end');");
  EXPECT_EQ(q.err, "");

  // Calls, names in text and handles; a handle to the builtin function also finds the file.
  for (const char* call :
       {"cosh(0)", "feval('cosh', 0)", "feval(@cosh, 0)", "h0(0)", "g(0)", "builtin('feval', @cosh, 0)"})
    EXPECT_EQ(text(call), "a:cosh") << call;
  yes("isequal(cellfun(@cosh, {0}, 'UniformOutput', false), {'a:cosh'})");
  yes("isequal(arrayfun('cosh', 0, 'UniformOutput', false), {'a:cosh'})");
  yes("isequal(exist('cosh'), 2) && strcmp(which('cosh'), [d '/a/cosh.m'])");
  EXPECT_EQ(text("fliplr([1 2])"), "a:fliplr");  // written in the language
  yes("isequal(builtin('cosh', 0), 1) && isequal(builtin('fliplr', [1 2]), [2 1])");
  // Operators do not change.
  yes("1 + 2 == 3");
  EXPECT_EQ(text("plus(1, 2)"), "a:plus");

  // The library uses its own functions, but calls the functions that a program gives to it.
  yes("strcmp(validatestring('app', {'apple'}), 'apple') && isequal(rot90([1 2; 3 4], 2), [4 3; 2 1])");
  yes("isequal(flip([1 2 3]), [3 2 1]) && isequal(circshift(1:3, 1), [3 1 2]) && isequal(num2str([1 2]), '1  2')");
  yes("isequal(setdiff([1 2 3], 2), [1 3]) && isequal(polyfit([1 2 3], [2 4 6], 1) > 1, [true false])");
  yes("isequal(accumarray([1; 1; 2], [1; 2; 3], [], @(x) {strtrim(x)}), {'a:strtrim'; 'a:strtrim'})");

  // The first folder wins; the current folder comes before the path.
  EXPECT_EQ(text("addpath([d '/b'], '-begin'); cosh(0)"), "b:cosh");
  EXPECT_EQ(text("rmpath([d '/b']); cosh(0)"), "a:cosh");
  EXPECT_EQ(text("cd([d '/now']); cosh(0)"), "now:cosh");
  EXPECT_EQ(text("cd(old); cosh(0)"), "a:cosh");

  // Local and private functions and methods come before the files.
  q.in.eval("addpath([d '/p'], [d '/s']);");
  EXPECT_EQ(text("el_private()"), "private");
  EXPECT_EQ(text("el_local()"), "local");
  EXPECT_EQ(text("addpath([d '/c']); cosh(0)"), "class");
  EXPECT_EQ(text("cosh('x')"), "a:cosh");
  yes("rmpath([d '/c']); sinh; el_ran == 1");

  // Without the folder the builtin function is back; a handle made before keeps its file.
  EXPECT_EQ(text("h = @cosh; rmpath([d '/a']); h(0)"), "a:cosh");
  yes("cosh(0) == 1 && h0(0) == 1 && g(0) == 1 && exist('cosh') == 5");
  yes("clear cosh; cosh(0) == 1 && numel([1 2 3]) == 3");
  // The case of a replaced ginput: add, use, clear and remove.
  write("ui/ginput.m", "function [x, y, k] = ginput(n), x = 1; y = 2; k = n; end\n");
  yes("addpath([d '/ui'], '-begin'); [x, y, k] = ginput(3); isequal([x y k], [1 2 3])");
  yes("clear ginput; rmpath([d '/ui']); exist('ginput') ~= 2");
  fs::remove_all(dir);
}

// o.f(...) in the code of a class calls a function in the private folder of the class, as the code generator of the
// Robotics Toolbox does it. GNU Octave 11.3 has no such call. Code outside of the class cannot do it.
TEST(InterpFile, PrivateFunctionsByDot) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("el_private_" + std::to_string(std::random_device()()));
  const auto write = [&](const std::string& name, const std::string& text) {
    fs::create_directories((dir / name).parent_path());
    std::ofstream(dir / name) << text;
  };
  write("@el_Pv/el_Pv.m",
        "classdef el_Pv < handle\n  properties, a = 1; n = 0; end\n  methods\n    function r = first(o), r = "
        "o.hidden(3); "
        "end\n    function r = second(o), r = o.hidden; end\n    function set.a(o, v), o.a = v; o.note; end\n    "
        "function r "
        "= third(o), r = o.shown(); end\n    function r = shown(o), r = 7; end\n  end\nend\n");
  write("@el_Pv/outside.m", "function r = outside(o), r = o.hidden(2); end\n");
  write("@el_Pv/private/hidden.m", "function r = hidden(o, k)\nif nargin < 2, k = 0; end\nr = o.a + k;\nend\n");
  write("@el_Pv/private/note.m", "function note(o), o.n = o.n + 1; end\n");
  write("@el_Pv/private/shown.m", "function r = shown(o), r = 8; end\n");
  Quiet q;
  q.in.eval("addpath('" + dir.string() + "'); p = el_Pv; p.a = 5;");
  EXPECT_EQ(interp::repr(q.in.eval("[p.first(), p.second(), p.third(), p.outside(), p.n]")), "double 1x5 8 5 7 7 1");
  EXPECT_EQ(interp::repr(q.in.eval("try, p.hidden(1); id = ''; catch e, id = e.identifier; end, strcmp(id, "
                                   "'Eigenkleid:noSuchMethodOrField')")),
            "logical 1x1 1");
  q.in.eval("rmpath('" + dir.string() + "');");
  fs::remove_all(dir);
}

// The order of GNU Octave 11.3: a local function of the file that calls, the function of the class of an argument, and
// then a file on the search path, such as YALMIP's hessian.m.
TEST(InterpFile, ClassFunctionsComeBeforeFiles) {
  Quiet q;
  q.in.eval(R"(
d = tempname; mkdir(d); 
f = fopen(fullfile(d, 'hessian.m'), 'w'); fprintf(f, 'function r = hessian(varargin), r = ''file''; end\n'); fclose(f);
f = fopen(fullfile(d, 'el_call.m'), 'w');
fprintf(f, 'function r = el_call(e, v), r = hessian(e, v); end\nfunction r = hessian(varargin), r = ''local''; end\n');
fclose(f);
warning('off', 'all'); addpath(d); syms x y;
h = hessian(x*y, [x y]); k = hessian(1); l = el_call(x*y, [x y]); m = hessian(1, x); n = feval('hessian', x, x);
rmpath(d); rmdir(d, 's');)");
  EXPECT_EQ(interp::repr(q.in.eval("isequal(h, sym([0 1; 1 0])) && strcmp(k, 'file') && strcmp(l, 'local') && "
                                   "isequal(m, sym(0)) && isequal(n, sym(0))")),
            "logical 1x1 1");
}

// ${...} in the replacement is an expression, which GNU Octave does not have.
TEST(Interp, RegexprepExpressions) {
  EXPECT_EQ(run("strcmp(regexprep('ab cd', '(\\w)(\\w)', '${upper($1)}$2'), 'Ab Cd')"), "logical 1x1 1");
  EXPECT_EQ(run("strcmp(regexprep('a b', '\\w', '<${upper($0)}>'), '<A> <B>')"), "logical 1x1 1");
  EXPECT_EQ(run("k = 5; strcmp(regexprep('a1', '\\d', '${num2str(str2double($0) + k)}'), 'a6')"), "logical 1x1 1");
  EXPECT_EQ(run("strcmp(regexprep('a b', ' ', '_${sprintf(''%X}'', double($0))}_'), 'a_20}_b')"), "logical 1x1 1");
  EXPECT_EQ(run("strcmp(regexprep(['a''' char(10)], '(.*)', '${[$1 ''$1'']}', 'once'), ['a''' char(10) '$1'])"),
            "logical 1x1 1");
  EXPECT_EQ(run("strcmp(regexprep('ab', 'b', '${x'), 'a${x')"), "logical 1x1 1");
  EXPECT_EQ(run("try, regexprep('ab', 'b', '${7}'); r = ''; catch e, r = e.identifier; end; "
                "strcmp(r, 'Eigenkleid:regexprep:badExpression')"),
            "logical 1x1 1");
}

// Texts in pieces, where GNU Octave has no such function.
TEST(Interp, SplitAndExtract) {
  for (const char* code : {
           "isequal(split('simplex int', ' '), {'simplex'; 'int'}) && isequal(split(\"a,,b\", \",\"), [\"a\"; \"\"; "
           "\"b\"])",
           "isequal(split([\"a b\"; \"c d\"; \"e f\"]), [\"a\" \"b\"; \"c\" \"d\"; \"e\" \"f\"]) && isequal(split(\"a "
           "b c\", \" \", 2), "
           "[\"a\" \"b\" \"c\"])",
           "[p, m] = split(\"x==y=z\", [\"=\" \"==\"]); isequal(p, [\"x\"; \"y\"; \"z\"]) && isequal(m, [\"==\"; "
           "\"=\"])",
           "isequal(split('C:\\new\\t', '\\'), {'C:'; 'new'; 't'}) && isequal(split({'a-b'; 'c-d'}, '-'), {'a' 'b'; "
           "'c' 'd'}) && "
           "isequal(split([\"a b\", \"c d\"; \"e f\", \"g h\"]), cat(3, [\"a\" \"c\"; \"e\" \"g\"], [\"b\" \"d\"; "
           "\"f\" \"h\"]))",
           "isequal(split([\"a b\" \"c d\"]), cat(3, [\"a\" \"c\"], [\"b\" \"d\"])) && isequal(split(\" a  b\"), "
           "[\"\"; \"a\"; \"b\"])",
           "try, split([\"a b\"; \"c\"]); ok = false; catch e, ok = strcmp(e.identifier, "
           "'Eigenkleid:split:unequalParts'); end; ok",
           "isequal(extractAfter({'xa'; 'yb '}, 1), {'a'; 'b '}) && isequal(extractBefore([\"a=1\" \"b=2\"], '='), "
           "[\"a\" \"b\"]) && "
           "strcmp(extractAfter('a=b=c', '='), 'b=c')",
           "c = {'x'; 'y'}; isequal(c == \"y\", [false; true]) && isequal(\"y\" ~= c, [true; false]) && iscell([\"a\" "
           "{'b'}])",
       })
    EXPECT_EQ(run(code), "logical 1x1 1") << code;
}

TEST(Interp, RegexpStartsWithQuantifier) {
  EXPECT_EQ(run("isequal(regexp('a*bc*d', '*', 'split'), {'a', 'bc', 'd'})"), "logical 1x1 1");
  EXPECT_EQ(run("isequal(regexp('a++b', '++'), 2) && strcmp(regexprep('a?b', '?', '!'), 'a!b')"), "logical 1x1 1");
  EXPECT_EQ(run("regexp('aB*', '(?i)*') == 3 && regexp('x*b', '*B', 'ignorecase') == 2 && isequal(regexp('a**b', "
                "'*{2}', 'match'), {'**'}) && isempty(regexp('ab', '*'))"),
            "logical 1x1 1");
}

TEST(Interp, FolderContents) {
  const std::string setup =
      "d = tempname; mkdir([d, '/@c']); mkdir([d, '/+p']); for n = {'b.m', 'a.m', 'x.mat', 't.txt'}, "
      "fclose(fopen([d, '/', n{1}], 'w')); end; s = what(d); rmdir(d, 's'); ";
  EXPECT_EQ(run(setup + "isequal(s.m, {'a.m'; 'b.m'}) && isequal(s.mat, {'x.mat'})"), "logical 1x1 1");
  EXPECT_EQ(run(setup + "isequal(s.classes, {'c'}) && isequal(s.packages, {'p'}) && isempty(s.p)"), "logical 1x1 1");
  EXPECT_EQ(run("isempty(what('no_such_folder'))"), "logical 1x1 1");
}

#ifdef EIGENKLEID_WITH_ARCHIVES
TEST(Interp, Archives) {
  const std::string setup =
      "d = tempname; mkdir(d); f = [d '/a.bin']; rng(1); x = uint8([zeros(1, 5000) mod(1:70000, 251) "
      "randi([0 255], 1, 40000) floor(rand(1, 30000) .^ 4 * 90)]); h = fopen(f, 'w'); fwrite(h, x); fclose(h); ";
  const std::string read = "h = fopen(g{1}); y = fread(h, [1 Inf], '*uint8'); fclose(h); ", done = "rmdir(d, 's'); ";
  EXPECT_EQ(run(setup + "z = gzip(f); s = dir(z{1}); g = gunzip(z{1}, [d '/u']); " + read + done +
                "isequal(x, y) && s.bytes < 70000"),
            "logical 1x1 1");
  EXPECT_EQ(run(setup + "n = zip([d '/z'], '*.bin', d); g = unzip([d '/z'], [d '/u']); " + read + done +
                "isequal(x, y) && isequal(n, {'a.bin'})"),
            "logical 1x1 1");
  // The word 'hello', compressed by the program gzip.
  const std::string hello = "h = fopen([d '/z.gz'], 'w'); fwrite(h, [31 139 8 0 0 0 0 0 0 3 203 72 205 201 201 7 0 ";
  EXPECT_EQ(run(setup + hello + "134 166 16 54 5 0 0 0]); fclose(h); g = gunzip([d '/z.gz']); " + read + done +
                "strcmp(char(y), 'hello')"),
            "logical 1x1 1");
  // Damaged data, a wrong format, missing files, and a name that leaves the folder.
  for (const std::string& bad :
       {hello + "134 166 16 55 5 0 0 0]); fclose(h); gunzip([d '/z.gz'])",
        hello + "134]); fclose(h); gunzip([d '/z.gz'])", std::string("gunzip(f, [d '/u'])"), std::string("unzip(f)"),
        std::string("zip([d '/z'], 'none', d)"),
        std::string("zip([d '/z.zip'], 'a.bin', d); h = fopen([d '/z.zip']); y = fread(h)'; fclose(h); "
                    "y = strrep(char(y), 'a.bin', '../ab'); h = fopen([d '/z.zip'], 'w'); fwrite(h, y); fclose(h); "
                    "unzip([d '/z.zip'], [d '/u'])")})
    EXPECT_EQ(run(setup + "try, " + bad + "; r = 0; catch, r = 1; end; " + done + "r"), "double 1x1 1") << bad;
}

// The sizes and names in the directory of a ZIP archive are not always correct.
TEST(Interp, DamagedArchives) {
  Classes c;
  const std::string setup =
      "d = tempname; mkdir(d); f = [d '/abcdefgh.bin']; h = fopen(f, 'w'); fwrite(h, zeros(1, 100000)); fclose(h); "
      "zip([d '/z.zip'], 'abcdefgh.bin', d); h = fopen([d '/z.zip']); y = fread(h)'; fclose(h); "
      "p = strfind(char(y), char([80 75 1 2])); ";
  const std::string unpack =
      "h = fopen([d '/z.zip'], 'w'); fwrite(h, y); fclose(h); r = ''; try, unzip([d '/z.zip'], [d '/u']); catch e, "
      "r = e.identifier; end, n = numel(dir([d '/u/*bin*'])); rmdir(d, 's'); ";
  const std::string bad = "n == 0 && strcmp(r, 'Eigenkleid:archive:badData')", yes = "logical 1x1 1";
  EXPECT_EQ(c(setup + unpack + "n == 1 && isempty(r)"), yes);
  EXPECT_EQ(c(setup + "y([p + 20, 19]) = y(19) - 1; " + unpack + bad), yes);
  // The packed data are complete, so the file stays, and the error comes after it, as with Octave for a checksum.
  const std::string size = "y([p + 24:p + 27, 23:26]) = [0 0 2 0 0 0 2 0]; ", sum = "y([p + 16:p + 19, 15:18]) = 0; ";
  const std::string small = "y([p + 24:p + 27, 23:26]) = [10 0 0 0 10 0 0 0]; ";
  const std::string whole = "v = fileread([d '/u/abcdefgh.bin']); ";
  for (const auto& change : {std::pair<std::string, std::string>{size, "archive:badData"},
                             {sum, "unzip:badChecksum"},
                             {small, "archive:badData"},
                             {"y(p + 24:p + 27) = [10 0 0 0]; ", "archive:badData"},
                             {small + sum, "unzip:badChecksum"},
                             {size + sum, "unzip:badChecksum"}}) {
    std::string kept = unpack;
    kept.insert(kept.find("rmdir"), whole);
    EXPECT_EQ(c(setup + change.first + kept +
                "n == 1 && isequal(double(v), zeros(1, 100000)) && strcmp(r, 'Eigenkleid:" + change.second + "')"),
              yes)
        << change.first;
  }
  // As with Octave, the size in the header before the data has no effect.
  EXPECT_EQ(c(setup + "y(23:26) = [10 0 0 0]; " + unpack + "n == 1 && isempty(r)"), yes);
  // Data that end too early leave no file.
  EXPECT_EQ(c(setup + "y(60:p - 1) = 0; " + unpack + bad), yes);
  for (const char* name :
       {"C:/defgh.bin", "C:\\defgh.bin", "abc\\efgh.bin", "./C:/fgh.bin", "../defgh.bin", "/bcdefgh.bin"}) {
    EXPECT_EQ(c(setup + "y = double(strrep(char(y), 'abcdefgh.bin', '" + name + "')); " + unpack +
                "n == 0 && strcmp(r, 'Eigenkleid:unzip:badName')"),
              yes)
        << name;
  }
}

// Large files are unpacked in pieces.
TEST(Interp, LargeArchives) {
  Classes c;
  EXPECT_EQ(c("d = tempname; mkdir(d); f = [d '/a.bin']; rng(1); x = uint8(repmat(randi([0 255], 1, 30011), 1, 100)); "
              "h = fopen(f, 'w'); fwrite(h, x); fclose(h); g = gunzip(gzip(f), [d '/u']); zip([d '/z'], f); "
              "q = unzip([d '/z'], [d '/v']); r = true; for k = [g q], h = fopen(k{1}); y = fread(h, [1 Inf], "
              "'*uint8'); fclose(h); r = r && isequal(x, y); end, r = r && numel(dir([d '/u/a*'])) == 1; "
              "rmdir(d, 's'); r"),
            "logical 1x1 1");
}
#endif

// The test values of RFC 1321, and lengths around the size of a block against the same data in parts of another class.
TEST(Interp, DigestMD5) {
  Interp in;
  in.eval("function h = md(x), h = sprintf('%.2x', digestMD5(x)); end");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(in.eval(code)), "logical 1x1 1") << code; };
  yes("strcmp(md(''), 'd41d8cd98f00b204e9800998ecf8427e') && strcmp(md('a'), '0cc175b9c0f1b6a831c399e269772661')");
  yes("strcmp(md('abc'), '900150983cd24fb0d6963f7d28e17f72') && strcmp(md('message digest'), "
      "'f96b697d7cb7938d525a2f31aaf161d0')");
  yes("strcmp(md('a':'z'), 'c3fcd3d76192e4007dfb496cca67e13b') && strcmp(md(['A':'Z', 'a':'z', '0':'9']), "
      "'d174ab98d277d9f5a5611c2c9f419d9f')");
  yes("strcmp(md(repmat('1234567890', 1, 8)), '57edf4a22be3c955ac49da2e2107b67a')");
  yes("h = {}; for n = [54:57 62:66 118:121 127:129], h{end + 1} = md(char(mod(1:n, 90) + 33)); if ~strcmp(h{end}, "
      "md(uint8(mod(1:n, 90) + 33))) || ~strcmp(h{end}, md(mod(1:n, 90) + 33)), h = {'', ''}; break, end, end, "
      "numel(unique(h)) == 16");
}

}  // namespace

// Pulseq, YALMIP and the toolboxes of Corke write their tests as functions.
TEST(Interp, FunctionTests) {
  namespace fs = std::filesystem;
  const fs::path dir = freshPath("eigenkleid function tests");
  fs::create_directories(dir);
  std::ofstream(dir / "demo_test.m") << R"M(function tests = demo_test
  tests = functiontests(localfunctions);
end
function setupOnce(tc), tc.TestData.x = 3; end
function teardownOnce(tc), assignin('base', 'last', tc.TestData.x); end
function setup(tc), tc.TestData.y = tc.TestData.x + 1; end
function teardown(tc), assignin('base', 'y', tc.TestData.y); end
function good_test(tc)
  tc.verifyEqual(tc.TestData.y, 4); verifyEqual(tc, [1 2+1e-12], [1 2], 'absTol', 1e-10); tc.verifyEqual(11, 10, 'RelTol', 0.11);
  tc.verifyEqual({1, struct('a', NaN)}, {1, struct('a', NaN)}); tc.verifyEqual({1.01}, {1}, 'AbsTol', 0.1);
  tc.verifyError(@() error('a:b', 'x'), 'a:b'); tc.verifyError(@() error('x'), ?MException); tc.verifyWarning(@() warning('a:c', 'x'), 'a:c'); tc.verifyWarningFree(@() 1);
  tc.verifyClass(5, 'double'); tc.verifySize(ones(2, 3), [2 3]); tc.verifyLength(1:4, 4); tc.verifyInstanceOf(tc, 'handle');
  tc.verifyEmpty([]); tc.assertNotEmpty(1); tc.verifyGreaterThan([2 3], 1); tc.verifyLessThanOrEqual(1, 1); tc.verifyFalse(false);
  f = tc.applyFixture(matlab.unittest.fixtures.TemporaryFolderFixture); tc.assertTrue(isfolder(f.Folder));
  assignin('base', 'folder', f.Folder); tc.TestData.y = 10;
end
function testBad(tc)
  tc.verifyEqual([1 2 3], [1 2 4], 'a note'); tc.verifyEqual(1.1, 1, 'RelTol', 0.01, 'AbsTol', 0.01); tc.verifyTrue(1);
  tc.verifyError(@() 1, 'a:b'); tc.verifyFail('note'); tc.verifyEqual(single(1), 1); tc.verifySize(1, [1 2]);
  tc.verifyError(@() error('a:c', 'x'), 'a:b'); tc.verifyEqual([1 2], [1; 2]);
end
function test_error(tc), x = [1 2 3]; x(7), end
function test_assert(tc), tc.assertEqual(1, 2); assignin('base', 'reached', 1), end
function test_assume(tc), tc.assumeTrue(false, 'no camera'); assignin('base', 'reached', 1), end
function helper(tc), assignin('base', 'reached', 1), end
)M";
  Quiet q;
  q.in.addPath(dir.string());
  q.in.eval("reached = 0; r = runtests('demo_test'); n = arrayfun(@(t) numel(t.Details.DiagnosticRecord), r);");
  auto value = [&](const std::string& code) { return interp::repr(q.in.evalString(code, 1).at(0)); };
  EXPECT_EQ(value("[r.Passed; r.Failed; r.Incomplete]"), value("logical([1 0 0 0 0; 0 1 1 1 0; 0 0 1 1 1])"));
  EXPECT_EQ(value("n"), "double 1x5 0 9 1 1 1");
  EXPECT_EQ(
      value("strjoin({r.Name})"),
      value(
          "'demo_test/good_test demo_test/testBad demo_test/test_error demo_test/test_assert demo_test/test_assume'"));
  EXPECT_EQ(value("[reached, last, y, isfolder(folder)]"), "double 1x4 0 3 4 0");
  EXPECT_NE(q.out.find("a note"), std::string::npos) << q.out;
  EXPECT_NE(q.out.find("1 passed, 3 failed, 3 incomplete"), std::string::npos) << q.out;
  EXPECT_THROW(q.in.eval("assertSuccess(r)"), Eigenkleid::Error);
  EXPECT_THROW(q.in.eval("runtests('no_such_test')"), Eigenkleid::Error);
  q.in.eval("assertSuccess(r([1 5])); s = run(demo_test); one = runtests('demo_test/good_test');");
  EXPECT_EQ(value("[numel(s), numel(one), size(table(r))]"), "double 1x4 5 1 5 6");
  q.in.eval("all = testsuite('" + dir.string() + "'); p = runtests('demo_test', 'ProcedureName', 'test_assume');");
  EXPECT_EQ(value("[numel(all), numel(p), p.Incomplete]"), "double 1x3 5 1 1");
  q.in.eval("import matlab.unittest.TestSuite; f = '" + dir.string() +
            "'; a = TestSuite.fromFolder(f, 'IncludingSubfolders', true); b = TestSuite.fromFile([f '/demo_test.m']);");
  EXPECT_EQ(value("[numel(a), numel(b), isa(a, 'matlab.unittest.Test')]"), "double 1x3 5 5 1");
  fs::remove_all(dir);
}

// Tests written as classes: the order of the setup and teardown methods, parameters, and the copy for each test.
TEST(Interp, ClassTests) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_classtests_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir / "+pk");
  std::ofstream(dir / "ElBaseCase.m") << R"M(classdef (Abstract) ElBaseCase < matlab.unittest.TestCase
  properties, x = 0; end
  methods (TestClassSetup), function openBase(t), note('A'); t.x = 5; end, end
  methods (TestClassTeardown), function closeBase(~), note('a'); end, end
  methods (TestMethodSetup), function before(t), note('B'); t.addTeardown(@() note('z')); end, end
  methods (TestMethodTeardown), function after(~), note('b'); end, end
end
)M";
  std::ofstream(dir / "note.m") << "function note(s)\nglobal elNotes\nelNotes = [elNotes s];\nend\n";
  std::ofstream(dir / "ElDemo.m") << R"M(% A comment before the class.
classdef ElDemo < ElBaseCase
  properties (TestParameter)
    n = {1, 'two words', @three}; s = struct('small', 1, 'large', 100);
  end
  methods (TestClassSetup), function openIt(~), note('C'); end, end
  methods (TestClassTeardown), function closeIt(~), note('c'); end, end
  methods (TestMethodSetup), function beforeIt(~), note('D'); end, end
  methods (TestMethodTeardown), function afterIt(~), note('d'); end, end
  methods (Test)
    function changes(t), note('1'); t.verifyEqual(t.x, 5); t.x = 6; end
    function fresh(t), note('2'); t.verifyEqual(t.x, 5); end
  end
  methods (Test, TestTags = {'slow'})
    function pairs(t, n, s), note('.'); t.verifyNotEmpty(n); t.verifyLessThan(s, 50); end
  end
  methods, function notATest(~), note('!'); end, end
end
function r = three(), r = 3; end
)M";
  std::ofstream(dir / "ElBroken.m") << R"M(classdef ElBroken < matlab.unittest.TestCase
  properties (TestParameter), none = {}; end
  methods (TestClassSetup), function open(t), t.applyFixture(ElFixture); t.assertEqual(1, 2); end, end
  methods (Test)
    function a(~), note('!'); end
    function b(~, none), note('!'); end
  end
end
)M";
  std::ofstream(dir / "ElFixture.m") << R"M(classdef ElFixture < matlab.unittest.fixtures.Fixture
  methods
    function setup(f), note('F'); f.addTeardown(@() note('g')); f.applyFixture(matlab.unittest.fixtures.WorkingFolderFixture); end
    function teardown(~), note('f'); end
  end
end
)M";
  std::ofstream(dir / "+pk" / "ElPacked.m") << R"M(classdef ElPacked < eigenkleid.unittest.TestCase
  methods (Test), function one(t), t.verifyTrue(true); end, end
end
)M";
  std::ofstream(dir / "ElShared.m")
      << R"M(classdef (SharedTestFixtures = {ElFixture}) ElShared < matlab.unittest.TestCase
  methods (Test), function one(~), end, end
end
)M";
  Classes c;
  const std::string d = dir.string(), yes = "logical 1x1 1";
  c.q.in.addPath(d);
  c("global elNotes; elNotes = ''; here = pwd; r = runtests('ElDemo'); 1");
  EXPECT_EQ(c("strcmp(elNotes, ['AC' 'BD1dbz' 'BD2dbz' repmat('BD.dbz', 1, 6) 'ca'])"), yes) << c("elNotes");
  EXPECT_EQ(c("[r.Passed]"), "logical 1x8 1 1 1 0 1 0 1 0");
  EXPECT_EQ(c("strcmp(strjoin({r([1 3 6 7]).Name}), 'ElDemo/changes ElDemo/pairs(n=value1,s=small) "
              "ElDemo/pairs(n=twoWords,s=large) ElDemo/pairs(n=value3,s=small)')"),
            yes)
      << c("strjoin({r.Name})");
  EXPECT_EQ(c("elNotes = ''; r = runtests('ElBroken'); strcmp(elNotes, 'Ffg') && isequal(pwd, here)"), yes)
      << c("elNotes");
  EXPECT_EQ(c("[numel(r), r.Passed, r.Failed, r.Incomplete]"), "double 1x4 1 0 1 1");
  EXPECT_EQ(
      c("[numel(run(ElDemo)), numel(run(ElDemo, 'fresh')), numel(runtests('ElDemo/pairs')), "
        "numel(runtests('ElDemo/pairs(n=value1,s=small)')), numel(runtests('ElDemo', 'ProcedureName', 'fresh'))]"),
      "double 1x5 8 1 6 1 1");
  EXPECT_EQ(c("import matlab.unittest.TestSuite; r = run([TestSuite.fromClass(?ElDemo), TestSuite.fromFile('" + d +
              "/+pk/ElPacked.m')]); numel(r) == 9 && strcmp(r(9).Name, 'pk.ElPacked/one') && r(9).Passed"),
            yes);
  EXPECT_EQ(c("numel(testsuite('ElBaseCase'))"), "double 1x1 0");
  std::ofstream(dir / "ElPoint.m") << "classdef ElPoint\nproperties (Access = private), v = {}; end\n"
                                      "methods, function o = ElPoint(v), o.v = {v}; end, end\nend\n";
  EXPECT_EQ(
      c("t = eigenkleid.unittest.FunctionTestCase; t.verifyEqual(ElPoint(1), ElPoint(1 + 1e-12), 'AbsTol', 1e-9); "
        "t.verifyNotEqual(ElPoint(1), ElPoint(1.1), 'RelTol', 1e-3); t.Failed"),
      "logical 1x1 0");
  EXPECT_EQ(c("t.verifyEqual(ElPoint(1), ElPoint(1 + 1e-12)); t.Failed"), yes);
  EXPECT_EQ(c("testsuite('ElShared')"), "error Eigenkleid:testsuite:notSupported");
  EXPECT_EQ(c("testsuite('ElFixture')"), "error Eigenkleid:testsuite:notTestClass");
  c("warning('off', 'Eigenkleid:testsuite:badClass'); 1");
  EXPECT_EQ(c("numel(testsuite('" + d + "'))"), "double 1x1 9");
  fs::remove_all(dir);
}

// The names matlab.unittest.* lead to the classes of eigenkleid.unittest.
TEST(Interp, UnitTestNames) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_unittest_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir);
  Classes c;
  c.q.in.addPath(dir.string());
  const auto expectAll = [&](const std::vector<const char*>& lines) {
    for (const char* line : lines) EXPECT_EQ(c(line), "logical 1x1 1") << line;
  };
  for (const char* package : {"matlab", "eigenkleid"}) {
    const std::string name = package;
    c("t = " + name + ".unittest.FunctionTestCase; r = " + name +
      ".unittest.TestRunner.withTextOutput('Verbosity', 1);");
    c("import " + name + ".unittest.TestSuite; import " + name + ".unittest.constraints.*;");
    expectAll(
        {"strcmp(class(t), 'eigenkleid.unittest.FunctionTestCase')", "isa(t, 'matlab.unittest.TestCase')",
         "isa(t, 'eigenkleid.unittest.TestCase')", "isa(t, 'handle') && ~isa(t, 'matlab.unittest.Test')",
         "strcmp(class(r), 'eigenkleid.unittest.TestRunner')", "exist('matlab.unittest.TestCase', 'class') == 8",
         "exist('matlab.unittest.NoClass', 'class') == 0", "isempty(matlab.unittest.Test.empty(1, 0))",
         "q = ?matlab.unittest.TestCase; strcmp(q.Name, 'eigenkleid.unittest.TestCase')",
         "t.verifyClass(t, 'matlab.unittest.FunctionTestCase'); t.verifyInstanceOf(t, 'matlab.unittest.TestCase'); "
         "~t.Failed",
         "verifyThat(t, 5, IsEqualTo(5)); verifyThat(t, 5.1, IsEqualTo(5, 'Within', AbsoluteTolerance(0.2))); "
         "verifyThat(t, 5.1, IsEqualTo(5, 'Within', RelativeTolerance(0.1))); verifyThat(t, [], IsEmpty); "
         "verifyThat(t, 1, ~IsEmpty); verifyThat(t, struct('a', 1), HasField('a')); verifyThat(t, ones(2, 3), "
         "HasSize([2 3])); verifyThat(t, 1:3, HasLength(3)); verifyThat(t, 1:3, HasElementCount(3)); "
         "verifyThat(t, 1, IsOfClass('double')); verifyThat(t, 2, IsGreaterThan(1)); verifyThat(t, 2, "
         "IsLessThanOrEqualTo(2)); ~t.Failed",
         "verifyThat(t, 2, ~IsLessThan(3)); t.Failed && numel(t.Records) == 1",
         "verifyThat(t, 5.1, IsEqualTo(5)); numel(t.Records) == 2"});
    std::ofstream(dir / ("MyCase" + name + ".m"))
        << "classdef MyCase" << name << " < " << name << ".unittest.TestCase\n  methods (Test)\n"
        << "    function testOne(t), t.verifyTrue(true); verifyTrue@" << name
        << ".unittest.TestCase(t, t.inner()); end\n"
        << "  end\n  methods (Access = ?matlab.unittest.TestCase)\n    function r = inner(~), r = true; end\n  "
           "end\nend\n";
    EXPECT_EQ(c("m = MyCase" + name + "; m.inner()"), "error Eigenkleid:class:accessDenied");
    EXPECT_EQ(c("m = MyCase" + name + "; m.testOne(); isa(m, 'matlab.unittest.TestCase') && ~m.Failed"),
              "logical 1x1 1");
    EXPECT_EQ(c("q = runtests('MyCase" + name + "'); [q.Passed]"), "logical 1x1 1");
  }
  EXPECT_EQ(c("matlab.unittest.NoClass").substr(0, 5), "error");
  std::filesystem::remove_all(dir);
}

// MAT-files of version 4: five int32, the name and the values, in both byte orders.
TEST(InterpFile, MatFilesOfVersion4) {
  Classes c;
  const std::filesystem::path file = freshPath("el_v4", ".mat");
  std::string out;
  const auto put = [&](const void* p, size_t n, bool big) {
    std::string s(static_cast<const char*>(p), n);
    if (big) std::reverse(s.begin(), s.end());
    out += s;
  };
  const auto matrix = [&](int type, int rows, int cols, const std::string& name, const std::vector<double>& v, bool big,
                          int imaginary = 0) {
    for (int x : {type + (big ? 1000 : 0), rows, cols, imaginary, int(name.size()) + 1}) put(&x, 4, big);
    out.append(name.c_str(), name.size() + 1);
    for (double x : v) {
      const float f = float(x);
      const int i = int(x);
      const short h = short(i);
      const unsigned short u = static_cast<unsigned short>(i);
      const unsigned char b = static_cast<unsigned char>(i);
      switch (type / 10) {
        case 0:
          put(&x, 8, big);
          break;
        case 1:
          put(&f, 4, big);
          break;
        case 2:
          put(&i, 4, big);
          break;
        case 3:
          put(&h, 2, big);
          break;
        case 4:
          put(&u, 2, big);
          break;
        default:
          put(&b, 1, big);
      }
    }
  };
  const auto save = [&](const std::string& bytes) { std::ofstream(file, std::ios::binary) << bytes; };
  for (bool big : {false, true}) {
    out.clear();
    matrix(0, 2, 2, "a", {1, 3, 2, 4.5}, big);
    matrix(0, 1, 2, "z", {1, 3, 2, 0}, big, 1);
    matrix(1, 2, 2, "t", {97, 99, 98, 100}, big);
    matrix(2, 3, 3, "s", {1, 3, 3, 1, 2, 2, 7, 8, 0}, big);
    matrix(2, 2, 4, "w", {1, 2, 2, 2, 5, 0, 6, 0}, big);
    matrix(10, 1, 2, "f", {0.5, -2}, big);
    matrix(20, 1, 2, "i", {-70000, 5}, big);
    matrix(30, 1, 2, "h", {-3, 5}, big);
    matrix(40, 1, 2, "u", {65535, 5}, big);
    matrix(50, 1, 3, "b", {255, 0, 7}, big);
    matrix(0, 0, 3, "e", {}, big);
    save(out);
    c("q = load('" + file.string() + "');");
    expectTrue(c, {"isequal(q.a, [1 2; 3 4.5]) && isa(q.a, 'double')", "isequal(q.z, [1+2i 3])",
                   "isequal(q.t, ['ab'; 'cd']) && ischar(q.t)",
                   "issparse(q.s) && isequal(size(q.s), [3 2]) && isequal(full(q.s), [7 0; 0 0; 0 8])",
                   "issparse(q.w) && isequal(full(q.w), [0 5+6i; 0 0])", "isequal(q.f, [0.5 -2])",
                   "isequal(q.i, [-70000 5]) && isequal(q.h, [-3 5]) && isequal(q.u, [65535 5])",
                   "isequal(q.b, [255 0 7]) && isequal(size(q.e), [0 3])"});
    const std::string all = out;
    for (size_t n = 1; n < all.size(); n += 7) {
      save(all.substr(0, n));
      const std::string r = c("load('" + file.string() + "', 'none')");
      EXPECT_TRUE(r.substr(0, 5) == "error" || r == "double 0x0") << n << " " << r;
    }
  }
  std::filesystem::remove(file);
}

TEST(InterpFile, ProteinDataBankText) {
  Classes c;
  const std::filesystem::path file = freshPath("el_pdb", ".pdb");
  std::ofstream(file) << "HEADER    TEST MOLECULE                           01-JAN-26   0ABC\n"
                         "TITLE     A SMALL\n"
                         "TITLE    2 PEPTIDE\n"
                         "SEQRES   1 A    2  GLY ALA\n"
                         "SEQRES   1 B    1  SER\n"
                         "MODEL        1\n"
                         "ATOM      1  N   GLY A   1      -1.500   2.250  10.125  1.00 12.50           N1+\n"
                         "ATOM      2  CA AALA A   2B   -234.567   0.000   3.000  0.50  3.00           C\n"
                         "TER       3      ALA A   2B\n"
                         "HETATM    4 ZN    ZN A   3       1.000   2.000   3.000  1.00  1.00          ZN\n"
                         "ENDMDL\n"
                         "MODEL        2\n"
                         "ATOM      1  N   GLY A   1       9.000   8.000   7.000  1.00  0.00           N\n"
                         "ENDMDL\nEND\n";
  c("p = pdbread('" + file.string() + "'); a = p.Model(1).Atom;");
  expectTrue(
      c, {"strcmp(p.Header.idCode, '0ABC') && strcmp(p.Header.classification, 'TEST MOLECULE')",
          "strcmp(p.Title, 'A SMALL PEPTIDE') && isequal([p.Sequence.NumOfResidues], [2 1])",
          "isequal({p.Sequence.ResidueNames}, {'GLY ALA', 'SER'}) && isequal([p.Sequence.ChainID], 'AB')",
          "numel(p.Model) == 2 && isequal([a.X], [-1.5 -234.567]) && isequal([a(:).Z]', [10.125; 3])",
          "isequal({a.AtomName}, {'N', 'CA'}) && isequal({a.altLoc}, {'', 'A'}) && isequal({a.iCode}, {'', 'B'})",
          "isequal([a.resSeq], [1 2]) && isequal([a.occupancy], [1 0.5]) && isequal([a.tempFactor], [12.5 3])",
          "strcmp(a(1).charge, '1+') && strcmp(a(1).element, 'N') && strcmp(p.Model(1).HeterogenAtom.resName, 'ZN')",
          "p.Model(1).Terminal.resSeq == 2 && isempty(p.Model(2).HeterogenAtom) && p.Model(2).Atom.X == 9"});
  std::ofstream(file) << "nothing\n";
  EXPECT_EQ(c("pdbread('" + file.string() + "')").substr(0, 5), "error");
  std::filesystem::remove(file);
}

TEST(InterpFile, ReadmatrixWithComments) {
  Classes c;
  const std::filesystem::path file = freshPath("el_comments", ".txt");
  std::ofstream(file) << "# seed 5, [111]\n1 2 3 # end\n4 5 6\n";
  EXPECT_EQ(c("isequal(readmatrix('" + file.string() + "', 'CommentStyle', '#'), [1 2 3; 4 5 6])"), "logical 1x1 1");
  std::ofstream(file) << "1,2 /* a\nb */\n3,4\n";
  EXPECT_EQ(c("isequal(readmatrix('" + file.string() + "', 'CommentStyle', {'/*', '*/'}), [1 2; 3 4])"),
            "logical 1x1 1");
  std::filesystem::remove(file);
}

// Behavior that EasySpin needs. Its tests confirm it; only the row of str2num and textread have a second source,
// Octave.
TEST(Interp, FilesAndValuesThatEasySpinReads) {
  Classes c;
  expectTrue(
      c, {
             "x1(:) = [1; 2; 3]; isequal(x1, [1 2 3])",
             "isequal(str2num(['1 2'; '3 4']), [1 2; 3 4])",
             "f = [tempname '.txt']; h = fopen(f, 'w'); fprintf(h, '1 2 3\\n4 5 6\\n'); fclose(h); [p, q, r] = "
             "textread(f, "
             "'%f %f %f'); a = textread(f); delete(f); isequal(a, [1 2 3; 4 5 6]) && isequal([p q r], a)",
             // The fields without a result do not fit the next line, so the row ends before it.
             "t = sprintf('1 AB 0.5\\n2 CD 1.5\\n3 EF 2.5'); a = textscan(t, '%d %s %f %*f %*f'); isequal(a{1}, "
             "int32([1; 2; "
             "3])) && isequal(a{2}, {'AB'; 'CD'; 'EF'}) && isequal(a{3}, [0.5; 1.5; 2.5])",
             // They take the numbers of the next line when they fit.
             "a = textscan(sprintf('1 2\\n3 4\\n5 6'), '%f %f %*f'); isequal(a{1}, [1; 4]) && isequal(a{2}, [2; 5])",
             "V = magic(4); F = griddedInterpolant({1:4, 1:4}, cat(3, V, 2 * V)); isequal(F([1.5 2; 2 3.5]), [6.5 13; "
             "9 18]) "
             "&& isequal(size(F({1:3, 1:2})), [3 2 2]) && isequal(F(2, 2), [11 22])",
             "V = rand(4, 5, 3); Q = [2.3 1.5; 4 5; 0 2; 9 9]; ok = true; for m = {'linear', 'nearest', 'spline', "
             "'cubic'}, "
             "F = griddedInterpolant({1:4, 1:5}, V, m{1}); y = F(Q); for k = 1:3, G = griddedInterpolant({1:4, 1:5}, "
             "V(:, :, k), "
             "m{1}); ok = ok && isequaln(y(:, k), G(Q)); end, end; ok",
             "d = parseString(matlab.io.xml.dom.Parser, '<a b=\"1\"><c>t</c></a>'); e = getDocumentElement(d); "
             "hasChildNodes(d) "
             "&& strcmp(getNodeName(e), 'a') && getLength(getChildNodes(e)) == 1",
             "lastwarn('old'); warning(''); warning('a:b', ''); strcmp(lastwarn, 'old')",
         });
  EXPECT_EQ(c("x2 = []; x2(:) = [1 2 3];"), "error Eigenkleid:index:lhsrhsmismatch");
}

// A function handle does not stop the save of the other values; the warning names its place.
TEST(Interp, SaveLeavesOutFunctionHandles) {
  Classes c;
  c("w = warning('off', 'Eigenkleid:save:functionHandle'); f = [tempname '.mat']; a = 5; g = inline('x + 1');");
  expectTrue(
      c, {
             "s = struct('p', 1, 'h', g, 'c', {{1, g, 'z'}}); save(f); q = load(f); q.a == 5 && ~isfield(q, 'g') && "
             "isequal(q.s, struct('p', 1, 'c', {{1, [], 'z'}}))",
             "[m, id] = lastwarn; contains(m, 'g, s.h, s.c{2}') && strcmp(id, 'Eigenkleid:save:functionHandle')",
             "t = struct('h', {g, 7}, 'k', {g, g}, 'n', {1, 2}); save(f, 't', 'g'); q = load(f); "
             "isequal(fieldnames(q), {'t'}) && isequal(q.t, struct('h', {[], 7}, 'n', {1, 2})) && contains(lastwarn, "
             "'t(1).h, t(1).k, t(2).k, g')",
             "save(f, '-struct', 's'); q = load(f); isequal(fieldnames(q), {'p'; 'c'})",
             "lastwarn(''); save(f, 'a'); isempty(lastwarn)",
         });
  EXPECT_EQ(c("save(f, 'g')"), "error Eigenkleid:save:notSupported");
  EXPECT_EQ(c("load(f).a"), "double 1x1 5");  // the error does not change the file
  c("delete(f); warning(w);");
}

// Each object is written once, and one more time only when a handle has to be left out.
TEST(Interp, SaveWritesObjectsOnce) {
  Classes c;
  c("classdef Counted\n  properties, x = 1; end\n"
    "  methods, function s = saveobj(o), global calls; calls = calls + 1; s = o; end, end\nend\n");
  c("global calls; f = [tempname '.mat']; w = warning('off', 'Eigenkleid:save:functionHandle');");
  expectTrue(c, {
                    "calls = 0; u = {Counted(), Counted(), 3}; save(f, 'u'); n = calls; q = load(f); "
                    "n == 2 && isequal(q.u, u)",
                    "u{3} = inline('x + 1'); save(f, 'u'); q = load(f); isequal(q.u, [u(1:2) {[]}])",
                    "v = 4; save(f, 'v', '-append'); q = load(f); q.v == 4 && isequal(q.u, [u(1:2) {[]}])",
                });
  c("delete(f); warning(w);");
}

// An anonymous function keeps the variables that it uses, and no others.
TEST(Interp, SaveWritesAnonymousFunctions) {
  Classes c;
  c("f = [tempname '.mat']; lastwarn(''); a = 2; M = [1 2; 3 4]; unused = 7; k = @(x) x * a; t = \"s\"; "
    "h1 = @(x) x + 1; h2 = @(x) x + a; h3 = @(x) M * x; h4 = @(x) k(x) + 1; h5 = @(n) repmat(t, 1, n); "
    "s.f = {h2, 3}; m = containers.Map({'k'}, {h4}, 'UniformValues', false); "
    "save(f, 'h1', 'h2', 'h3', 'h4', 'h5', 's', 'm'); clear a M k t; a = -1; q = load(f);");
  expectTrue(c, {
                    "isempty(lastwarn)",
                    "q.h1(1) == 2 && q.h2(1) == 3 && isequal(q.h3([1; 1]), [3; 7]) && q.h4(1) == 3",
                    "isequal(q.h5(2), [\"s\" \"s\"])",
                    "q.s.f{1}(1) == 3 && q.s.f{2} == 3",
                    "g = q.m('k'); g(1) == 3",
                    "w = functions(q.h2); isequal(w.workspace{1}, struct('a', 2))",
                    "strcmp(func2str(q.h3), func2str(h3))",
                    "b = 1; save(f, 'b', '-append'); q = load(f); q.h2(1) == 3 && q.b == 1",
                    "g = getArrayFromByteStream(getByteStreamFromArray(h2)); g(1) == 3",
                });
  c("delete(f);");
}

TEST(Interp, SaveWarnsOfAnotherVersion) {
  Classes c;
  c("w = warning('off', 'Eigenkleid:save:otherVersion'); f = [tempname '.mat']; x = 1; lastwarn('');");
  expectTrue(c, {
                    "save(f, 'x', '-v7'); save(f, 'x', '-v6'); isempty(lastwarn)",
                    "save(f, 'x', '-v7.3', '-nocompression'); [m, id] = lastwarn; strcmp(id, "
                    "'Eigenkleid:save:otherVersion') && contains(m, '-v7.3') && isequal(load(f).x, 1)",
                });
  c("delete(f); warning(w);");
}

// SciPy 1 reads such files, and gives the fields that it gives for the files in SPM12.
TEST(Interp, SaveWritesHandlesOfNamedFunctions) {
  Classes c;
  c("f = [tempname '.mat']; lastwarn(''); function y = own_function(x), y = 2 * x; end; d = tempname; mkdir(d); "
    "h = fopen([d '/el_doubled.m'], 'w'); fprintf(h, 'function y = el_doubled(x)\\n  y = 2 * x;\\nend\\n'); fclose(h); "
    "addpath(d);");
  expectTrue(
      c, {
             "g = @cos; s.h = {@sin, 3}; s.t = \"text\"; save(f, 'g', 's'); q = load(f); isempty(lastwarn) && "
             "strcmp(func2str(q.g), 'cos') && q.g(0) == 1 && q.s.h{1}(0) == 0 && q.s.h{2} == 3 && q.s.t == \"text\"",
             "g = @el_doubled; save(f, 'g'); q = load(f); q.g(4) == 8",
             "b = 1; save(f, 'b', '-append'); q = load(f); q.b == 1 && q.g(4) == 8",
             "h = getArrayFromByteStream(getByteStreamFromArray(@max)); h([1 5 2]) == 5",
             // Inside of an object the handle is an object too.
             "M = containers.Map({'k', 'n'}, {@cos, {@sin}}, 'UniformValues', false); save(f, 'M'); q = load(f); v = "
             "q.M('n'); z = q.M('k'); z(0) == 1 && v{1}(0) == 0",
         });
  // The function of a script exists only there.
  EXPECT_EQ(c("g = @own_function; save(f, 'g')"), "error Eigenkleid:save:notSupported");
  c("rmpath(d); rmdir(d, 's'); delete(f);");
}

// Writes the parts of a MAT-file of version 5 byte for byte. The structure of function handles is the one that SciPy
// shows for files in the packages SPM12 and UnlocBox; the values are made here.
namespace matbytes {
std::string word(uint32_t v) { return std::string(reinterpret_cast<const char*>(&v), 4); }
std::string words(const std::vector<uint32_t>& v) {
  std::string s;
  for (uint32_t x : v) s += word(x);
  return s;
}
std::string element(uint32_t type, const std::string& data) {
  return word(type) + word(uint32_t(data.size())) + data + std::string((8 - data.size() % 8) % 8, '\0');
}
std::string start(uint32_t cls, uint32_t rows, uint32_t cols, const std::string& name) {
  return element(6, words({cls, 0})) + element(5, words({rows, cols})) + element(1, name);
}
std::string text(const std::string& t) {
  std::string wide;
  for (char c : t) wide += std::string{c, '\0'};
  return element(14, start(4, t.empty() ? 0 : 1, uint32_t(t.size()), "") + element(17, wide));
}
std::string chars(const std::vector<std::string>& rows) {  // the rows have the same length
  std::string wide;
  for (size_t j = 0; j < rows[0].size(); ++j)
    for (const std::string& r : rows) wide += std::string{r[j], '\0'};
  return element(14, start(4, uint32_t(rows.size()), uint32_t(rows[0].size()), "") + element(17, wide));
}
std::string number(double v, const std::string& name = "") {
  return element(14, start(6, 1, 1, name) + element(9, std::string(reinterpret_cast<const char*>(&v), 8)));
}
std::string numbers(const std::vector<uint32_t>& v) {
  return element(14, start(13, uint32_t(v.size()), 1, "") + element(6, words(v)));
}
std::string bytes(const std::string& b) { return element(14, start(9, 1, uint32_t(b.size()), "") + element(2, b)); }
std::string cell(const std::vector<std::string>& v, const std::string& name = "") {
  std::string s = start(1, uint32_t(v.size()), 1, name);
  for (const std::string& x : v) s += x;
  return element(14, s);
}
using Fields = std::vector<std::pair<std::string, std::string>>;
std::string structure(const Fields& f, const std::string& name = "", const std::string& old = "") {
  std::string s = start(old.empty() ? 2 : 3, 1, 1, name), names;
  if (!old.empty()) s += element(1, old);  // an object of a class without classdef
  s += element(5, word(32));
  for (const auto& x : f) names += x.first + std::string(32 - x.first.size(), '\0');
  s += element(1, names);
  for (const auto& x : f) s += x.second;
  return element(14, s);
}
std::string opaque(const std::string& cls, const std::string& value) {
  return element(14, element(6, words({17, 0})) + element(1, "") + element(1, "MCOS") + element(1, cls) + value);
}
std::string handle(const Fields& parts, const std::string& name = "") {
  return element(14, start(16, 1, 1, name) + structure({{"matlabroot", text("C:\\Program")},
                                                        {"separator", text("\\")},
                                                        {"sentinel", text("@")},
                                                        {"function_handle", structure(parts)}}));
}
std::string named(const std::string& f, const std::string& name = "") {
  return handle({{"function", text(f)}, {"type", text("simple")}, {"file", text("C:\\else\\" + f + ".m")}}, name);
}
std::vector<uint32_t> reference(uint32_t object) { return {0xDD000000u, 2, 1, 1, object, 1}; }
std::string anonymous(const std::string& f, uint32_t object, const std::string& name = "") {
  return handle({{"function", text(f)},
                 {"type", text("anonymous")},
                 {"file", text("")},
                 {"workspace", opaque("function_handle_workspace", numbers(reference(object)))}},
                name);
}
// The table of n workspaces of function handles.
std::string objectTable(uint32_t n) {
  std::string names = std::string("any\0function_handle_workspace\0", 30);
  names += std::string((8 - names.size() % 8) % 8, '\0');
  std::vector<uint32_t> classes(8), blocks{0, 0}, objects(6);
  classes[5] = 2;
  for (uint32_t k = 1; k <= n; ++k) {
    for (uint32_t x : {1u, 1u, 1u, k - 1}) blocks.push_back(x);
    for (uint32_t x : {1u, 0u, 0u, k, 0u, k}) objects.push_back(x);
  }
  uint32_t at = 40 + uint32_t(names.size());
  std::vector<uint32_t> head{2, 2, at};
  head.push_back(at += 4 * uint32_t(classes.size()));
  head.push_back(at += 4 * uint32_t(blocks.size()));
  head.push_back(at += 4 * uint32_t(objects.size()));
  head.insert(head.end(), {at + 8, at + 8, 0, 0});
  return words(head) + names + words(classes) + words(blocks) + words(objects) + words({0, 0});
}
// The section of the objects: a workspace for each value, which is a cell with the workspace around it and a structure.
std::string objectSection(const std::vector<std::string>& spaces) {
  std::vector<std::string> cells{bytes(objectTable(uint32_t(spaces.size()))), cell({})};
  cells.insert(cells.end(), spaces.begin(), spaces.end());
  cells.push_back(cell({cell({}), cell({})}));
  return bytes(std::string("\0\1IM\0\0\0\0", 8) + structure({{"MCOS", opaque("FileWrapper__", cell(cells))}}));
}
std::string wideNumbers(const std::vector<double>& v, const std::vector<double>& imaginary = {}) {  // a row
  const auto part = [](const std::vector<double>& x) {
    return element(9, std::string(reinterpret_cast<const char*>(x.data()), 8 * x.size()));
  };
  return element(14, start(imaginary.empty() ? 6 : 0x806, 1, uint32_t(v.size()), "") + part(v) +
                         (imaginary.empty() ? "" : part(imaginary)));
}
// Objects with their class and their properties; a class with one property "any" is a whole value. The numbers of the
// objects start with 1, and those of the classes have the order in which the classes come.
struct Saved {
  std::string cls;
  Fields props;
};
struct SavedFile {
  std::vector<Saved> objects;
  std::vector<std::string> classes, names;
  uint32_t numberIn(std::vector<std::string>& all, const std::string& s) {
    const auto at = std::find(all.begin(), all.end(), s);
    if (at != all.end()) return uint32_t(at - all.begin()) + 1;
    all.push_back(s);
    return uint32_t(all.size());
  }
  std::vector<uint32_t> add(const std::string& cls, const Fields& props) {
    objects.push_back({cls, props});
    return {0xDD000000u, 2, 1, 1, uint32_t(objects.size()), numberIn(classes, cls)};
  }
  std::string variable(const std::string& name, const std::string& cls, const Fields& props) {
    const std::vector<uint32_t> r = add(cls, props);
    return element(14,
                   element(6, words({17, 0})) + element(1, name) + element(1, "MCOS") + element(1, cls) + numbers(r));
  }
  std::string last() {
    std::vector<uint32_t> table(4), whole{0, 0}, normal{0, 0}, list(6);
    std::vector<std::string> cells(2);
    for (const std::string& c : classes) table.insert(table.end(), {0, numberIn(names, c), 0, 0});
    uint32_t wholes = 0, normals = 0;
    for (size_t k = 0; k < objects.size(); ++k) {
      const Saved& o = objects[k];
      const bool any = o.props.size() == 1 && o.props[0].first == "any";
      std::vector<uint32_t>& blocks = any ? whole : normal;
      blocks.push_back(uint32_t(o.props.size()));
      for (const auto& p : o.props) {
        blocks.insert(blocks.end(), {numberIn(names, p.first), 1, uint32_t(cells.size()) - 2});
        cells.push_back(p.second);
      }
      if (blocks.size() % 2) blocks.push_back(0);
      any ? ++wholes : ++normals;
      list.insert(list.end(), {numberIn(classes, o.cls), 0, 0, any ? wholes : 0, any ? 0 : normals, uint32_t(k) + 1});
    }
    std::string text;
    for (const std::string& n : names) text += n + std::string(1, '\0');
    text += std::string((8 - text.size() % 8) % 8, '\0');
    const auto bytesOf = [](const std::vector<uint32_t>& v) { return 4 * uint32_t(v.size()); };
    std::vector<uint32_t> head{2, uint32_t(names.size()), 40 + uint32_t(text.size())};
    head.push_back(head.back() + bytesOf(table));
    head.push_back(head.back() + bytesOf(whole));
    head.push_back(head.back() + bytesOf(list));
    head.push_back(head.back() + bytesOf(normal));
    head.insert(head.end(), {head.back(), 0, 0});
    cells[0] = bytes(words(head) + text + words(table) + words(whole) + words(list) + words(normal));
    cells[1] = cell({});
    std::vector<std::string> none(classes.size() + 1, cell({}));
    cells.push_back(cell(none));
    return bytes(std::string("\0\1IM\0\0\0\0", 8) + structure({{"MCOS", opaque("FileWrapper__", cell(cells))}}));
  }
};
std::string file(const std::string& variables, const std::string& last = "") {
  std::string s = "MATLAB 5.0 MAT-file";
  s.resize(116, ' ');
  const uint64_t at = last.empty() ? 0 : 128 + variables.size();
  s += std::string(reinterpret_cast<const char*>(&at), 8) + std::string("\0\1IM", 4) + variables + last;
  return s;
}
}  // namespace matbytes

TEST(InterpFile, LoadReadsFunctionHandles) {
  using namespace matbytes;
  const std::string from = freshPath("el_handles", ".mat").string();
  // Workspace 1 is that of a function; 2 is that of an anonymous function made in it, with a value of its own, and 3
  // has none. The variable g of the first one is a handle that uses the workspace in which it is.
  const std::string spaces = objectSection(
      {cell({numbers(reference(0)),
             structure({{"a", number(2)}, {"b", number(100)}, {"g", anonymous("sf%0@(x)x*a", 3)}})}),
       cell({numbers(reference(1)), structure({{"b", number(5)}})}), cell({numbers(reference(1)), structure({})})});
  const Fields inlined{{"expr", text("x+2*y")}, {"args", chars({"x", "y"})}, {"numArgs", number(2)}};
  std::ofstream(from, std::ios::binary) << file(
      named("cos", "f") + anonymous("sf%0@(x)x+1", 3, "plain") + anonymous("sf%12@(x,b)x+a*b", 3, "outer") +
          anonymous("sf%0@(x)x+a*b", 2, "both") + anonymous("sf%1@(x)g(x)+b", 2, "chain") +
          structure({{"f", anonymous("sf%0@(x)x+b", 1)}, {"n", number(3)}, {"o", named("not_here")}}, "s") +
          cell({named("sin"), number(4)}, "c") + structure(inlined, "in", "inline") +
          structure({{"a", number(1)}}, "old", "stranger") +
          handle({{"function", text("k")}, {"type", text("other")}}, "kind") +
          cell({number(1), handle({{"function", text("k")}, {"type", text("other")}})}, "part") + number(42, "last"),
      spaces);
  Classes c;
  c("function id = erroridentifier(f), id = ''; try, f(); catch e, id = e.identifier; end, end");
  c("w = warning('off', 'Eigenkleid:load:notSupported'); a = -1; b = -1; file = '" + from + "'; q = load(file);");
  expectTrue(c,
             {
                 "isequal(func2str(q.f), 'cos') && q.f(0) == 1",
                 "q.plain(1) == 2",
                 "q.in(1, 10) == 21 && strcmp(class(q.in), 'inline')",
                 "q.outer(1, 10) == 21",
                 "q.both(1) == 11",
                 "q.chain(3) == 11",
                 "q.s.f(1) == 101 && q.s.n == 3 && isa(q.s.o, 'function_handle')",
                 "q.c{1}(0) == 0 && q.c{2} == 4 && q.last == 42",
                 "w2 = functions(q.both); isequal(w2.workspace{1}, struct('a', 2, 'b', 5))",
                 // What is not read is left out, with a warning.
                 "~isfield(q, 'old') && ~isfield(q, 'kind') && isequal(q.part, {1; []})",
                 "[m, id] = lastwarn; contains(m, 'old (stranger), kind (function_handle), part{2} (function_handle)') "
                 "&& strcmp(id, 'Eigenkleid:load:notSupported')",
                 "lastwarn(''); r = load(file, 'last'); r.last == 42 && isempty(lastwarn)",
             });
  // The function is searched at the call.
  EXPECT_EQ(c("q.s.o(1)"), "error Eigenkleid:UndefinedFunction");
  // save -append would lose the handles, so it does not change the file.
  EXPECT_EQ(c("save(file, 'a', '-append')").substr(0, 5), "error");
  EXPECT_EQ(c("load(file).last"), "double 1x1 42");
  // A handle that holds itself has no value.
  std::ofstream(from, std::ios::binary) << file(
      anonymous("sf%0@(x)g(x)", 1, "g") + number(1, "x"),
      objectSection({cell({numbers(reference(0)), structure({{"g", anonymous("sf%0@(x)g(x)", 1)}})})}));
  EXPECT_EQ(c("numel(fieldnames(load(file)))"), "double 1x1 1");
  // A file without a section for objects can have named functions.
  std::ofstream(from, std::ios::binary) << file(named("cos", "f") + element(14, start(16, 0, 0, "none")) +
                                                cell({named("sin")}, "c"));
  EXPECT_EQ(c("q = load(file); q.f(0) + q.c{1}(0) + isempty(q.none)"), "double 1x1 2");
  EXPECT_EQ(c("save(file, 'q'); p = load(file); [class(p.q.none) num2str(size(p.q.none))]"),
            c("['function_handle' num2str([0 0])]"));
  c("warning(w); delete(file);");
}

#ifdef EIGENKLEID_WITH_HDF5
// The structure is the one of the example files of MAT.jl and of matio (foreverallama); the values are made here.
TEST(InterpFile, LoadReadsFunctionHandlesOfVersion73) {
  const std::string from = freshPath("el_handles73", ".mat").string();
  const hid_t create = H5Pcreate(H5P_FILE_CREATE);
  H5Pset_userblock(create, 512);
  const hid_t h = H5Fcreate(from.c_str(), H5F_ACC_TRUNC, create, H5P_DEFAULT), one = H5Screate(H5S_SCALAR);
  const auto mark = [&](hid_t at, const std::string& cls, int decode, bool empty) {
    const hid_t text = H5Tcopy(H5T_C_S1);
    H5Tset_size(text, cls.size());
    hid_t x = H5Acreate2(at, "MATLAB_class", text, one, H5P_DEFAULT, H5P_DEFAULT);
    EXPECT_GE(H5Awrite(x, text, cls.data()), 0);
    H5Aclose(x), H5Tclose(text);
    const auto number = [&](const char* name, int v) {
      x = H5Acreate2(at, name, H5T_NATIVE_INT, one, H5P_DEFAULT, H5P_DEFAULT);
      EXPECT_GE(H5Awrite(x, H5T_NATIVE_INT, &v), 0);
      H5Aclose(x);
    };
    if (decode) number("MATLAB_object_decode", decode);
    if (empty) number("MATLAB_empty", 1);
  };
  const auto data = [&](const std::string& name, hid_t type, const void* v, hsize_t rows, hsize_t cols,
                        const std::string& cls, int decode = 0, bool empty = false) {
    const hsize_t d[] = {cols, rows};
    const hid_t space = H5Screate_simple(2, d, nullptr);
    const hid_t x = H5Dcreate2(h, name.c_str(), type, space, H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT);
    EXPECT_GE(H5Dwrite(x, type, H5S_ALL, H5S_ALL, H5P_DEFAULT, v), 0);
    mark(x, cls, decode, empty);
    H5Dclose(x), H5Sclose(space);
  };
  const auto text = [&](const std::string& name, const std::string& v) {
    const std::vector<uint16_t> wide(v.begin(), v.end());
    data(name, H5T_NATIVE_UINT16, wide.data(), 1, wide.size(), "char");
  };
  const auto group = [&](const std::string& name, const std::string& cls, int decode = 0,
                         const std::vector<std::string>& fields = {}) {
    const hid_t g = H5Gcreate2(h, name.c_str(), H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT);
    if (!cls.empty()) mark(g, cls, decode, false);
    if (!fields.empty()) {  // each name is a list of characters
      std::vector<hvl_t> v;
      for (const std::string& f : fields) v.push_back({f.size(), const_cast<char*>(f.data())});
      const hsize_t n = v.size();
      const hid_t letter = H5Tcopy(H5T_C_S1), type = H5Tvlen_create(letter), space = H5Screate_simple(1, &n, nullptr);
      const hid_t x = H5Acreate2(g, "MATLAB_fields", type, space, H5P_DEFAULT, H5P_DEFAULT);
      EXPECT_GE(H5Awrite(x, type, v.data()), 0);
      H5Aclose(x), H5Sclose(space), H5Tclose(type), H5Tclose(letter);
    }
    H5Gclose(g);
  };
  const auto references = [&](const std::string& name, const std::vector<std::string>& to, const std::string& cls,
                              int decode = 0) {
    std::vector<hobj_ref_t> r(to.size());
    for (size_t k = 0; k < to.size(); ++k) EXPECT_GE(H5Rcreate(&r[k], h, to[k].c_str(), H5R_OBJECT, -1), 0);
    data(name, H5T_STD_REF_OBJ, r.data(), r.size(), 1, cls, decode);
  };
  const auto handle = [&](const std::string& name, const std::string& f, const std::string& type, uint32_t space) {
    group(name, "function_handle", 1);
    group(name + "/function_handle", "struct");
    text(name + "/function_handle/function", f);
    text(name + "/function_handle/type", type);
    if (space) {
      const std::vector<uint32_t> w = matbytes::reference(space);
      data(name + "/function_handle/workspace", H5T_NATIVE_UINT32, w.data(), w.size(), 1, "function_handle_workspace",
           3);
    }
  };
  group("#refs#", ""), group("#subsystem#", "");
  const std::string table = matbytes::objectTable(2);
  const std::vector<uint32_t> none = matbytes::reference(0);
  const double two = 2, five = 5;
  const uint64_t sizes[] = {1, 1}, nothing[] = {0, 0};
  data("#refs#/a", H5T_NATIVE_UINT8, table.data(), table.size(), 1, "uint8");
  data("#refs#/b", H5T_NATIVE_UINT64, nothing, 2, 1, "canonical empty", 0, true);
  data("#refs#/c", H5T_NATIVE_UINT32, none.data(), none.size(), 1, "uint32");
  group("#refs#/d", "struct");
  data("#refs#/d/a", H5T_NATIVE_DOUBLE, &two, 1, 1, "double");
  data("#refs#/e", H5T_NATIVE_UINT64, sizes, 2, 1, "struct", 0, true);  // a structure without fields
  references("#refs#/f", {"/#refs#/c", "/#refs#/d"}, "cell");
  references("#refs#/g", {"/#refs#/c", "/#refs#/e"}, "cell");
  references("#subsystem#/MCOS", {"/#refs#/a", "/#refs#/b", "/#refs#/f", "/#refs#/g", "/#refs#/b"}, "FileWrapper__", 3);
  handle("named", "cos", "simple", 0);
  handle("scalar", "sf%0@(x)x+a", "anonymous", 1);
  handle("plain", "sf%1@(x)x+1", "anonymous", 2);
  handle("inner", "outer/inner", "nested", 1);
  data("none", H5T_NATIVE_UINT64, nothing, 2, 1, "function_handle", 0, true);
  group("s", "struct", 0, {"z", "f"});  // the order of the fields is not that of the alphabet
  data("s/z", H5T_NATIVE_DOUBLE, &five, 1, 1, "double");
  handle("s/f", "sf%0@(x)x*a", "anonymous", 1);
  H5Sclose(one), H5Fclose(h), H5Pclose(create);
  std::string header = "MATLAB 7.3 MAT-file";
  header.resize(124, ' ');
  std::fstream(from, std::ios::in | std::ios::out | std::ios::binary) << header << std::string("\0\2IM", 4);
  Classes c;
  c("function id = erroridentifier(f), id = ''; try, f(); catch e, id = e.identifier; end, end");
  c("w = warning('off', 'Eigenkleid:load:notSupported'); a = -1; file = '" + from + "'; q = load(file);");
  expectTrue(
      c, {
             "q.named(0) == 1 && q.scalar(1) == 3 && q.plain(1) == 2 && isempty(q.none)",
             "isequal(fieldnames(q.s), {'z'; 'f'}) && q.s.z == 5 && q.s.f(3) == 6",
             "~isfield(q, 'inner') && contains(lastwarn, 'inner (function_handle)')",
             "strcmp(class(q.none), 'function_handle') && isequal(size(q.none), [0 0]) && isequal(q.none, q.none)",
             "contains(evalc('q'), 'none: [0×0 function_handle]') && isempty([q.none q.none])",
             "strcmp(erroridentifier(@() q.none()), 'Eigenkleid:emptyHandle')",
             "none = q.none; save([file '5'], 'none'); p = load([file '5']); delete([file '5']); isequal(p.none, none)",
         });
  c("warning(w); delete(file);");
}
#endif

// The two layouts of dates in MAT-files have no name of a property in common: files of Eigenkleid had "seconds",
// "milliseconds" or "months", and others have "data", "millis" or "components".
TEST(InterpFile, DatesOfBothLayouts) {
  using namespace matbytes;
  const std::string from = freshPath("el_dates", ".mat").string();
  {
    SavedFile f;  // as Eigenkleid wrote it
    const std::string v =
        f.variable("t", "datetime",
                   {{"seconds", wideNumbers({1704067200, 1704153600})},
                    {"fraction", wideNumbers({0, 0.25})},
                    {"format", text("yyyy-MM-dd")},
                    {"timeZone", text("UTC")}}) +
        f.variable("d", "duration", {{"milliseconds", wideNumbers({1500, 60000})}, {"format", text("hh:mm:ss.SSS")}}) +
        f.variable(
            "c", "calendarDuration",
            {{"months", wideNumbers({1, 0})}, {"days", wideNumbers({0, 2})}, {"milliseconds", wideNumbers({0, 5000})}});
    std::ofstream(from, std::ios::binary) << file(v, f.last());
  }
  Classes c;
  c("file = '" + from + "'; lastwarn(''); q = load(file);");
  expectTrue(c, {
                    "isempty(lastwarn) && isequal(q.t, datetime([2024 1 1 0 0 0; 2024 1 2 0 0 0.25], 'TimeZone', "
                    "'UTC')') && strcmp(q.t.Format, 'yyyy-MM-dd') && strcmp(q.t.TimeZone, 'UTC')",
                    "isequal(q.d, [seconds(1.5) minutes(1)]) && strcmp(q.d.Format, 'hh:mm:ss.SSS')",
                    "isequal(q.c, [calmonths(1), caldays(2) + seconds(5)])",
                });
  {
    SavedFile f;  // the layout of matio's test files
    const std::vector<uint32_t> origin = f.add("datetime", {{"data", wideNumbers({1577836800250.0})}}),
                                step = f.add("duration", {{"millis", wideNumbers({10})}, {"fmt", text("s")}}),
                                month = f.add("calendarDuration",
                                              {{"components", structure({{"months", wideNumbers({1})},
                                                                         {"days", wideNumbers({0})},
                                                                         {"millis", wideNumbers({0})}})}}),
                                start = f.add("duration", {{"fmt", text("s")}});
    const auto times = [&](const std::vector<uint32_t>& from, const std::vector<uint32_t>& by, bool rate) {
      return structure(
          {{"origin", numbers(from)},
           {"specifiedAsRate", element(14, matbytes::start(0x209, 1, 1, "") + element(2, std::string(1, char(rate))))},
           {"stepSize", numbers(by)},
           {"sampleRate", number(4)}});
    };
    const auto rows = [&](const std::string& when) {
      return Fields{{"any", structure({{"data", cell({cell({number(7), number(8), number(9)})})},
                                       {"dimNames", cell({text("When"), text("Variables")})},
                                       {"varNames", cell({text("x")})},
                                       {"numRows", number(3)},
                                       {"rowTimes", when}})}};
    };
    const std::string v =
        f.variable("t", "datetime", {{"data", wideNumbers({1704067200000, 1704153600000})}}) +
        f.variable(
            "u", "datetime",
            {{"data", wideNumbers({1704110400123.0}, {0.4567})}, {"tz", text("Asia/Tokyo")}, {"fmt", text("HH:mm")}}) +
        f.variable("d", "duration", {{"millis", wideNumbers({5000, 7000})}, {"fmt", text("m")}}) +
        f.variable("z", "duration", {}) + f.variable("k", "categorical", {}) +
        f.variable("x", "datetime", {{"data", wideNumbers({0})}, {"tz", text("No/Where")}}) +
        f.variable("c", "calendarDuration",
                   {{"components", structure({{"months", wideNumbers({0})},
                                              {"days", wideNumbers({1, 2})},
                                              {"millis", wideNumbers({0})}})}}) +
        f.variable("e", "calendarDuration", {}) + f.variable("s", "timetable", rows(times(origin, step, false))) +
        f.variable("m", "timetable", rows(times(origin, month, false))) +
        f.variable("r", "timetable", rows(times(start, step, true))) +
        f.variable("w", "timetable", {{"any", structure({{"other", number(1)}})}});
    std::ofstream(from, std::ios::binary) << file(v, f.last());
  }
  c("w = warning('off', 'Eigenkleid:load:notSupported'); q = load(file);");
  expectTrue(c,
             {
                 "isequal(q.t, datetime(2024, 1, 1:2)) && strcmp(q.t.Format, 'dd-MMM-yyyy') && isempty(q.t.TimeZone)",
                 "abs(second(q.u) - 0.1234567) < 1e-15 && hour(q.u) == 21 && strcmp(q.u.TimeZone, 'Asia/Tokyo') && "
                 "strcmp(q.u.Format, 'HH:mm')",
                 "isequal(q.d, seconds([5 7])) && strcmp(q.d.Format, 'm') && isequal(q.z, seconds(0))",
                 "isequal(q.c, caldays([1 2])) && isequal(size(q.e), [0 0]) && iscalendarduration(q.e) && "
                 "iscategorical(q.k) && isempty(q.k) && isstruct(q.x) && strcmp(q.x.tz, 'No/Where')",
                 "istimetable(q.s) && isequal(q.s.x, {7; 8; 9}) && isequal(q.s.When, datetime(2020, 1, 1, 0, 0, 0.25) "
                 "+ milliseconds([0; 10; 20]))",
                 "isequal(q.m.When, datetime(2020, 1:3, 1, 0, 0, 0.25)')",
                 "isequal(q.r.When, seconds([0; 0.25; 0.5]))",
                 "~isfield(q, 'w') && contains(lastwarn, 'w (timetable)')",
             });
  c("warning(w); delete(file);");
}

TEST(InterpFile, SavedDatesComeBack) {
  Classes c;
  c("f = [tempname '.mat']; lastwarn('');");
  expectTrue(
      c,
      {
          "t = [datetime(2024, 1, 1, 12, 0, 0.1234567), NaT, datetime(1600, 2, 29, 1, 2, 3.000000001)]; save(f, 't'); "
          "q "
          "= load(f); isequaln(q.t, t) && isequaln(q.t - t, seconds([0 NaN 0])) && strcmp(q.t.Format, t.Format)",
          "rng(3); s = rand(1, 2000); t = datetime(1970, 1, 1) + seconds(4e9 * (rand(1, 2000) - 0.5)) + seconds(s); "
          "save(f, 't'); q = load(f); isequal(q.t, t) && all(milliseconds(q.t - t) == 0)",
          "t = datetime(2024, 1, 1) + hours(1); save(f, 't'); q = load(f); strcmp(q.t.Format, t.Format) && q.t == t",
          "t = datetime(2024, 7, 1, 1, 2, 3, 'TimeZone', 'America/New_York', 'Format', 'yyyy HH'); save(f, 't'); q = "
          "load(f); q.t == t && strcmp(q.t.TimeZone, t.TimeZone) && strcmp(q.t.Format, 'yyyy HH')",
          "d = hours([1.5 NaN]); d.Format = 'hh:mm'; c = caldays([1 2]) + calmonths(3) + minutes(5); save(f, 'd', "
          "'c'); q = load(f); isequaln(q.d, d) && strcmp(q.d.Format, 'hh:mm') && isequal(q.c, c)",
          "T = timetable(datetime(2024, 1, 1:2)', [1; 2], {'a'; 'b'}, 'VariableNames', {'x', 'y'}); "
          "T.Properties.VariableUnits = {'m', ''}; T.Properties.Description = 'd'; save(f, 'T'); q = load(f); "
          "isequal(q.T, T) && isequal(q.T.Properties, T.Properties)",
          "T = timetable(seconds([1; 2]), [3; 4]); h.a = {T}; save(f, 'h'); q = load(f); isequal(q.h.a{1}, T) && "
          "isempty(lastwarn)",
          "t = datetime(zeros(0, 3)); save(f, 't'); q = load(f); isdatetime(q.t) && isempty(q.t)",
      });
  c("delete(f);");
}
